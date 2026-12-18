// Coffee Roaster Custom firmware. Start here: app/App.h explains the tasks; firmware/README.md how to build and flash.
#include <Arduino.h>
#include "app/App.h"
#include "services/BleLink.h"
#include "services/SerialLink.h"
#include "ui/Ui.h"

namespace {
services::SerialLink usb;
#if !defined(ROASTER_WOKWI) && !defined(ROASTER_SIM)  // Wokwi and the PC simulator have no Bluetooth
services::BleLink ble;
#endif
}  // namespace

void setup() {
    App& app = App::instance();
    app.addLink(&usb);
#if !defined(ROASTER_WOKWI) && !defined(ROASTER_SIM)
    app.addLink(&ble);
#endif
    app.begin();
    if (app.board().caps().speaker) app.setSoundSink(&app.board().speaker());  // else: the buzzer (Outputs::buzzer)
    ui::start();
}

void loop() {
    App::instance().loop();
    delay(5);
}
