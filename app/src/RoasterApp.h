#pragma once

#include <Arduino.h>
#include <ArduinoSTL.h>
#include "IOConfig.h"
#include "Debug.h"
#include "AppState.h"
#include "Screen.h"
#include "OneButton.h"
#include "Button2.h"

/**
 * RoasterApp - Main Roaster Arduino application.
 */
class RoasterApp {
    public:
        RoasterApp(){};
        ~RoasterApp(){};

        virtual void setup();
        virtual void start();
        virtual void loop();

        void setupButtons();

    private:
        Screen *screen; // TFT screen interface
        AppState state;

        //OneButton motorBtn;
        Button2 motorBtn;
        static void motorBtnClicked();
};

void RoasterApp::setup() {
    debug("RoasterApp::setup()");

    state.motorOn = 0;
    state.motorSpeed = 0;

    state.heaterOn = 0;
    state.heaterTemp = 0;

    state.fanOn = 0;

    state.exitOpen = 0;

    state.coolingMotorOn = 0;
    state.coolingFanOn = 0;

    state.roastStarted = 0;
    state.roastSeconds = 0;
    state.roastStoppedAt = 0;

    screen = new Screen();
    screen->setup();

    setupButtons();
};

void RoasterApp::start() {
    debug("RoasterApp::start()");
    screen->write("Roaster App v1.0", 5, 5, 4);
};

void RoasterApp::loop() {
    //debug("RoasterApp::loop()");
    //motorBtn.tick();

    int heaterBtnVal = digitalRead(PIN_HEATER_BTN);
    if (heaterBtnVal == LOW) {
        debug("HEATER BTN PRESSED");
        screen->write("HEATER ON", 5, 50, 4);
        state.heaterOn = 1;
    } else {
        screen->write("HEATER OFF", 5, 50, 4);
        state.heaterOn = 0;
    }

    delay(100);
};

void RoasterApp::setupButtons() {
    motorBtn.begin(PIN_MOTOR_BTN);
    motorBtn.setClickHandler(motorBtnClicked);

    //motorBtn = OneButton(PIN_MOTOR_BTN, true, true); // pullup
    //motorBtn.attachClick(motorBtnClicked, this);
    pinMode(PIN_HEATER_BTN, INPUT_PULLUP);
    //pinMode(PIN_MOTOR_BTN, INPUT_PULLUP);
    pinMode(PIN_EXHAUST_BTN, INPUT_PULLUP);
    pinMode(PIN_EJECT_BTN, INPUT_PULLUP);
    pinMode(PIN_COOLING_BTN, INPUT_PULLUP);
};

void RoasterApp::motorBtnClicked() {
    debug("motor btn clicked");
    if (state.motorOn) {
        state.motorOn = false;
        screen->write("HEATER OFF", 5, 75, 4);
    } else {
        state.motorOn = true;
        screen->write("HEATER ON", 5, 75, 4);
    }
};

// void RoasterApp::motorBtnClicked(void *ptr) {
//     debug("motor btn clicked");
//     RoasterApp *appPtr = (RoasterApp *)ptr;
//     if (appPtr->state.motorOn) {
//         appPtr->state.motorOn = false;
//         appPtr->screen->write("HEATER OFF", 5, 75, 4);
//     } else {
//         appPtr->state.motorOn = true;
//         appPtr->screen->write("HEATER ON", 5, 75, 4);
//     }
// };
