// Knights Contract PC port: pointing at a row of the game's menus takes the focus there, a click on it
// picks it, a click beside the rows does nothing (owner, 2026-12-21).
//
// The game's Flash movies have no mouse code, but nothing here has to be guessed from the picture:
// - where the rows are: each movie places its rows at fixed spots of its 1280 x 720 stage
//   (tools/gfx_bounds.py reads them); the boxes below are those spots;
// - which row has the focus: the screen's object holds it (options +0x1D4, episode select +0x270, ...) or,
//   for the three movies that move their cursor themselves (title, Yes / No box, continue), a variable of
//   the movie, read with the game's own call (sub_8236B050).
// The focus moves the way the game moves it: the screen is given the last d-pad step onto the row (from the
// row beside it), so the game plays its own sound, animation and help line, however far the row is.
//
// Rules: only a mouse that moves takes the focus, a resting one never does, so the pad and the keys keep it.
// A row that can't be picked (no CONTINUE without a save, a locked costume) is no row. On a row with a value
// a click on its arrows changes the value, and a click elsewhere on it only takes the focus.
//
// Not covered (their click stays a plain A): the witchcraft / equipment / combo pages, the map, the
// brightness picture. Switch: kc_menu_hover (off = a click is A wherever the pointer is, as before).

#include "kc_menu_rows.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iterator>
#include <mutex>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include "generated/default/knightscontract_init.h"
#include "kc_mouse.h"
#include "kc_pause.h"

REXCVAR_DEFINE_BOOL(kc_menu_hover, true, "Knights Contract",
                    "Mouse in the game's menus: pointing at a row highlights it and a click picks the row "
                    "under the pointer (off = a click confirms the highlighted row, wherever the pointer is)");
REXCVAR_DECLARE(bool, kc_menu_mouse);
REXCVAR_DECLARE(bool, mnk_mode);
REXCVAR_DECLARE(bool, kc_log_menu_input);

namespace kc {
namespace {

// The UI input's bits (NOTES 24): the d-pad's and the stick's.
constexpr uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kA = 0x4000;
constexpr uint16_t kPadUp = 0x0001, kPadDown = 0x0002, kPadLeft = 0x0004, kPadA = 0x1000;
constexpr uint32_t kFlashManagerPtr = 0x82C4A8B4;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

struct Box {
  float x0, y0, x1, y1;
  bool Has(float x, float y, float pad = 4.0f) const {
    return x >= x0 - pad && x <= x1 + pad && y >= y0 - pad && y <= y1 + pad;
  }
};

struct Row {
  Box box;
  bool enabled = true;
  bool confirm = true;             // a click picks it (else it only takes the focus)
  float arrow_l = 0, arrow_r = 0;  // the arrows' centres, if it has a value
  float arrow_y = 0;
};

// --- The pointer ---------------------------------------------------------------------------------------
struct Pointer {
  float x = -1, y = -1;
  bool moved = false;  // since a screen last looked
  bool clicked = false;
  float click_x = 0, click_y = 0;
  int64_t click_ms = 0;
};
std::mutex g_mutex;  // the pointer and the claims
Pointer g_pointer;

// Who is on top. A screen says so at each of its updates; a lower one then leaves the mouse alone.
enum Level { kTitle = 0, kScreen, kPopup, kLevels };
struct Claim {
  int64_t ms = -1000000;
  bool rows = false;
};
Claim g_claims[kLevels];
constexpr int64_t kClaimMs = 150;
int64_t g_options_top_ms = -1000000;  // the options' first page last updated (under g_mutex)

bool On() {
  return REXCVAR_GET(kc_menu_hover) && REXCVAR_GET(kc_menu_mouse) && REXCVAR_GET(mnk_mode) && !PauseMenuUp();
}

// True: this screen is on top. rows: its rows are known, so a click is theirs.
bool TakeClaim(Level level, bool rows) {
  std::lock_guard lock(g_mutex);
  const int64_t now = NowMs();
  g_claims[level] = {now, rows};
  for (int i = level + 1; i < kLevels; ++i) {
    if (now - g_claims[i].ms < kClaimMs) return false;
  }
  return true;
}

// --- What the mouse asks of the screen on top (game thread) ------------------------------------------
struct Wish {
  uint32_t screen = 0;  // the list it is about
  int64_t since = 0;
  int target = -1;      // the row to go to
  bool pick = false;    // ... then confirm it
  int arrow = 0;        // ... or change its value
  int64_t asked = 0;    // when the screen was last told to move there
  int focus = -1;       // for the log
};
Wish g_wish;

struct Order {
  enum Kind { kNone, kMove, kPick, kArrow } kind = kNone;
  int row = -1;    // kMove
  int arrow = 0;   // kArrow: -1 left, 1 right
};

int RowAt(const std::vector<Row>& rows, float x, float y) {
  // Rows can touch: the one whose middle is nearest.
  int best = -1;
  float best_d = 1e9f;
  for (size_t i = 0; i < rows.size(); ++i) {
    const Box& b = rows[i].box;
    if (!rows[i].enabled || !b.Has(x, y)) continue;
    const float d = std::fabs(y - (b.y0 + b.y1) / 2);
    if (d < best_d) best = int(i), best_d = d;
  }
  return best;
}

Order Decide(uint32_t screen, const std::vector<Row>& rows, int focus, int64_t patience_ms = 250) {
  const int64_t now = NowMs();
  Pointer p;
  {
    std::lock_guard lock(g_mutex);
    p = g_pointer;
    g_pointer.moved = g_pointer.clicked = false;
  }
  if (screen != g_wish.screen) {
    // A new list under a resting mouse keeps its own focus.
    g_wish = Wish{.screen = screen, .since = now};
    if (REXCVAR_GET(kc_log_menu_input)) REXLOG_INFO("kc rows: list {:08X}, {} rows, focus {}", screen, rows.size(), focus);
    p.moved = false;
  }
  if (focus != g_wish.focus) {
    if (REXCVAR_GET(kc_log_menu_input)) REXLOG_INFO("kc rows: focus {} -> {}", g_wish.focus, focus);
    g_wish.focus = focus;
  }
  if (p.clicked && p.click_ms >= g_wish.since && now - p.click_ms < 500) {
    const int hit = RowAt(rows, p.click_x, p.click_y);
    if (REXCVAR_GET(kc_log_menu_input)) {
      REXLOG_INFO("kc rows: click {:.0f},{:.0f} -> row {}", p.click_x, p.click_y, hit);
    }
    g_wish.target = hit;
    g_wish.pick = false;
    g_wish.arrow = 0;
    g_wish.asked = 0;
    if (hit >= 0) {
      const Row& r = rows[size_t(hit)];
      const bool on_arrow_row = r.arrow_r > 0 && std::fabs(p.click_y - r.arrow_y) <= 22;
      if (on_arrow_row && std::fabs(p.click_x - r.arrow_l) <= 24) g_wish.arrow = -1;
      if (on_arrow_row && std::fabs(p.click_x - r.arrow_r) <= 24) g_wish.arrow = 1;
      g_wish.pick = !g_wish.arrow && r.confirm;
    }
  } else if (p.moved && !g_wish.pick && !g_wish.arrow) {
    const int hit = RowAt(rows, p.x, p.y);
    if (hit != g_wish.target) g_wish.asked = 0;
    g_wish.target = hit;
  }
  if (g_wish.target < 0) return {};
  if (g_wish.target >= int(rows.size())) {
    g_wish.target = -1;
    return {};
  }
  if (g_wish.target == focus) {
    Order order;
    if (g_wish.pick) order.kind = Order::kPick;
    if (g_wish.arrow) order.kind = Order::kArrow, order.arrow = g_wish.arrow;
    g_wish.target = -1;
    g_wish.pick = false;
    g_wish.arrow = 0;
    return order;
  }
  if (!g_wish.asked) {
    g_wish.asked = now;
    return {.kind = Order::kMove, .row = g_wish.target};
  }
  if (now - g_wish.asked > patience_ms) {  // the game didn't go there: leave its focus alone
    if (REXCVAR_GET(kc_log_menu_input)) REXLOG_INFO("kc rows: row {} not reached", g_wish.target);
    g_wish.target = -1;
    g_wish.pick = false;
    g_wish.arrow = 0;
  }
  return {};
}

// --- Keys for a screen that asks the game's UI input -------------------------------------------------
std::deque<uint32_t> g_script;  // one entry an update (a value of the game's own options: A, arrow, A)
uint32_t g_keys = 0;            // this update's

// --- The game's own calls -----------------------------------------------------------------------------
template <typename... Args>
uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), Args... args) {
  PPCContext c = ctx;
  PPCRegister* regs[] = {&c.r3, &c.r4, &c.r5, &c.r6, &c.r7};
  int i = 0;
  ((regs[i++]->u64 = uint32_t(args)), ...);
  fn(c, base);
  return c.r3.u32;
}

uint32_t GuestText(const char* s) {
  const size_t n = std::char_traits<char>::length(s) + 1;
  const uint32_t p = rex::system::kernel_memory()->SystemHeapAlloc(uint32_t(n));
  std::copy_n(s, n, reinterpret_cast<char*>(rex::system::kernel_memory()->TranslateVirtual(p)));
  return p;
}

// A number a movie holds (0 when it has none by that name). The game keeps a copy and refreshes it every
// Flash update, so it can be one frame old.
int MovieNumber(PPCContext& ctx, uint8_t* base, uint32_t movie, uint32_t name) {
  PPCContext c = ctx;
  c.r3.u64 = REX_LOAD_U32(kFlashManagerPtr);
  c.r4.u64 = movie;
  c.r5.u64 = name;
  sub_8236B050(c, base);
  return std::isfinite(c.f1.f64) ? int(c.f1.f64) : 0;
}
bool MovieAlive(PPCContext& ctx, uint8_t* base, uint32_t movie) {
  const uint32_t manager = REX_LOAD_U32(kFlashManagerPtr);
  if (!manager) return false;
  const uint32_t entry = Call(ctx, base, sub_82362A50, manager, movie);
  return entry && REX_LOAD_U32(entry + 68);  // +68: loaded (the screens' own test)
}
void Sound(PPCContext& ctx, uint8_t* base, uint32_t id) { Call(ctx, base, sub_822C4550, id); }
void Play(PPCContext& ctx, uint8_t* base, uint32_t task, uint32_t label) {
  Call(ctx, base, __imp__sub_823631B0, REX_LOAD_U32(task + 372), label, 1);
}

// A list the game scrolls: index in the whole list, row in the window.
struct Scroll {
  uint32_t index, row;  // the fields' offsets
};
// The last step onto `row` of the window: the row beside it gets the focus, then one d-pad step.
void StepOnto(uint8_t* base, uint32_t task, Scroll s, int row) {
  const int from = row > 0 ? row - 1 : 1;
  const int shift = from - int(REX_LOAD_U32(task + s.row));
  REX_STORE_U32(task + s.row, uint32_t(from));
  REX_STORE_U32(task + s.index, uint32_t(int(REX_LOAD_U32(task + s.index)) + shift));
  g_keys = row > from ? kDown : kUp;
}

// --- The Yes / No box and the continue screen ------------------------------------------------------------
struct Popup {
  uint32_t movie = 0xFFFFFFFF;
  int first_frame, end_frame;  // where it takes keys
  Box yes, no;
};
Popup g_dialog{.first_frame = 27, .end_frame = 40, .yes = {560, 368, 861, 405}, .no = {560, 410, 861, 447}};
Popup g_continue{.first_frame = 13, .end_frame = 63, .yes = {579, 366, 703, 398}, .no = {578, 404, 702, 436}};

void PopupRows(PPCContext& ctx, uint8_t* base, Popup& popup, bool dialog) {
  if (popup.movie == 0xFFFFFFFF) return;
  if (!MovieAlive(ctx, base, popup.movie)) {
    popup.movie = 0xFFFFFFFF;
    return;
  }
  static const uint32_t frame_name = GuestText("_currentFrame"), select = GuestText("i_select"),
                        enable_no = GuestText("_enable_yes_no"), enable_yes = GuestText("_enable_yes");
  const int frame = MovieNumber(ctx, base, popup.movie, frame_name);
  const bool asking = frame >= popup.first_frame && frame < popup.end_frame;
  const bool yes = !dialog || MovieNumber(ctx, base, popup.movie, enable_yes) != 0;
  const bool no = !dialog || MovieNumber(ctx, base, popup.movie, enable_no) != 0;
  if (dialog && !yes && !no) return;  // a notice without a button
  NoteMenuInputPoll();                // the screen under it waits and asks for no keys: still a menu
  if (!TakeClaim(kPopup, true) || !asking) return;
  std::vector<Row> rows{{.box = popup.yes, .enabled = yes}, {.box = popup.no, .enabled = no}};
  const int focus = MovieNumber(ctx, base, popup.movie, select);
  const Order order = Decide(0xD1000000u ^ popup.movie, rows, focus, 700);
  if (order.kind == Order::kMove) QueueMenuPress(order.row > focus ? kPadDown : kPadUp);
  if (order.kind == Order::kPick) QueueMenuPress(kPadA);
}

}  // namespace

void NotePointer(float x, float y) {
  std::lock_guard lock(g_mutex);
  // A desk bump or a move the system makes up is no move.
  if (std::fabs(x - g_pointer.x) < 1.5f && std::fabs(y - g_pointer.y) < 1.5f) return;
  g_pointer.x = x;
  g_pointer.y = y;
  g_pointer.moved = true;
}

void NoteMenuClick(float x, float y) {
  std::lock_guard lock(g_mutex);
  g_pointer.clicked = true;
  g_pointer.click_x = x;
  g_pointer.click_y = y;
  g_pointer.click_ms = NowMs();
}

bool MenuRowsUp() {
  if (!On()) return false;
  std::lock_guard lock(g_mutex);
  const int64_t now = NowMs();
  for (int i = kLevels - 1; i >= 0; --i) {
    if (now - g_claims[i].ms < kClaimMs) return g_claims[i].rows;
  }
  return false;
}

bool MenuBackIsStart() {
  if (!On()) return false;
  std::lock_guard lock(g_mutex);
  const int64_t now = NowMs();
  return now - g_options_top_ms < kClaimMs && now - g_claims[kPopup].ms >= kClaimMs;
}

uint32_t MenuRowKeys(bool pressed) {
  // The screens take directions from the repeating keys and A from the new ones.
  return pressed ? g_keys : (g_keys & ~kA);
}
void EndMenuRowKeys() { g_keys = 0; }

void NoteMovieText(uint32_t movie, const std::string& field) {
  if (field.rfind("_yes_text.", 0) == 0) g_dialog.movie = movie;
  if (field.rfind("continue_yes.", 0) == 0) g_continue.movie = movie;
}

void MenuRowsTick(PPCContext& ctx, uint8_t* base) {
  if (!On()) return;
  PopupRows(ctx, base, g_dialog, true);
  PopupRows(ctx, base, g_continue, false);
}

// The title: its movie keeps menuCursor (0-5) and, in the difficulty list, menuNewgameCursor. The cursor
// goes straight to the row; the movie shows it and, at any key, brings the help line up to date.
void TitleRows(PPCContext& ctx, uint8_t* base, uint32_t task) {
  if (!On()) return;
  const uint32_t movie = REX_LOAD_U32(task + 372);
  if (!MovieAlive(ctx, base, movie)) return;
  static const uint32_t frame_name = GuestText("_currentFrame"), cursor = GuestText("menuCursor"),
                        cursor_max = GuestText("menuCursorMax"), level = GuestText("menuNewgameCursor"),
                        level_max = GuestText("menuNewgameCursorMax"), can_continue = GuestText("select_continue_enable"),
                        can_load = GuestText("select_loadgame_enable"), key_lock = GuestText("keyLock"),
                        decided = GuestText("_isDecideTmp");
  const int frame = MovieNumber(ctx, base, movie, frame_name);
  if (frame < 47 || frame >= 139) return;  // the logo and Press START: a click is A
  if (!TakeClaim(kTitle, true)) return;
  const bool levels = frame >= 55 && frame < 65;
  const bool moving = frame >= 49 && frame < 55;  // from NEW GAME to the difficulty list
  if (moving || MovieNumber(ctx, base, movie, key_lock) == 1 ||
      (!levels && MovieNumber(ctx, base, movie, decided) == 1)) {
    return;
  }
  std::vector<Row> rows;
  if (levels) {
    const int last = MovieNumber(ctx, base, movie, level_max);
    constexpr Box kLevelRows[5] = {
        {720, 181, 1064, 218}, {686, 229, 1064, 267}, {649, 277, 1063, 315}, {560, 323, 1062, 361}, {559, 369, 1062, 407}};
    for (int i = 0; i < 5; ++i) rows.push_back({.box = kLevelRows[i], .enabled = i <= last});
  } else {
    const int last = MovieNumber(ctx, base, movie, cursor_max);
    constexpr Box kMenuRows[6] = {{306, 118, 578, 169}, {363, 189, 633, 241}, {401, 260, 685, 312},
                                  {447, 327, 708, 379}, {474, 396, 735, 444}, {504, 463, 765, 514}};
    for (int i = 0; i < 6; ++i) rows.push_back({.box = kMenuRows[i], .enabled = i <= last});
    rows[1].enabled = MovieNumber(ctx, base, movie, can_continue) != 0;
    rows[2].enabled = MovieNumber(ctx, base, movie, can_load) != 0;
  }
  const uint32_t var = levels ? level : cursor;
  const int focus = MovieNumber(ctx, base, movie, var);
  static int help_for = -1;  // the row whose help line is still to come
  const Order order = Decide(0x71000000u | uint32_t(levels), rows, focus, 500);
  if (order.kind == Order::kMove) {
    Call(ctx, base, __imp__sub_82364E00, task, var, order.row);
    Sound(ctx, base, 0);
    help_for = order.row;
    return;
  }
  if (order.kind == Order::kPick) {
    QueueMenuPress(kPadA);  // any key updates the help line too
    help_for = -1;
  } else if (help_for >= 0 && help_for == focus) {
    QueueMenuPress(kPadLeft);  // a key the title does nothing with
    help_for = -1;
  }
}

// The options screen (state +0x1D4; NOTES 23, 24): each row has a state, the state after it is its value
// being edited (the game's own pages: A starts and ends that). The rows' frame labels are absolute, so the
// move is the game's own (sound, label, state 1 / 0 until the movie answers), straight to the row.
void OptionRows(PPCContext& ctx, uint8_t* base, uint32_t task, bool pc_page, int pc_rows) {
  g_keys = 0;
  if (!On()) return;
  struct OptionRow {
    uint32_t state, label;
    Box box;
    float arrow_l = 0, arrow_r = 0, arrow_y = 0;
  };
  static const OptionRow kTop[] = {{2, GuestText("option_sound"), {297, 270, 631, 312}},
                                   {3, GuestText("option_system"), {297, 333, 631, 375}},
                                   {4, GuestText("option_pad"), {297, 395, 631, 437}}};
  static const OptionRow kSound[] = {{5, GuestText("sound_bgm"), {305, 262, 940, 315}, 615, 923, 288},
                                     {7, GuestText("sound_se"), {305, 341, 940, 394}, 615, 923, 367},
                                     {9, GuestText("sound_default"), {305, 424, 749, 463}}};
  static const OptionRow kSystem[] = {{12, GuestText("sys_brightness"), {304, 224, 980, 262}},
                                      {14, GuestText("cam_horizontal"), {304, 265, 980, 300}, 692, 965, 282},
                                      {16, GuestText("cam_vertical"), {304, 307, 980, 343}, 692, 965, 325},
                                      {18, GuestText("sys_subtitles"), {304, 351, 980, 389}, 692, 965, 370},
                                      {20, GuestText("sys_tutorial"), {304, 396, 980, 435}, 692, 965, 414},
                                      {22, GuestText("sys_default"), {304, 460, 783, 499}}};
  static const OptionRow kPad[] = {{25, GuestText("option_padA"), {175, 189, 970, 227}, 634, 949, 207},
                                   {29, GuestText("option_padvib"), {175, 309, 440, 393}, 210, 405, 373},
                                   {27, GuestText("option_autocombo"), {175, 408, 440, 492}, 210, 405, 472},
                                   {31, GuestText("option_default"), {175, 499, 582, 534}}};
  const struct {
    const OptionRow* rows;
    int count;
  } pages[] = {{kTop, 3}, {kSound, 3}, {kSystem, 6}, {kPad, 4}};
  const uint32_t state = REX_LOAD_U32(task + 0x1D4);
  int page = -1, focus = -1;
  bool editing = false;
  for (int p = 0; p < 4 && page < 0; ++p) {
    for (int i = 0; i < pages[p].count; ++i) {
      const OptionRow& r = pages[p].rows[i];
      if (state != r.state && !(r.arrow_r > 0 && state == r.state + 1)) continue;
      page = p;
      focus = i;
      editing = state != r.state;
      break;
    }
  }
  const bool between = state <= 1;  // the movie is on its way to a row
  if (!TakeClaim(kScreen, page >= 0 || between)) return;
  if (!g_script.empty() && !between) {
    g_keys = g_script.front();
    g_script.pop_front();
    return;
  }
  if (page < 0) return;
  if (page == 0) {
    std::lock_guard lock(g_mutex);
    g_options_top_ms = NowMs();
  }
  std::vector<Row> rows;
  for (int i = 0; i < pages[page].count; ++i) {
    const OptionRow& r = pages[page].rows[i];
    Row row{.box = r.box, .confirm = r.arrow_r <= 0, .arrow_l = r.arrow_l, .arrow_r = r.arrow_r, .arrow_y = r.arrow_y};
    if (page == 2 && pc_page && i < 5) row.enabled = i < pc_rows;
    if (editing && i != focus) row.enabled = false;  // the value first
    rows.push_back(row);
  }
  const Order order = Decide(0x0B000000u | uint32_t(page) | (pc_page ? 16u : 0u), rows, focus);
  switch (order.kind) {
    case Order::kMove: {
      const OptionRow& r = pages[page].rows[order.row];
      Sound(ctx, base, 0);
      Play(ctx, base, task, r.label);
      REX_STORE_U32(task + 0x1D4, page == 0 ? 1 : 0);
      break;
    }
    case Order::kPick: g_keys = kA; break;
    case Order::kArrow: {
      const uint32_t key = order.arrow < 0 ? kLeft : kRight;
      if (editing || pc_page) {
        g_keys = key;
      } else {
        g_keys = kA;
        g_script = {key, kA};
      }
      break;
    }
    default: break;
  }
}

// The pause menu's SYSTEM tab (state +0x1E0): two rows, each with its Yes / No.
void PauseSystemRows(PPCContext& ctx, uint8_t* base, uint32_t task) {
  g_keys = 0;
  if (!On()) return;
  const uint32_t state = REX_LOAD_U32(task + 0x1E0);
  if (!TakeClaim(kScreen, state <= 5) || state > 5) return;
  const bool asking = state != 0 && state != 3;
  std::vector<Row> rows;
  int focus = 0;
  if (asking) {
    rows = {{.box = {500, 498, 780, 533}}, {.box = {500, 540, 780, 575}}};
    focus = state == 2 || state == 5;
  } else {
    rows = {{.box = {442, 232, 838, 268}}, {.box = {442, 288, 838, 328}}};
    focus = state == 3;
  }
  const Order order = Decide(0x5E000000u | (asking ? state / 3 + 1 : 0), rows, focus);
  if (order.kind == Order::kMove) g_keys = order.row > focus ? kDown : kUp;
  if (order.kind == Order::kPick) g_keys = kA;
}

namespace {

// Ten rows of 32.7 pixels: the grimoire, the galleries.
std::vector<Row> TenRows(float x0, float x1, float y0, float pitch, bool confirm) {
  std::vector<Row> rows;
  for (int i = 0; i < 10; ++i) {
    const float y = y0 + pitch * float(i);
    rows.push_back({.box = {x0, y, x1, y + pitch - 4}, .confirm = confirm});
  }
  return rows;
}

// EXTRA (sub_821719C0, in the episode select screen; state +468).
void ExtraRows(PPCContext& ctx, uint8_t* base, uint32_t task) {
  const uint32_t state = REX_LOAD_U32(task + 468);
  if (state <= 2) {
    const std::vector<Row> rows{{.box = {229, 285, 504, 327}}, {.box = {229, 342, 504, 384}}, {.box = {229, 399, 504, 441}}};
    const Order order = Decide(0xE8000000u, rows, int(state));
    // Three rows that wrap: every row is one step away.
    if (order.kind == Order::kMove) g_keys = (order.row - int(state) + 3) % 3 == 1 ? kDown : kUp;
    if (order.kind == Order::kPick) g_keys = kA;
  } else if (state == 3) {
    if (REX_LOAD_U32(task + 480)) return;
    const Order order = Decide(0xE8000003u, TenRows(148, 462, 258, 32.7f, true), int(REX_LOAD_U32(task + 476)));
    if (order.kind == Order::kMove) StepOnto(base, task, {472, 476}, order.row);
    if (order.kind == Order::kPick) g_keys = kA;
  } else if (state <= 6) {
    if (REX_LOAD_U32(task + 492)) return;  // a picture is open
    std::vector<Row> rows = TenRows(146, 456, 258, 32.7f, true);
    // The three tabs: a click only (pointing at them would turn the page).
    const Box tabs[3] = {{135, 170, 377, 206}, {387, 170, 628, 206}, {638, 170, 880, 206}};
    {
      std::lock_guard lock(g_mutex);
      if (g_pointer.clicked) {
        for (int i = 0; i < 3; ++i) {
          if (!tabs[i].Has(g_pointer.click_x, g_pointer.click_y)) continue;
          g_pointer.clicked = false;
          const int by = (i - int(state - 4) + 3) % 3;
          if (by) g_keys = by == 1 ? kRight : kLeft;
          return;
        }
      }
    }
    const Order order = Decide(0xE8000000u | state, rows, int(REX_LOAD_U32(task + 488)));
    if (order.kind == Order::kMove) StepOnto(base, task, {484, 488}, order.row);
    if (order.kind == Order::kPick) g_keys = kA;
  } else if (state <= 14) {
    // Costumes: Heinrich's column left (+576), Gretchen's right (+580), +584 = the left one has the focus.
    if (REX_LOAD_U32(task + 608) || REX_LOAD_U32(task + 612)) return;  // asking, saving
    constexpr uint32_t kOwned = 0x82C4B418;  // costumes 1-3 of each
    std::vector<Row> rows;
    for (int i = 0; i < 8; ++i) {
      const int k = i % 4, column = i / 4;
      const float y = 296 + 43.7f * float(k);
      rows.push_back({.box = {column ? 910.f : 146.f, y, column ? 1155.f : 380.f, y + 36},
                      .enabled = k == 0 || REX_LOAD_U32(kOwned + 4 * uint32_t(column * 3 + k - 1)) != 0});
    }
    const bool left = REX_LOAD_U32(task + 584) != 0;
    const int focus = left ? int(REX_LOAD_U32(task + 576)) : 4 + int(REX_LOAD_U32(task + 580));
    const Order order = Decide(0xE8000007u, rows, focus);
    if (order.kind == Order::kMove) {
      const int k = order.row % 4;
      REX_STORE_U32(task + 584, order.row < 4 ? 1 : 0);
      REX_STORE_U32(task + (order.row < 4 ? 576 : 580), uint32_t(k ? k - 1 : 1));
      g_keys = k ? kDown : kUp;
    }
    if (order.kind == Order::kPick) g_keys = kA;
  }
}

// Episode select (sub_8216F3A8): state +652, row +624, the open list's index +628 and row +636.
void EpisodeRows(PPCContext& ctx, uint8_t* base, uint32_t task) {
  const uint32_t state = REX_LOAD_U32(task + 652);
  const bool asking = state == 1 && REX_LOAD_U32(task + 640);
  if (!TakeClaim(kScreen, (state <= 1 && !asking) || state == 6)) return;
  if (state == 6) {
    ExtraRows(ctx, base, task);
  } else if (state == 0) {
    const uint32_t saves = REX_LOAD_U32(0x82C324AC);  // the save manager: +328, no saving
    std::vector<Row> rows{{.box = {198, 168, 516, 389}, .arrow_l = 211, .arrow_r = 501, .arrow_y = 227},  // the difficulty and its episodes
                          {.box = {234, 434, 488, 466}}, {.box = {234, 469, 488, 500}}, {.box = {234, 503, 488, 534}},
                          {.box = {234, 537, 488, 568}, .enabled = !saves || !REX_LOAD_U32(saves + 328)},
                          {.box = {234, 571, 488, 604}}};
    const Order order = Decide(0xEB000000u, rows, int(REX_LOAD_U32(task + 624)));
    if (order.kind == Order::kMove) {
      const int from = order.row > 0 ? order.row - 1 : 1;
      REX_STORE_U32(task + 624, uint32_t(from));
      g_keys = order.row > from ? kDown : kUp;
    }
    if (order.kind == Order::kPick) g_keys = kA;
    if (order.kind == Order::kArrow) g_keys = order.arrow < 0 ? kLeft : kRight;
  } else if (state == 1 && !asking) {
    const int row = int(REX_LOAD_U32(task + 636)), index = int(REX_LOAD_U32(task + 628));
    // How far this difficulty has been played (the list's own test).
    const uint32_t progress = REX_LOAD_U32(REX_LOAD_U32(0x82C324E8) + 48);
    const int last = std::min(int(REX_LOAD_U32(progress + 4 * (REX_LOAD_U32(task + 632) + 19))) + 1, 20);
    std::vector<Row> rows;
    for (int i = 0; i < 4; ++i) {
      const float y = 258 + 32.2f * float(i);
      rows.push_back({.box = {240, y, 488, y + 30}, .enabled = index - row + i <= last});
    }
    const Order order = Decide(0xEB000001u, rows, row);
    if (order.kind == Order::kMove) StepOnto(base, task, {628, 636}, order.row);
    if (order.kind == Order::kPick) g_keys = kA;
  }
}

// Save / load: one slot at a time (the wheel or the d-pad turns them), so its panel is the one row.
void SaveRows(uint8_t* base, uint32_t task) {
  const bool busy = REX_LOAD_U32(task + 5660) || REX_LOAD_U32(task + 5644) || REX_LOAD_U32(task + 5652) ||
                    REX_LOAD_U32(task + 5664);
  if (!TakeClaim(kScreen, true) || busy) return;
  const Order order = Decide(0x5A000000u, {{.box = {482, 190, 850, 490}}}, 0);
  if (order.kind == Order::kPick) g_keys = kA;
}

// The pause menu's RECORD tab: TIPS (+496 = 1) and the episodes' records, ten rows each.
void RecordRows(PPCContext& ctx, uint8_t* base, uint32_t task) {
  if (!TakeClaim(kScreen, true) || !REX_LOAD_U32(task + 492)) return;
  const uint32_t tips = REX_LOAD_U32(task + 496);
  {
    std::lock_guard lock(g_mutex);
    const Box tab = tips ? Box{348, 208, 530, 246} : Box{194, 208, 343, 246};
    if (g_pointer.clicked && tab.Has(g_pointer.click_x, g_pointer.click_y, 0)) {
      g_pointer.clicked = false;
      g_keys = kRight;
      return;
    }
  }
  const Order order = Decide(0x5E000010u | tips, TenRows(192, 528, 253, 31.7f, false), int(REX_LOAD_U32(task + 504)));
  if (order.kind == Order::kMove) StepOnto(base, task, {500, 504}, order.row);
}

}  // namespace
}  // namespace kc

REX_HOOK_RAW(sub_8216F3A8) {
  if (kc::On()) kc::EpisodeRows(ctx, base, ctx.r3.u32);
  __imp__sub_8216F3A8(ctx, base);
  kc::EndMenuRowKeys();
}

REX_HOOK_RAW(sub_82182840) {
  if (kc::On()) kc::SaveRows(base, ctx.r3.u32);
  __imp__sub_82182840(ctx, base);
  kc::EndMenuRowKeys();
}

REX_HOOK_RAW(sub_82188E90) {
  if (kc::On()) kc::RecordRows(ctx, base, ctx.r3.u32);
  __imp__sub_82188E90(ctx, base);
  kc::EndMenuRowKeys();
}
