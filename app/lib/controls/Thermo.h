#pragma once

#include <max6675.h>

using namespace std;

class Thermo {
    public:
        Thermo(int8_t PIN_CLK, int8_t PIN_DT, int8_t PIN_SO);
        ~Thermo(){};

        float getTemp();

    private:
        int8_t pin_clk;
        int8_t pin_dt;
        int8_t pin_so;
        MAX6675 *thermo;
};

Thermo::Thermo(int8_t PIN_CLK, int8_t PIN_DT, int8_t PIN_SO) {
    pin_clk = PIN_CLK;
    pin_dt = PIN_DT;
    pin_so = PIN_SO;
    thermo = new MAX6675(pin_clk, pin_dt, pin_so);
    debug("Thermo initialized.");
};

float Thermo::getTemp() {
    return thermo->readFahrenheit();
};
