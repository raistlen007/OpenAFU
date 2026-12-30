// SPDX-License-Identifier: GPL-3.0-or-later
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "afu/away/pause_menu.h"
#include "afu/away/save_slots.h"
#include "afu/away/side_controls.h"

namespace fs = std::filesystem;
using namespace afu::away;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

static std::vector<std::uint8_t> bytes(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {(std::istreambuf_iterator<char>(in)), {}};
}

int main() {
  const fs::path dir = fs::temp_directory_path() /
      ("openafu-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!fs::create_directory(dir)) return 1;
  const std::vector<std::uint8_t> save{1, 2, 3, 4}, changed{1, 2, 4, 3};
  PauseMenu m;
  m.names[8] = "Original";
  const auto idx = pause_menu_index(m);
  CHECK(idx.size() == 279 && idx[248] == 'O');
  CHECK(slot_path(dir, 0).filename() == "savegame.0");
  CHECK(write_slot(dir, 0, save, idx, nullptr) == SaveResult::Failed);
  const auto path = slot_path(dir, 9);
  CHECK(path.filename() == "savegame.9");
  SaveExtras info{"Test \"name\"", 2, {4, 9, 5, 6, 7, 3, 8, 1}};
  CHECK(write_slot(dir, 9, save, idx, &info) == SaveResult::Saved);
  CHECK(bytes(path) == save && bytes(dir / "savegame.idx") == idx);
  auto restored = read_extras(path, save);
  CHECK(restored && restored->inventory == info.inventory && restored->person == 2);
  CHECK(!read_extras(path, changed));
  CHECK(restored && !restored->speech_x && !restored->choice_x);
  info.speech_x = -147;
  info.choice_x = 678;
  CHECK(write_slot(dir, 9, save, idx, &info) == SaveResult::Saved);
  restored = read_extras(path, save);
  CHECK(restored && restored->speech_x == -147 && restored->choice_x == 678);
  CHECK(bytes(path) == save && !read_extras(path, changed));
  CHECK(write_slot(dir, 9, {}, idx, nullptr) == SaveResult::Failed && bytes(path) == save);
  CHECK(write_slot(dir, 9, changed, idx, nullptr) == SaveResult::Saved);
  CHECK(bytes(path) == changed && !fs::exists(dir / "savegame.9.afu"));
  CHECK(write_slot(dir, 42, save, {}, &info) == SaveResult::Saved);
  CHECK(write_slot(dir, 10, save, {}, &info) == SaveResult::Saved);
  CHECK(bytes(dir / "openafu-10.sav") == save && bytes(dir / "savegame.idx") == idx);
  std::ofstream(dir / "openafu-010.sav") << "ignore";
  std::ofstream(dir / "openafu-42.sav.afu") << "damaged";
  CHECK(!read_extras(slot_path(dir, 42), save));
  auto slots = extra_slots(dir);
  CHECK(slots.size() == 2 && slots[0].number == 10 && slots[0].name == info.name &&
        slots[1].number == 42 && slots[1].name == "Save Game 42");
  auto order = info.inventory;
  sync_inventory(order, {9, 3, 8, 4, 6, 2, 11});
  CHECK((order == std::vector<std::int32_t>{4, 9, 6, 3, 8, 2, 11}));
  sync_inventory(order, {});
  CHECK(order.empty());

  // The last ultrawide slot remains reachable on a narrower display.
  order = {31, 41, 59};
  CHECK(!SideControls::move(order, 0, 2));
  CHECK(!SideControls::move(order, -1, 4));
  CHECK(SideControls::move(order, 0, 23));
  CHECK(order.size() == 24 && order[0] == -1 && order[1] == 41 && order[23] == 31);
  info.inventory = order;
  CHECK(write_slot(dir, 9, save, idx, &info) == SaveResult::Saved);
  restored = read_extras(path, save);
  CHECK(restored && restored->inventory == order && bytes(path) == save);
  SideControls sides;
  const auto side = afu::sprite::AwayView::Area::Side;
  sides.press_item(1, {side, 87, 90});
  sides.update_drag({side, 89, 91}, order, -1);
  CHECK(sides.dragging == -1);
  sides.update_drag({side, 87, 115}, order, -1);
  CHECK(sides.dragging == 41);
  sides.cancel();
  sides.press_item(1, {side, 87, 90});
  sides.update_drag({side, 87, 115}, order, 59);
  CHECK(sides.dragging == -1);  // already using another item on this one
  sides.cancel();
  sides.arrange(false, order);
  sides.scroll(20);
  CHECK(sides.top == 12 && sides.limit == 12);
  sides.arrange(true, order);
  CHECK(sides.top == 0 && sides.limit == 0);
  auto consumed = order;
  sync_inventory(consumed, {31, 41});
  CHECK(consumed.size() == 24 && consumed[2] == -1 && consumed[23] == 31);
  sync_inventory(order, {31, 59, 41, 26});
  CHECK(order[0] == 26 && order[23] == 31);
  CHECK(SideControls::move(order, 23, 3));
  CHECK((order == std::vector<std::int32_t>{26, 41, 59, 31}));
  order.assign(12, 3);
  sides.arrange(false, order);
  CHECK(sides.limit == 1);

  // Panels that hide themselves: out a moment after their last use, back in at once, each on its own.
  AutoHide hide;
  hide.step(300, false, false);
  CHECK(hide.slide(0, 96) == 0 && hide.slide(1, 96) == 0);
  hide.step(140, false, false);
  CHECK(hide.slide(0, 96) == 48);
  hide.step(500, false, false);
  CHECK(hide.gone(0) && hide.gone(1) && hide.slide(0, 96) == 96);
  hide.step(200, true, false);
  CHECK(hide.slide(0, 96) == 0 && hide.gone(1));
  hide.step(340, false, true);
  CHECK(hide.slide(0, 96) == 0 && hide.slide(1, 96) == 0);

  LoadedRoom room;
  pause_menu_press(m, room, 425, 264, 0);
  scroll_slots(m, 3);
  CHECK(m.first == 0 && m.names.size() == 9 && slot_number(m) == 1);
  extend_slots(m, slots);
  pause_menu_press(m, room, 425, 264, 0);
  CHECK(pause_menu_key(m, 13) == MenuAction::None);
  pause_menu_press(m, room, 200, 68, 0);
  scroll_slots(m, .5f);
  CHECK(m.first == 0);
  scroll_slots(m, .5f);
  CHECK(m.first == 1 && pause_menu_key(m, 13) == MenuAction::None);
  scroll_slots(m, 100);
  CHECK(m.first == 3);
  pause_menu_press(m, room, 200, 235, 0);
  CHECK(slot_number(m) == 11 && m.draft.empty());
  CHECK(pause_menu_key(m, 13) == MenuAction::Save && m.names.back() == "Save Game 11");
  CHECK(pause_menu_index(m) == idx);
  pause_menu_press(m, room, 205, 264, 0);
  scroll_slots(m, 100);
  CHECK(m.first == 2);  // no new slot on Load
  pause_menu_press(m, room, 200, 235, 0);
  scroll_slots(m, -100);
  CHECK(m.first == 2 && slot_number(m) == 42);
  CHECK(pause_menu_service(m, room, 100) == MenuAction::Load);
  fs::remove_all(dir);
  return failures ? 1 : 0;
}
