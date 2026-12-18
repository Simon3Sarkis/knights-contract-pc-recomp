// Record the audio of one process (and its children) to a WAV file, without other programs' sound.
// Windows 10 2004+ process loopback (AUDIOCLIENT_PROCESS_LOOPBACK). Used for reference recordings of
// Xenia, so its audio can be compared with the port's own audio_dump_wav output.
//
// Usage: proc_audio_capture.exe <pid> <out.wav> <seconds>
// Writes 48 kHz, 2 ch, 32-bit float. Build: tools\build_proc_audio_capture.ps1
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <audioclientactivationparams.h>
#include <wrl/implements.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::FtmBase;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

class ActivateHandler
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, FtmBase,
                          IActivateAudioInterfaceCompletionHandler> {
 public:
  HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  HRESULT result = E_FAIL;
  IAudioClient* client = nullptr;
  STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation* op) override {
    IUnknown* unk = nullptr;
    HRESULT hr_activate = E_FAIL;
    result = op->GetActivateResult(&hr_activate, &unk);
    if (SUCCEEDED(result)) result = hr_activate;
    if (SUCCEEDED(result) && unk) {
      result = unk->QueryInterface(IID_PPV_ARGS(&client));
      unk->Release();
    }
    SetEvent(done);
    return S_OK;
  }
};

static void WriteHeader(FILE* f, uint32_t data_bytes) {
  const uint16_t channels = 2;
  const uint32_t rate = 48000;
  uint8_t h[44];
  auto p32 = [&](int at, uint32_t v) { std::memcpy(h + at, &v, 4); };
  auto p16 = [&](int at, uint16_t v) { std::memcpy(h + at, &v, 2); };
  std::memcpy(h, "RIFF", 4);
  p32(4, 36 + data_bytes);
  std::memcpy(h + 8, "WAVEfmt ", 8);
  p32(16, 16);
  p16(20, 3);
  p16(22, channels);
  p32(24, rate);
  p32(28, rate * channels * 4);
  p16(32, channels * 4);
  p16(34, 32);
  std::memcpy(h + 36, "data", 4);
  p32(40, data_bytes);
  fseek(f, 0, SEEK_SET);
  fwrite(h, 1, 44, f);
  fflush(f);
}

int wmain(int argc, wchar_t** argv) {
  if (argc < 4) {
    fwprintf(stderr, L"usage: proc_audio_capture <pid> <out.wav> <seconds>\n");
    return 2;
  }
  const DWORD pid = wcstoul(argv[1], nullptr, 10);
  const double seconds = _wtof(argv[3]);
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);

  AUDIOCLIENT_ACTIVATION_PARAMS params = {};
  params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
  params.ProcessLoopbackParams.TargetProcessId = pid;
  params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
  PROPVARIANT pv = {};
  pv.vt = VT_BLOB;
  pv.blob.cbSize = sizeof(params);
  pv.blob.pBlobData = reinterpret_cast<BYTE*>(&params);

  auto handler = Microsoft::WRL::Make<ActivateHandler>();
  IActivateAudioInterfaceAsyncOperation* op = nullptr;
  HRESULT hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
                                           __uuidof(IAudioClient), &pv, handler.Get(), &op);
  if (FAILED(hr)) {
    fwprintf(stderr, L"ActivateAudioInterfaceAsync failed 0x%08X\n", hr);
    return 1;
  }
  WaitForSingleObject(handler->done, INFINITE);
  if (FAILED(handler->result) || !handler->client) {
    fwprintf(stderr, L"activation failed 0x%08X\n", handler->result);
    return 1;
  }
  IAudioClient* client = handler->client;

  WAVEFORMATEX fmt = {};
  fmt.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
  fmt.nChannels = 2;
  fmt.nSamplesPerSec = 48000;
  fmt.wBitsPerSample = 32;
  fmt.nBlockAlign = 8;
  fmt.nAvgBytesPerSec = 48000 * 8;
  HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                          AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                              AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,
                          200000, 0, &fmt, nullptr);
  if (FAILED(hr)) {
    fwprintf(stderr, L"IAudioClient::Initialize failed 0x%08X\n", hr);
    return 1;
  }
  client->SetEventHandle(ready);
  IAudioCaptureClient* capture = nullptr;
  hr = client->GetService(IID_PPV_ARGS(&capture));
  if (FAILED(hr)) {
    fwprintf(stderr, L"GetService failed 0x%08X\n", hr);
    return 1;
  }
  FILE* f = _wfopen(argv[2], L"wb");
  if (!f) {
    fwprintf(stderr, L"cannot open output\n");
    return 1;
  }
  WriteHeader(f, 0);
  uint64_t bytes = 0;
  const uint64_t target_frames = uint64_t(seconds * 48000.0);
  uint64_t frames_total = 0;
  std::vector<float> silence;
  client->Start();
  const ULONGLONG start = GetTickCount64();
  while (frames_total < target_frames) {
    WaitForSingleObject(ready, 100);
    UINT32 packet = 0;
    while (SUCCEEDED(capture->GetNextPacketSize(&packet)) && packet) {
      BYTE* data = nullptr;
      UINT32 frames = 0;
      DWORD flags = 0;
      if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
      if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
        silence.assign(size_t(frames) * 2, 0.0f);
        fseek(f, 0, SEEK_END);
        fwrite(silence.data(), 8, frames, f);
      } else {
        fseek(f, 0, SEEK_END);
        fwrite(data, 8, frames, f);
      }
      bytes += uint64_t(frames) * 8;
      frames_total += frames;
      capture->ReleaseBuffer(frames);
    }
    // Process loopback delivers nothing while the process is silent; keep wall-clock time by
    // padding with silence so the file's timeline matches real time.
    const uint64_t wall_frames = (GetTickCount64() - start) * 48;
    if (wall_frames > frames_total + 4800) {
      const uint64_t pad = wall_frames - frames_total;
      silence.assign(size_t(pad) * 2, 0.0f);
      fseek(f, 0, SEEK_END);
      fwrite(silence.data(), 8, size_t(pad), f);
      bytes += pad * 8;
      frames_total += pad;
    }
    WriteHeader(f, uint32_t(bytes));
  }
  client->Stop();
  WriteHeader(f, uint32_t(bytes));
  fclose(f);
  wprintf(L"wrote %llu frames (%.1f s)\n", frames_total, frames_total / 48000.0);
  return 0;
}
