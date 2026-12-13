// The settings menu (Sound, Display, Roast, Profiles, Manual, About). Touch, or the MORE knob: turn = select,
// push = enter / toggle / edit, STOP = back.
#pragma once
#include <lvgl.h>
#include "board/Board.h"

namespace ui::menu {

enum Page : uint8_t { Root, Sound, Display, Roast, Profiles, Manual, About, PageCount };

void build(lv_obj_t* screen);
bool isOpen();
void open(Page p = Root);
void close();
void onPanel(const board::PanelInput& in);
void update();  // live values (Manual, About)
void tick();    // writes changed settings a moment after the last change
void reopenAfterRebuild();  // restores page + selection after a font change rebuilt the screen

}  // namespace ui::menu
