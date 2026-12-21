// Knights Contract's menu cursor: a chipped shard of dark steel with a cracked bevel and an ember edge, as the
// menus' broken stone and fire. Drawn from code, no game art.
#pragma once
#include <rex/ui/menu_cursor.h>

namespace kc {

inline rex::ui::MenuCursorStyle MakeMenuCursor() {
  using Layer = rex::ui::MenuCursorLayer;
  const std::vector<std::array<float, 2>> shard = {
      {0.0f, 0.0f},   {0.03f, 0.34f},  {0.0f, 0.42f},   {0.045f, 0.90f}, {0.15f, 0.73f}, {0.215f, 0.72f},
      {0.335f, 1.0f}, {0.375f, 0.83f}, {0.345f, 0.64f}, {0.43f, 0.585f}, {0.67f, 0.61f}, {0.44f, 0.385f},
      {0.40f, 0.39f}};
  const std::vector<std::array<float, 2>> bevel = {
      {0.045f, 0.10f}, {0.07f, 0.35f}, {0.045f, 0.44f}, {0.075f, 0.76f}, {0.16f, 0.52f}, {0.13f, 0.36f}};
  const std::vector<std::array<float, 2>> crack = {
      {0.13f, 0.20f}, {0.225f, 0.38f}, {0.20f, 0.47f}, {0.30f, 0.60f}, {0.225f, 0.485f}, {0.25f, 0.385f}};
  rex::ui::MenuCursorStyle style;
  style.normal = {
      Layer{shard, 0.02f, 0.13f, 0, 0, {255, 96, 10, 150}, {190, 16, 10, 150}},
      Layer{shard, 0.034f, 0, 0, 0, {255, 170, 60, 255}, {196, 44, 14, 255}},
      Layer{shard, 0, 0, 0, 0, {128, 126, 124, 255}, {42, 40, 42, 255}},
      Layer{bevel, 0, 0, 0, 0, {206, 202, 196, 255}, {92, 88, 88, 255}},
      Layer{crack, 0.006f, 0, 0, 0, {24, 18, 18, 255}, {24, 18, 18, 255}},
  };
  style.pressed = {
      Layer{shard, 0.02f, 0.20f, 0, 0, {255, 130, 20, 230}, {220, 30, 10, 230}},
      Layer{shard, 0.034f, 0, 0, 0, {255, 214, 120, 255}, {255, 90, 20, 255}},
      Layer{shard, 0, 0, 0, 0, {128, 126, 124, 255}, {42, 40, 42, 255}},
      Layer{bevel, 0, 0, 0, 0, {206, 202, 196, 255}, {92, 88, 88, 255}},
      Layer{crack, 0.016f, 0, 0, 0, {255, 190, 70, 255}, {255, 96, 20, 255}},
  };
  return style;
}

}  // namespace kc
