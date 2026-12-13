// The main screen (480 x 320): top bar, readouts + chart + phase strip (or the idle view), four tiles bound to the
// four knobs, and the overlays (stopped, confirmations, MORE chooser, actions, toast).
#pragma once
#include <lvgl.h>
#include "board/Board.h"

namespace ui::mainscreen {

void build(lv_obj_t* screen);
void update();        // labels and tiles from state()
void updateChart();   // chart, marks and phase strip (about once a second)
void tick();          // timeouts
void onPanel(const board::PanelInput& in);  // keys and knobs while the menu is closed
void closeOverlays();
void emergencyStop();  // STOP held 2 s (any screen)
void showToast(const char* text);

}  // namespace ui::mainscreen
