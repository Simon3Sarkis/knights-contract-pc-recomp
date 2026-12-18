// Knights Contract PC port: shader preparation before the first frame (see kc_shader_prep.h).
//
// The port's shader cache has two files per GPU path: 4E4D0821.xsh (guest shader microcode, each
// keyed by the XXH3 of its big-endian words) and 4E4D0821.<fbo|fsi>.vk.xpso (pipeline descriptions:
// shader hashes plus render states). At start the SDK builds every pipeline listed there. A new
// player's cache is empty, so without this each shader and pipeline is built the first time a scene
// shows it (NOTES 17: 155 pipelines built during 10 minutes of play, frames up to 421 ms).
//
// tools/make_shader_prep.py turns the caches of test and play sessions into kc_shader_prep.inc: for
// each shader, where its microcode is in the game (the program image, a loose .fxb effect file, or an
// effect in a zlib stream of FS/ShaderPack.pak) and the few words the game rewrites at run time
// (vertex fetch instructions, set from each model's vertex layout); and the pipeline descriptions.
// Here those shaders are rebuilt from the player's own game, each checked against its hash, and
// appended to the cache with the pipelines that use them. No game data is in the .inc.
// Same design as Forza 3's forza3_shader_prep.cpp.

#include "kc_shader_prep.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/xmemory.h>

#define XXH_INLINE_ALL
#include <xxhash.h>

// zlib inflate only (FS/ShaderPack.pak holds zlib streams); static, so it can't clash with the SDK.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "../third_party/rexglue-sdk/thirdparty/stb/stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

REXCVAR_DEFINE_STRING(kc_dump_created_shaders, "", "Knights Contract",
                      "Debug: append every shader the game creates (its microcode as created, in the "
                      "shader cache's record format) to this file, for tools/make_shader_prep.py");

REXCVAR_DEFINE_BOOL(kc_prepare_shaders, true, "Knights Contract",
                    "Build the game's shaders from its files before the first frame (no stutter "
                    "while each is first used). Off: each builds the first time a scene shows it")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_BOOL(kc_prepare_all_shaders, false, "Knights Contract",
                    "With kc_prepare_shaders: also add every shader in the game's files that no recorded "
                    "run used (about 1,150 more), for the SDK's vulkan_offline_pipelines. Off: only the "
                    "shaders recorded in play")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_BOOL(kc_prepare_created_shaders, false, "Knights Contract",
                    "Hand every shader the game creates to the GPU at once (IGraphicsSystem::"
                    "PrepareGuestShader), not only the ones it compiles itself; for the SDK's "
                    "vulkan_offline_pipelines. Off: only the game-compiled shaders")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace kc {
namespace {

struct PrepSource {
  uint32_t kind;          // 0 program image, 1 loose file, 3 zlib stream in a file
  const char* path;       // game path of the file
  uint32_t offset;        // kind 3: byte offset of the zlib stream
  uint32_t compressed;    // kind 3: its size
  uint32_t inflated;      // kind 3: inflated size
};
struct PrepShader {
  uint64_t hash;
  uint32_t type;  // 0 vertex, 1 pixel (the cache's ShaderStoredHeader bit)
  uint32_t source;
  uint32_t byte_offset;
  uint32_t dword_count;
  uint32_t patch_first;
  uint32_t patch_count;
};
struct PrepPatch {
  uint32_t word;
  uint32_t value;
};
// A shader the game compiles itself: recognised by the hash of its microcode at creation, rebuilt in
// the form drawn (hash `hash`) with the same patches as PrepShader.
struct PrepMade {
  uint64_t created_hash;
  uint64_t hash;
  uint32_t type;
  uint32_t dword_count;
  uint32_t patch_first;
  uint32_t patch_count;
};

#include "kc_shader_prep.inc"

constexpr size_t kPipelineRecordSize = 68;  // description hash + PipelineDescription
constexpr uint32_t kGenericRead = 0x80000000;
constexpr char kTitle[] = "4E4D0821";

// OnShaderCreated's state: the cache folder and the shaders it has (set by PrepareShaders).
std::mutex g_made_mutex;
std::filesystem::path g_cache_dir;
rex::system::IGraphicsSystem* g_graphics = nullptr;
std::set<uint64_t> g_made_have;
std::set<uint64_t> g_created_sent;  // kc_prepare_created_shaders: each sent once
std::set<uint64_t> g_dumped;

// An open game file, read in pieces.
class GameFile {
 public:
  GameFile(rex::filesystem::VirtualFileSystem* vfs, const char* path) {
    entry_ = vfs->ResolvePath(path);
    if (entry_ && (XFAILED(entry_->Open(kGenericRead, &file_)) || !file_)) {
      file_ = nullptr;
    }
  }
  ~GameFile() {
    if (file_) file_->Destroy();
  }
  GameFile(const GameFile&) = delete;
  GameFile& operator=(const GameFile&) = delete;
  bool ok() const { return file_ != nullptr; }
  size_t size() const { return entry_ ? entry_->size() : 0; }
  bool Read(size_t offset, size_t n, std::vector<uint8_t>& out) {
    out.resize(n);
    size_t got = 0;
    return file_ && offset + n <= size() &&
           !XFAILED(file_->ReadSync(std::span<uint8_t>(out), offset, &got)) && got == n;
  }

 private:
  rex::filesystem::Entry* entry_ = nullptr;
  rex::filesystem::File* file_ = nullptr;
};

std::vector<uint8_t> ReadWholeFile(const std::filesystem::path& path) {
  std::vector<uint8_t> data;
  FILE* f = rex::filesystem::OpenFile(path, "rb");
  if (!f) return data;
  std::error_code ec;
  data.resize(size_t(std::filesystem::file_size(path, ec)));
  data.resize(fread(data.data(), 1, data.size(), f));
  fclose(f);
  return data;
}

// Opens a cache file for appending. Its header must match `header` (a new file gets it); a truncated
// last record is cut off. `valid` gets the file's records (after the header).
FILE* OpenCacheForAppend(const std::filesystem::path& path, std::span<const uint8_t> header,
                         std::vector<uint8_t>& valid,
                         const std::function<size_t(std::span<const uint8_t>)>& record_size) {
  std::vector<uint8_t> data = ReadWholeFile(path);
  valid.clear();
  if (!data.empty()) {
    if (data.size() < header.size() ||
        std::memcmp(data.data(), header.data(), header.size()) != 0) {
      return nullptr;  // another storage version: the SDK starts it over, leave it to the SDK
    }
    size_t p = header.size();
    while (p < data.size()) {
      const size_t n = record_size(std::span<const uint8_t>(data).subspan(p));
      if (!n || p + n > data.size()) break;
      p += n;
    }
    valid.assign(data.begin() + header.size(), data.begin() + p);
    if (p != data.size()) {
      std::error_code ec;
      std::filesystem::resize_file(path, p, ec);
      if (ec) return nullptr;
    }
  }
  FILE* f = rex::filesystem::OpenFile(path, "ab");
  if (f && data.empty()) fwrite(header.data(), 1, header.size(), f);
  return f;
}

size_t ShaderRecordSize(std::span<const uint8_t> d) {
  if (d.size() < 12) return 0;
  uint32_t word;
  std::memcpy(&word, d.data() + 8, 4);
  return 12 + size_t(word & 0x7FFFFFFF) * 4;
}

}  // namespace

void PrepareShaders(rex::Runtime* runtime) {
  if (!REXCVAR_GET(kc_prepare_shaders) || !runtime || !runtime->file_system() ||
      runtime->cache_root().empty()) {
    return;
  }
  auto* vfs = runtime->file_system();
  const auto start = std::chrono::steady_clock::now();
  const auto dir = runtime->cache_root() / "shaders" / "shareable";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);

  std::vector<uint8_t> existing;
  FILE* xsh = OpenCacheForAppend(dir / (std::string(kTitle) + ".xsh"), kPrepXshHeader, existing,
                                 ShaderRecordSize);
  if (!xsh) {
    REXLOG_WARN("kc: shader preparation skipped (the shader cache file can't be used)");
    return;
  }
  std::set<uint64_t> have;
  for (size_t p = 0; p < existing.size();) {
    uint64_t hash;
    std::memcpy(&hash, existing.data() + p, 8);
    have.insert(hash);
    p += ShaderRecordSize(std::span<const uint8_t>(existing).subspan(p));
  }

  // Shaders the game compiled itself in earlier runs (OnShaderCreated), each checked against its hash.
  size_t added_made = 0;
  {
    const std::vector<uint8_t> made = ReadWholeFile(dir / (std::string(kTitle) + ".kc_made.xsh"));
    for (size_t p = sizeof(kPrepXshHeader); p + 12 <= made.size();) {
      const size_t n = ShaderRecordSize(std::span<const uint8_t>(made).subspan(p));
      if (!n || p + n > made.size()) break;
      uint64_t hash;
      std::memcpy(&hash, made.data() + p, 8);
      if (!have.count(hash) && XXH3_64bits(made.data() + p + 12, n - 12) == hash) {
        fwrite(made.data() + p, 1, n, xsh);
        have.insert(hash);
        ++added_made;
      }
      p += n;
    }
  }

  // Missing shaders, grouped by source (each file or stream is read once). Sources of one file are
  // read with one open file.
  std::map<uint32_t, std::vector<const PrepShader*>> by_source;
  const size_t listed = REXCVAR_GET(kc_prepare_all_shaders) ? std::size(kPrepShaders)
                                                              : kPrepUsedShaderCount;
  for (size_t i = 0; i < listed; ++i) {
    const PrepShader& s = kPrepShaders[i];
    if (!have.count(s.hash)) by_source[s.source].push_back(&s);
  }
  size_t added_shaders = 0, failed_shaders = 0, blobs_read = 0;
  std::map<std::string, std::unique_ptr<GameFile>> files;
  std::vector<uint8_t> blob, packed, ucode;
  const uint8_t* image = runtime->memory()->TranslateVirtual(kPrepImageBase);
  for (const auto& [source_index, list] : by_source) {
    const PrepSource& source = kPrepSources[source_index];
    const uint8_t* base = nullptr;
    size_t size = 0;
    if (source.kind == 0) {
      base = image;
      size = SIZE_MAX;
    } else {
      auto& file = files[source.path];
      if (!file) file = std::make_unique<GameFile>(vfs, source.path);
      if (source.kind == 1) {
        if (file->ok() && file->Read(0, file->size(), blob)) {
          base = blob.data();
          size = blob.size();
          ++blobs_read;
        }
      } else if (source.kind == 3) {
        if (file->ok() && file->Read(source.offset, source.compressed, packed)) {
          blob.assign(source.inflated, 0);
          const int got = stbi_zlib_decode_buffer(
              reinterpret_cast<char*>(blob.data()), int(blob.size()),
              reinterpret_cast<const char*>(packed.data()), int(packed.size()));
          if (got == int(source.inflated)) {
            base = blob.data();
            size = blob.size();
            ++blobs_read;
          }
        }
      }
    }
    for (const PrepShader* s : list) {
      const size_t bytes = size_t(s->dword_count) * 4;
      if (!base || size_t(s->byte_offset) + bytes > size) {
        ++failed_shaders;
        continue;
      }
      ucode.assign(base + s->byte_offset, base + s->byte_offset + bytes);
      for (uint32_t i = 0; i < s->patch_count; ++i) {
        const PrepPatch& patch = kPrepPatches[s->patch_first + i];
        if (patch.word >= s->dword_count) continue;
        uint8_t* w = ucode.data() + size_t(patch.word) * 4;
        w[0] = uint8_t(patch.value >> 24);
        w[1] = uint8_t(patch.value >> 16);
        w[2] = uint8_t(patch.value >> 8);
        w[3] = uint8_t(patch.value);
      }
      if (XXH3_64bits(ucode.data(), ucode.size()) != s->hash) {
        ++failed_shaders;  // another game version: this shader builds when first used
        continue;
      }
      const uint32_t word = s->dword_count | (s->type << 31);
      fwrite(&s->hash, 8, 1, xsh);
      fwrite(&word, 4, 1, xsh);
      fwrite(ucode.data(), 1, ucode.size(), xsh);
      have.insert(s->hash);
      ++added_shaders;
    }
  }
  fclose(xsh);

  // Pipelines whose shaders are all in the cache now, or will be: a shader the game compiles itself
  // (kPrepMade) arrives while it runs, and the SDK builds the pipelines waiting for it in the
  // background then (OnShaderCreated, IGraphicsSystem::PrepareGuestShader, SDK d32373e7 from Top Spin 3).
  std::set<uint64_t> usable = have;
  for (const PrepMade& m : kPrepMade) {
    if (m.dword_count) usable.insert(m.hash);
  }
  size_t added_pipelines = 0;
  auto add_pipelines = [&](const std::string& file, std::span<const uint8_t> header,
                           std::span<const uint8_t> records, size_t count) {
    if (!count) return;
    std::vector<uint8_t> present;
    FILE* f = OpenCacheForAppend(dir / file, header, present, [](std::span<const uint8_t> d) {
      return d.size() >= kPipelineRecordSize ? kPipelineRecordSize : size_t(0);
    });
    if (!f) return;
    std::set<uint64_t> present_hashes;
    for (size_t p = 0; p + kPipelineRecordSize <= present.size(); p += kPipelineRecordSize) {
      uint64_t hash;
      std::memcpy(&hash, present.data() + p, 8);
      present_hashes.insert(hash);
    }
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* r = records.data() + i * kPipelineRecordSize;
      uint64_t hash, vs, ps;
      std::memcpy(&hash, r, 8);
      std::memcpy(&vs, r + 8, 8);
      std::memcpy(&ps, r + 24, 8);
      if (present_hashes.count(hash) || !usable.count(vs) || (ps && !usable.count(ps))) continue;
      fwrite(r, 1, kPipelineRecordSize, f);
      ++added_pipelines;
    }
    fclose(f);
  };
  add_pipelines(std::string(kTitle) + ".fbo.vk.xpso", kPrepXpsoHeaderFbo, kPrepPipelinesFbo,
                kPrepPipelineCountFbo);
  add_pipelines(std::string(kTitle) + ".fsi.vk.xpso", kPrepXpsoHeaderFsi, kPrepPipelinesFsi,
                kPrepPipelineCountFsi);

  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  REXLOG_INFO("kc: shader preparation: {} shaders and {} pipelines added from the game ({} effect "
              "blobs read, {} not matching this game version, {} made by the game in earlier runs), "
              "{:.0f} ms",
              added_shaders, added_pipelines, blobs_read, failed_shaders, added_made, ms);
  std::lock_guard<std::mutex> lock(g_made_mutex);
  g_cache_dir = dir;
  g_graphics = runtime->graphics_system();
  g_made_have = have;
}

void OnShaderCreated(uint32_t type, const uint8_t* ucode, size_t size) {
  if (!size || size % 4) return;
  const uint64_t created = XXH3_64bits(ucode, size);
  const std::string dump = REXCVAR_GET(kc_dump_created_shaders);
  std::lock_guard<std::mutex> lock(g_made_mutex);
  if (!dump.empty() && g_dumped.insert(created).second) {
    const bool fresh = !std::filesystem::exists(dump);
    if (FILE* f = rex::filesystem::OpenFile(dump, "ab")) {
      if (fresh) fwrite(kPrepXshHeader, 1, sizeof(kPrepXshHeader), f);
      const uint32_t word = uint32_t(size / 4) | (type << 31);
      fwrite(&created, 8, 1, f);
      fwrite(&word, 4, 1, f);
      fwrite(ucode, 1, size, f);
      fclose(f);
    }
  }
  if (!REXCVAR_GET(kc_prepare_shaders) || g_cache_dir.empty()) return;
  if (REXCVAR_GET(kc_prepare_created_shaders) && g_graphics && g_created_sent.insert(created).second) {
    std::vector<uint32_t> words(size / 4);
    std::memcpy(words.data(), ucode, size);
    g_graphics->PrepareGuestShader(type, words.data(), uint32_t(size / 4));
  }
  for (const PrepMade& m : kPrepMade) {
    if (m.created_hash != created || m.type != type || size_t(m.dword_count) * 4 != size ||
        g_made_have.count(m.hash)) {
      continue;
    }
    std::vector<uint8_t> drawn(ucode, ucode + size);
    for (uint32_t i = 0; i < m.patch_count; ++i) {
      const PrepPatch& patch = kPrepPatches[m.patch_first + i];
      if (patch.word >= m.dword_count) continue;
      uint8_t* w = drawn.data() + size_t(patch.word) * 4;
      w[0] = uint8_t(patch.value >> 24);
      w[1] = uint8_t(patch.value >> 16);
      w[2] = uint8_t(patch.value >> 8);
      w[3] = uint8_t(patch.value);
    }
    if (XXH3_64bits(drawn.data(), drawn.size()) != m.hash) continue;
    // Not in the cache at this start: the GPU loads it now and builds the recorded pipelines that use
    // it in the background, before the game's first draw with it (on the first start these shaders
    // are made during the boot logos, seconds before the menus use them).
    if (g_graphics) {
      std::vector<uint32_t> words(m.dword_count);
      std::memcpy(words.data(), drawn.data(), drawn.size());
      g_graphics->PrepareGuestShader(m.type, words.data(), m.dword_count);
    }
    const auto path = g_cache_dir / (std::string(kTitle) + ".kc_made.xsh");
    const bool fresh = !std::filesystem::exists(path);
    if (FILE* f = rex::filesystem::OpenFile(path, "ab")) {
      if (fresh) fwrite(kPrepXshHeader, 1, sizeof(kPrepXshHeader), f);
      const uint32_t word = m.dword_count | (m.type << 31);
      fwrite(&m.hash, 8, 1, f);
      fwrite(&word, 4, 1, f);
      fwrite(drawn.data(), 1, drawn.size(), f);
      fclose(f);
      g_made_have.insert(m.hash);
      REXLOG_INFO("kc: saved shader {:016X} made by the game, for shader preparation at the next "
                  "start", m.hash);
    }
  }
}

}  // namespace kc
