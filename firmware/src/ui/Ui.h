// The on-board screen (LVGL) and the front panel: the main screen (ui/MainScreen) with its four knob tiles, and the
// settings menu (ui/Menu). Runs in its own task; reads the roast through App (snapshots) and sends the same
// Commands the apps send.
#pragma once

namespace ui {

void start();  // creates the UI task (after App::begin)

}  // namespace ui
