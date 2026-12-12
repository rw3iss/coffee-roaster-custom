// Coffee Roaster Custom firmware. Start here: app/App.h explains the tasks; firmware/README.md how to build and flash.
#include <Arduino.h>
#include "app/App.h"
#include "services/BleLink.h"
#include "services/SerialLink.h"
#include "ui/Ui.h"

namespace {
services::SerialLink usb;
services::BleLink ble;
}  // namespace

void setup() {
    App& app = App::instance();
    app.addLink(&usb);
    app.addLink(&ble);
    app.begin();
    ui::start();
}

void loop() {
    App::instance().loop();
    delay(5);
}
