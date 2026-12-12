// The on-board screen (LVGL): Roast, Profiles, Manual and Settings tabs, plus the front-panel buttons and LEDs.
// Runs in its own task; reads the roast through App (snapshots) and sends the same Commands the apps send.
#pragma once

namespace ui {

void start();  // creates the UI task (after App::begin)

}  // namespace ui
