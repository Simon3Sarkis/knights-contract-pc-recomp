// Knights Contract's pause menu style: black sinking into deep red, a dark stone slab with chipped
// edges, white text with a faint red light, the focus a streak of embers behind the text. All drawn
// from polygons.
// Copy it into the game's src and give MakePauseMenuStyle's result to rex::ui::PauseMenuConfig.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include <rex/ui/overlay/pause_menu_style.h>

namespace pause_styles::knights_contract {

// A slab's outline: the part's edges with bites out of them, different for each `seed`. `tall`: how
// many bites the left and right side get (few for low slabs).
inline std::vector<rex::ui::pause_menu::Point> Slab(uint32_t seed, float out, float bite,
                                                    int tall) {
  using namespace rex::ui::pause_menu;
  uint32_t state = seed * 7919u + 17u;
  auto random = [&] {
    state = state * 1664525u + 1013904223u;
    return float(state >> 8) / 16777216.0f;
  };
  std::vector<Point> points;
  // Along the four sides, clockwise; the corners are broken off a little.
  auto side = [&](int which, int pieces) {
    for (int i = 0; i < pieces; ++i) {
      float at = (float(i) + 0.15f + 0.7f * random()) / float(pieces);
      const float in = bite * (random() < 0.3f ? 0.5f + 0.5f * random() : 0.25f * random()) - out;
      const float turn = which >= 2 ? 1.0f - at : at;
      if (which == 0)
        points.push_back({At(turn), Near(in)});
      if (which == 1)
        points.push_back({Far(-in), At(turn)});
      if (which == 2)
        points.push_back({At(turn), Far(-in)});
      if (which == 3)
        points.push_back({Near(in), At(turn)});
    }
  };
  points.push_back({Near(bite * 1.4f - out), Near(-out)});
  side(0, 11);
  points.push_back({Far(-bite * 0.9f + out), Near(-out)});
  points.push_back({Far(out), Near(bite * 1.2f - out)});
  side(1, tall);
  points.push_back({Far(out), Far(-bite * 1.6f + out)});
  points.push_back({Far(-bite * 1.3f + out), Far(out)});
  side(2, 12);
  points.push_back({Near(bite * 0.8f - out), Far(out)});
  points.push_back({Near(-out), Far(-bite * 1.1f + out)});
  side(3, tall);
  points.push_back({Near(-out), Near(bite - out)});
  return points;
}

inline rex::ui::PauseMenuStyle MakePauseMenuStyle() {
  using namespace rex::ui::pause_menu;
  PauseMenuStyle s;

  auto& l = s.layout;
  l.row_height = 60;
  l.row_gap = 6;
  l.row_padding = 34;
  l.title_top = 84;
  l.title_height = 76;
  l.rows_top = 220;
  l.panel_top = 194;
  l.panel_gap = 70;
  l.panel_padding = 40;
  l.setting_gap = 4;
  l.footer_bottom = 36;

  constexpr Color kGlow = 0xFF2A10B0;
  s.title = {46, 0xFFFFFFFF, 0x000000C0, 2, 3, 0xFF2A10FF, 7};
  s.row = {23, 0xEDE8E4FF, 0x000000D0, 1, 2, kGlow, 3};
  s.row_focused = {25, 0xFFFFFFFF, 0x200000FF, 1, 2, 0xFF6A20FF, 5};
  s.row_open = {23, 0xFFD9A8FF, 0x000000D0, 1, 2, kGlow, 3};
  s.panel_title = {27, 0xFFFFFFFF, 0x000000C0, 1, 2, 0xFF2A10C0, 4};
  s.help = {20, 0xE8E3DEFF, 0x000000C0, 1, 1};
  s.tab = {17, 0xB4AEA8FF, 0x000000C0, 1, 1};
  s.tab_open = {18, 0xFFFFFFFF, 0x000000C0, 1, 1, 0xFF5018E0, 4};
  s.setting = {19, 0xE8E3DEFF, 0x000000C0, 1, 1};
  s.setting_focused = {19, 0xFFFFFFFF, 0x200000FF, 1, 2};
  s.value = {18, 0xE8E3DEFF, 0x000000C0, 1, 1};
  s.value_focused = {18, 0xFFFFFFFF, 0x200000FF, 1, 2};
  s.restart = {12, 0xFF9A66FF};
  s.restart_focused = {12, 0xFFE6C8FF, 0x200000FF, 1, 1};
  s.box_title = {29, 0xFFFFFFFF, 0x000000C0, 1, 2, 0xFF2A10C0, 4};
  s.box_text = {20, 0xE8E3DEFF, 0x000000C0, 1, 1};
  s.button = {21, 0xD8D2CCFF, 0x000000C0, 1, 1};
  s.button_focused = {22, 0xFFFFFFFF, 0x200000FF, 1, 2, 0xFF6A20FF, 4};
  s.footer = {18, 0xE8E3DEFF, 0x000000E0, 1, 1};

  s.scrim = {
      Fill({}, Down(0x050203C0, 0x300406D8)),
      Radial({{-0.25f, 0, true}, {0.45f, 0, true}, {0.55f, 0, true}, {1.35f, 0, true}}, 0x8E0C0A70),
      Radial({{0.45f, 0, true}, {0.62f, 0, true}, {1.3f, 0, true}, {1.4f, 0, true}}, 0x7A0A0860),
      Fill({WindowNear(), WindowNear(), WindowFar(), {0.35f, 0, true}},
           Down(0x000000A0, 0x00000000)),
  };
  s.title_part = {
      Stroke({{Near(-10), Far(4)}, {Near(150), Far(1)}, {Near(420), Far(6)}, {Near(620), Far(3)}},
             Across(0xFFB040FF, 0xC42C0E00), 3, 0.8f, true, 12),
  };

  // Stone: shadow, a light rim along the upper edge, the body, chips and two cracks.
  const auto slab = [](uint32_t seed, float out, int tall) {
    Shape shade = Polygon(Slab(seed, out + 5, 16, tall), Flat(0x00000090));
    Shape rim = Polygon(Slab(seed, out, 16, tall), Down(0x8A8682FF, 0x3A3736FF));
    Shape body = Polygon(Slab(seed, out - 2.5f, 16, tall), Down(0x565352F6, 0x1E1C1CF6));
    return Shapes{
        std::move(shade),
        std::move(rim),
        std::move(body),
        Specks(Slab(seed, out - 8, 16, tall), Down(0x00000048, 0x00000060), 90, 16, seed + 1),
        Specks(Slab(seed, out - 8, 16, tall), Down(0xFFFFFF1C, 0xFFFFFF0C), 60, 11, seed + 2),
        Stroke({{Far(-90), Near(-out)},
                {Far(-76), Near(26 - out)},
                {Far(-44), Near(40 - out)},
                {Far(-30), Near(74 - out)}},
               Flat(0x00000080), 2.5f, 0.8f),
        Stroke({{Far(-30), Far(out)}, {Far(-52), Far(out - 30)}, {Far(-46), Far(out - 52)}},
               Flat(0x00000080), 2.5f, 0.8f),
    };
  };
  s.column = slab(3, 24, 8);
  s.help_panel = slab(5, 0, 3);
  s.settings_panel = slab(8, 0, 9);
  s.box = slab(11, 0, 4);
  s.box_scrim = {Fill({}, Down(0x000000A8, 0x200204C0))};

  // Embers: a wide soft light, a streak that thins out, a hot core, sparks round it.
  const auto ember = [](uint32_t seed) {
    return Shapes{
        Stroke({{Near(-30), At(0.52f)},
                {At(0.3f), At(0.46f)},
                {At(0.7f), At(0.54f)},
                {Far(16), At(0.48f)}},
               Across(0xE8601CC0, 0xA0200A50), 14, 0.9f, true, 30),
        Stroke({{Near(-26), At(0.6f)},
                {At(0.2f), At(0.5f)},
                {At(0.55f), At(0.58f)},
                {Far(-6), At(0.5f)}},
               Across(0xF07A20E8, 0xB8280C70), 26, 0.95f, true, 12),
        Stroke({{Near(-34), At(0.74f)},
                {At(0.25f), At(0.8f)},
                {At(0.7f), At(0.7f)},
                {Far(-20), At(0.76f)}},
               Across(0xFFD880FF, 0xFF8A3000), 4, 0.95f, true, 9),
        Specks(
            {{Near(-10), Near(4)}, {Far(-30), Near(10)}, {Far(-10), Far(-6)}, {Near(-20), Far(0)}},
            Across(0xFFE0A0FF, 0xFF7A2090), 22, 6, seed),
    };
  };
  s.row_focused_part = ember(21);
  s.row_part = {Fill({Near(30), Far(2), Far(-30), Far(3)}, Across(0xFFFFFF30, 0xFFFFFF00))};
  s.row_open_part = {
      Stroke({{Near(-14), At(0.52f)}, {At(0.3f), At(0.46f)}, {Far(-10), At(0.52f)}},
             Across(0xA03A14B0, 0x60180800), 34, 0.8f, true, 6),
  };
  s.tabs_part = {Stroke({{Near(0), Far(0)}, {At(0.5f), Far(1)}, {Far(0), Far(0)}},
                        Across(0x9A6A4AFF, 0x4A2A2060), 2, 0.4f)};
  s.tab_open_part = {
      Glow({Near(18), Far(-4), Far(-18), Far(0)}, Flat(0xFF6A20B0), 12),
      Stroke({{Near(4), Far(-1)}, {At(0.5f), Far(-3)}, {Far(-4), Far(-1)}},
             Across(0xFFD070FF, 0xE04A14FF), 5, 0.8f),
  };
  s.setting_part = {Fill({}, Across(0x00000050, 0x00000030))};
  s.setting_focused_part = {
      Fill({}, Across(0xD8581CF0, 0x7A1408D8)),
      Fill({Near(0), Near(0), Far(0), At(0.5f)}, Down(0xFFC05858, 0xFFC05800)),
      Stroke({{Near(-6), Far(-1)}, {At(0.4f), Far(0)}, {Far(6), Far(-1)}},
             Across(0xFFD070FF, 0xFF802040), 4, 0.9f, false, 6),
  };
  s.settings_help = {Fill({}, Flat(0x00000068))};
  s.button_part = {
      Polygon({{Near(6), Near(0)},
               {Far(-3), Near(2)},
               {Far(0), Far(-7)},
               {Far(-9), Far(0)},
               {Near(3), Far(-2)},
               {Near(0), Near(9)}},
              Down(0x6A6664FF, 0x343130FF)),
  };
  s.button_focused_part = {
      Glow(Inset(4), Flat(0xFF6A20A0), 20, 8),
      Polygon({{Near(6), Near(0)},
               {Far(-3), Near(2)},
               {Far(0), Far(-7)},
               {Far(-9), Far(0)},
               {Near(3), Far(-2)},
               {Near(0), Near(9)}},
              Down(0xF08024FF, 0xB02A0CFF)),
  };
  s.footer_part = {
      Fill({WindowNear(), Near(-20), WindowFar(), WindowFar()}, Down(0x00000000, 0x000000B0)),
  };

  s.arrow = 0xFFB07090;
  s.arrow_focused = 0xFFF0D0FF;
  s.track = 0xFFFFFF24;
  s.track_focused = 0x00000060;
  s.mark = 0xE07038FF;
  s.mark_focused = 0xFFE8B0FF;
  s.scroll_track = 0x00000070;
  s.scroll_thumb = 0xE0642CFF;
  s.key_fill = 0xDAD5CFFF;
  s.key_edge = 0x5A4A44FF;
  s.key_text = 0x1C1614FF;
  s.pad_fill = 0x1A1414FF;
  s.pad_edge = 0xC0A89880;
  return s;
}

}  // namespace pause_styles::knights_contract
