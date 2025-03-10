#include <Arduino.h>
#include <ArduinoSTL.h>
#include "AppState.h"
#include "Debug.h"
#include "IOConfig.h"
#include "OneButton.h"
//#include "SDCard.h"
#include "Screen.h"
#include "Thermo.h"

using namespace std;

Screen *screen;
//SDCard *sd;
AppState state;

OneButton motorBtn(PIN_MOTOR_BTN, true, true);
OneButton heaterBtn(PIN_HEATER_BTN, true, true);
OneButton exhaustBtn(PIN_EXHAUST_BTN, true, true);
OneButton ejectBtn(PIN_EJECT_BTN, true, true);
OneButton coolingBtn(PIN_COOLING_BTN, true, true);
OneButton programBtn(PIN_PROGRAM_BTN, true, true);
// OneButton tempBtn(PIN_TEMP_SW, true, true);
OneButton tempUpBtn(PIN_TEMP_UP_BTN, true, true);
OneButton tempDownBtn(PIN_TEMP_DOWN_BTN, true, true);

Thermo thermo(PIN_THERMO_SCK, PIN_THERMO_DT, PIN_THERMO_SO);

struct UI {
        int motorBtn = 50;
        int heaterBtn = 75;
        int exhaustBtn = 100;
        int ejectBtn = 150;
        int coolingBtn = 175;
        int targetTempDisplay = 220;
        int currentTempDisplay = 245;
        int programBtn = 285;
};

UI ui = {};
const int COL_WIDTH = 200;
const int UI_GUTTER = 5;

int targetTemp = 0;
string tempDir = "";

unsigned long startMillis;
unsigned long currentMillis;

unsigned long programStartMs = 0;
unsigned long programExitMs = 0;
unsigned long programDurationMs = 0;

int currentTemp_CLK;
int lastTemp_CLK;

void setup() {
    Serial.begin(9600);
    startMillis = millis();

    init_state();
    init_buttons();

    screen = new Screen();
    screen->setup();

    // sd = new SDCard(PIN_SD_CS);
    // sd->test();

    screen->write("Roaster", UI_GUTTER, UI_GUTTER, 4);
}

void init_state() {
    state.programOn = 0;

    state.motorOn = 0;
    state.motorSpeed = 0;

    state.heaterEnabled = 0;
    state.heaterOn = 0;
    state.targetTemp = 0;
    state.currentTemp = 0.0;

    state.exhaustOn = 0;
    state.ejectOn = 0;
    state.coolingOn = 0;

    state.roastStartedAt = 0;
    state.roastSeconds = 0;
    state.roastEjectedAt = 0;

    // lastTemp_CLK = digitalRead(PIN_TEMP_CLK);
}

void init_buttons() {
    motorBtn.attachClick(onMotorBtnClicked);
    heaterBtn.attachClick(onHeaterBtnClicked);
    tempUpBtn.attachClick(onTempUpBtnClicked);
    tempDownBtn.attachClick(onTempDownBtnClicked);
    exhaustBtn.attachClick(onExhaustBtnClicked);
    ejectBtn.attachClick(onEjectBtnClicked);
    coolingBtn.attachClick(onCoolingBtnClicked);
    programBtn.attachClick(onProgramBtnClicked);
    // tempUpBtn.attachDuringLongPress(onTempUpBtnClickedLong);
    // tempDownBtn.attachDuringLongPress(onTempDownBtnClickedLong);
    // tempUpBtn.setLongPressIntervalMs(300);
    // tempDownBtn.setLongPressIntervalMs(300);

    // 120v relay outputs
    pinMode(PIN_MOTOR, OUTPUT);
    pinMode(PIN_HEATER, OUTPUT);
    // pinMode(PIN_EXHAUST, OUTPUT);
    pinMode(PIN_EJECT, OUTPUT);
    pinMode(PIN_COOLING_MOTOR, OUTPUT);
    pinMode(PIN_COOLING_FAN, OUTPUT);

    // make sure all relays are off
    digitalWrite(PIN_MOTOR, RELAY_OFF);
    digitalWrite(PIN_HEATER, RELAY_OFF);
    digitalWrite(PIN_EJECT, RELAY_OFF);
    digitalWrite(PIN_COOLING_MOTOR, RELAY_OFF);
    // digitalWrite(PIN_EXHAUST, RELAY_OFF);
    analogWrite(PIN_COOLING_FAN, 0);

    // temp set encoder
    // tempBtn.attachClick(onTempBtnClicked);
    // pinMode(PIN_TEMP_DT, INPUT);
    // //digitalWrite(PIN_TEMP_DT, HIGH);
    // pinMode(PIN_TEMP_CLK, INPUT);
    // digitalWrite(PIN_TEMP_CLK, HIGH);
    // attachInterrupt(4, onTempChange, RISING);

    // init Button UI labels
    screen->write("MOTOR OFF   ", UI_GUTTER, ui.motorBtn, 4);
    screen->write("HEATER OFF  ", UI_GUTTER, ui.heaterBtn, 4);
    screen->write("EXHAUST OFF ", UI_GUTTER, ui.exhaustBtn, 4);
    screen->write("EJECT OFF   ", UI_GUTTER, ui.ejectBtn, 4);
    screen->write("COOLING OFF ", UI_GUTTER, ui.coolingBtn, 4);
}

void loop() {
    tickButtons();

    currentMillis = millis();

    if (currentMillis - startMillis >= TEMP_POLL_MS) {
        readTemp();

        // program was started and not ejected yet
        if (programStartMs != 0 && programExitMs == 0) {
            programDurationMs = currentMillis - programStartMs;
            updateProgramDisplay();
        }

        if (state.programOn) {
            balanceTemp();
            debug("program running");
            // debug(programDurationMs);
        }

        startMillis = currentMillis;
    }
}

void tickButtons() {
    motorBtn.tick();
    heaterBtn.tick();
    exhaustBtn.tick();
    ejectBtn.tick();
    coolingBtn.tick();
    // tempBtn.tick();
    tempUpBtn.tick();
    tempDownBtn.tick();
    programBtn.tick();

    // currentTemp_CLK = digitalRead(PIN_TEMP_CLK);

    // // If last and current state of CLK are different, then pulse occurred
    // // React to only 1 state change to avoid double count
    // debug(str(currentTemp_CLK));
    //  char t[5];
    //  sprintf(t, "currentTemp_CLK: %d", currentTemp_CLK);
    //  debug(t);

    // if (currentTemp_CLK != lastTemp_CLK ||) {
    //     if (digitalRead(PIN_TEMP_DT) != currentTemp_CLK) { // Means pin A Changed first - We're Rotating Clockwise
    //         targetTemp++;
    // 		tempDir ="CW";
    //     } else {// Otherwise B changed first and we're moving CCW
    // 		tempDir ="CCW";
    //         targetTemp--;
    //     }

    //     debug("Rotated: ");
    //     if (tempDir == "CW"){
    //         debug("clockwise");
    //     } else{
    //         debug("counterclockwise");
    //     }

    //     updateTempDisplay();
    //     // char t[20];
    //     // sprintf(t, "TARGET TEMP: %d", targetTemp);
    //     // debug(t);
    //     // screen->write(t, UI_GUTTER, ui.targetTempDisplay, 4);
    // }

    //  && currentTemp_CLK == 1) {
    // 	if (digitalRead(PIN_TEMP_DT) != currentTemp_CLK) {
    //         targetTemp++;
    // 		tempDir ="CW";
    // 	} else {
    //         targetTemp--;
    // 		tempDir ="CCW";
    // 	}

    //     char t[20];
    //     sprintf(t, "Temp: %d", targetTemp);
    // 	debug(t);
    //     screen->write(t, UI_GUTTER+200, ui.tempDisplay, 4);
    // }

    // Remember last CLK state
    // lastTemp_CLK = currentTemp_CLK;
}


// TEMP //////////////////////////////////////////////////

// reads temp value from analog potentiometer
void readTemp() {
    int targetTemp = analogRead(PIN_TEMP_POT);
    state.targetTemp = targetTemp / 2;
    state.currentTemp = thermo.getTemp();
    updateTempDisplay();
}

// if heater is enabled, try to set it to the target temp
void balanceTemp() {
    if (state.currentTemp < state.targetTemp) {
        turnOnHeater();
    } else {
        turnOffHeater();
    }
}

void updateTempDisplay() {
    char a[10], am[50], tm[50];
    sprintf(tm, "TARGET TEMP: %d", state.targetTemp);
    dtostrf(state.currentTemp, 5, 1, a);
    sprintf(am, "CURRENT: %s", a);
    // debug(tm);
    // debug(am);
    screen->write(tm, UI_GUTTER, ui.targetTempDisplay, 4);
    screen->write(am, UI_GUTTER, ui.currentTempDisplay, 4);
}

// PROGRAM //////////////////////////////////////////////////

void updateProgramDisplay() {
    char m[200];
    int programSecs = programDurationMs / 1000;
    int programMins = programSecs / 60;
    int remainSecs = programSecs - (programMins * 60);
    if (state.programOn) {
        sprintf(m, " [PROGRAM ON]   T: %dm% ds     ", programMins, remainSecs);
    } else {
        sprintf(m, " [PROGRAM OFF]  T: %dm %ds     ", programMins, remainSecs);
    }
    screen->write(m, UI_GUTTER, ui.programBtn, 4);
};

void onProgramBtnClicked() {
    debug("program btn clicked");
    if (state.programOn) {
        state.programOn = false;
    } else {
        state.programOn = true;
        if (programStartMs == 0) {
            programStartMs = millis();
        }
        balanceTemp();
    }
    updateProgramDisplay();
};

// MOTOR //////////////////////////////////////////////////

void onMotorBtnClicked() {
    debug("Motor btn clicked");
    //sd->test();

    if (state.motorOn) {
        turnOffMotor();
    } else {
        turnOnMotor();
    }
}

void turnOnMotor() {
    digitalWrite(PIN_MOTOR, RELAY_ON);
    state.motorOn = true;
    screen->write("MOTOR ON  ", UI_GUTTER, ui.motorBtn, 4);
}

void turnOffMotor() {
    digitalWrite(PIN_MOTOR, RELAY_OFF);
    state.motorOn = false;
    screen->write("MOTOR OFF ", UI_GUTTER, ui.motorBtn, 4);
}

// HEATER //////////////////////////////////////////////////

void onHeaterBtnClicked() {
    debug("Heater btn clicked");
    if (state.heaterOn) {
        turnOffHeater();
    } else {
        turnOnHeater();
    }
};

void turnOnHeater() {
    digitalWrite(PIN_HEATER, RELAY_ON);
    state.heaterOn = true;
    screen->write("HEATER ON  ", UI_GUTTER, ui.heaterBtn, 4);
};

void turnOffHeater() {
    digitalWrite(PIN_HEATER, RELAY_OFF);
    state.heaterOn = false;
    screen->write("HEATER OFF ", UI_GUTTER, ui.heaterBtn, 4);
};

// EJECT //////////////////////////////////////////////////

void onEjectBtnClicked() {
    debug("Eject btn clicked");
    if (state.ejectOn) {
        digitalWrite(PIN_EJECT, RELAY_OFF);
        state.ejectOn = false;
        screen->write("EJECT OFF ", UI_GUTTER, ui.ejectBtn, 4);
    } else {
        digitalWrite(PIN_EJECT, RELAY_ON);
        state.ejectOn = true;
        // disable running program
        state.programOn = false;
        turnOffHeater();
        turnOnCooling();
        programExitMs = millis();
        updateProgramDisplay();
        screen->write("EJECT ON  ", UI_GUTTER, ui.ejectBtn, 4);
    }
}

// COOLING //////////////////////////////////////////////////

void onCoolingBtnClicked() {
    debug("Cooling btn clicked");
    if (state.coolingOn) {
        turnOffCooling();
    } else {
        turnOnCooling();
    }
}

void turnOnCooling() {
    digitalWrite(PIN_COOLING_MOTOR, RELAY_ON);
    analogWrite(PIN_COOLING_FAN, 255);
    state.coolingOn = true;
    screen->write("COOLING ON  ", UI_GUTTER, ui.coolingBtn, 4);
}

void turnOffCooling() {
    digitalWrite(PIN_COOLING_MOTOR, RELAY_OFF);
    analogWrite(PIN_COOLING_FAN, 0);
    state.coolingOn = false;
    screen->write("COOLING OFF ", UI_GUTTER, ui.coolingBtn, 4);
}

// EXHAUST (not used atm) //////////////////////////////////////////////////

void onExhaustBtnClicked() {
    debug("Exhaust btn clicked");
    if (state.exhaustOn) {
        digitalWrite(PIN_EXHAUST, RELAY_OFF);
        state.exhaustOn = false;
        screen->write("EXHAUST OFF ", UI_GUTTER, ui.exhaustBtn, 4);
    } else {
        digitalWrite(PIN_EXHAUST, RELAY_ON);
        state.exhaustOn = true;
        screen->write("EXHAUST ON  ", UI_GUTTER, ui.exhaustBtn, 4);
    }
}

//
//
//
//
// NOT USED //////////////////////////////////////////////////

// for encoder
void onTempBtnClicked() {
    debug("Temp btn clicked");
    // if (state.heaterOn) {
    //     state.heaterOn = false;
    //     screen->write("HEATER OFF ", UI_GUTTER, ui.heaterBtn, 4);
    // } else {
    //     state.heaterOn = true;
    //     screen->write("HEATER ON  ", UI_GUTTER, ui.heaterBtn, 4);
    // }
}

void onTempUpBtnClicked() {
    debug("Temp up btn clicked");
    targetTemp++;
    debug(targetTemp);
    updateTempDisplay();
}

void onTempDownBtnClicked() {
    debug("Temp down btn clicked");
    targetTemp--;
    debug(targetTemp);
    updateTempDisplay();
}

void onTempUpBtnClickedLong() {
    debug("Temp up btn clicked LONG");
    targetTemp += 10;
    debug(targetTemp);
    updateTempDisplay();
}

void onTempDownBtnClickedLong() {
    debug("Temp down btn clicked LONG");
    targetTemp -= 10;
    debug(targetTemp);
    updateTempDisplay();
}
