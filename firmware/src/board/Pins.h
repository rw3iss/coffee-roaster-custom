// GPIO maps of the two controller boards (hardware/roaster-controller rev A and hardware/roaster-lite rev L3).
// Pick the board with the PlatformIO environment: -e rev-a or -e lite.
#pragma once
#include <cstdint>

namespace board {

constexpr int kNone = -1;

struct Pins {
    const char* name;
    // I2C: TCA9555 front panel, FT6336 touch, optional MCP9600 thermocouple
    int sda, scl, ioxInt, touchInt;
    // Display (SPI)
    int tftSck, tftMosi, tftMiso, tftCs, tftDc, tftRst, tftBl;
    // Thermocouples
    int tcSck, tcMiso, tcMosi;     // Rev A: bit-banged MAX31855 bus; LITE: the display SPI bus (ADS1118)
    int tcCs[3];                   // per channel: bean 1, bean 2, environment (kNone: not on this bus)
    // Outputs
    int heat1, heat2, master, drum, coolMotor, eject;
    int drumPwm, coolMotorPwm;     // optional 12 V DC motor channels (speed); the relay outputs still switch too
    int exhaustFan, coolFan, light, convectionFan, buzzer;
    bool buzzerActive;             // true: on/off buzzer; false: magnetic transducer driven with a tone
    int i2sBclk, i2sLrclk, i2sDout;  // I2S speaker amplifier (LITE L3), replaces the buzzer
    int watchdog;                  // TPS3823 WDI (Rev A, JP1 closed)
    int heaterCurrent;             // CT input (ADC)
    int encA, encB;                // knob 1 (HEAT) quadrature, direct GPIO
    int encSw;                     // knob 1 push, direct GPIO (LITE: IO0 = BOOT strap; kNone: on the TCA9555)
};

#if defined(ROASTER_BOARD_REV_A)
constexpr Pins kPins = {
    "rev-a",
    /*sda*/ 1, /*scl*/ 2, /*ioxInt*/ 47, /*touchInt*/ 8,
    /*tft*/ 12, 11, 13, 10, 9, 14, 21,
    /*tc bus*/ 39, 40, kNone, /*cs*/ {41, kNone, 42},
    /*heat1*/ 4, /*heat2*/ kNone, /*master*/ kNone, /*drum*/ 5, /*coolMotor*/ 6, /*eject*/ 7,
    /*drumPwm*/ kNone, /*coolMotorPwm*/ kNone,
    /*exhaust*/ 15, /*coolFan*/ 16, /*light*/ 17, /*convection*/ 48, /*buzzer*/ 45, /*buzzerActive*/ false,
    /*i2s*/ kNone, kNone, kNone,
    /*watchdog*/ 46, /*heaterCurrent*/ 3, /*enc*/ 18, 38, /*encSw*/ kNone,
};
#elif defined(ROASTER_BOARD_LITE)
constexpr Pins kPins = {
    "lite",
    /*sda*/ 1, /*scl*/ 2, /*ioxInt*/ 47, /*touchInt*/ 8,
    /*tft*/ 12, 11, 13, 10, 9, 14, 21,
    /*tc bus = display bus*/ 12, 13, 11, /*cs: one ADS1118 reads bean 1 + environment*/ {41, kNone, 41},
    /*heat1*/ 4, /*heat2*/ 39, /*master*/ 40, /*drum*/ 5, /*coolMotor*/ 6, /*eject*/ 7,
    /*drumPwm*/ 48, /*coolMotorPwm*/ 46,
    /*exhaust*/ 15, /*coolFan*/ 16, /*light*/ 17, /*convection*/ 42, /*buzzer*/ kNone, /*buzzerActive*/ false,
    /*i2s bclk, lrclk, dout*/ 44, 45, 43,
    /*watchdog*/ kNone, /*heaterCurrent*/ 3, /*enc*/ 18, 38, /*encSw*/ 0,
};
#elif !defined(ROASTER_NATIVE)
#error "Build with -e rev-a or -e lite (sets ROASTER_BOARD_REV_A / ROASTER_BOARD_LITE)"
#endif

// Front panel on the TCA9555 (I2C 0x20). A "line" is the expander pin: 0..7 = P00..P07, 8..15 = P10..P17.
// Inputs are active low (pull-ups on the board); LEDs sink to the line (line low = on); the AUX relay is active high.
namespace panel {
constexpr uint8_t kAddr = 0x20;
constexpr int kNoLine = -1;
constexpr int kKnobCount = 4;
constexpr int kEdgesPerDetent = 4;  // quadrature edges per click (EC11 / PEC11R: one full cycle per detent)
constexpr uint32_t kLongPressMs = 2000;

// Logical keys (the UI acts on these, whatever the panel). Knob1..Knob4 are the knob pushes.
enum Button : uint8_t { Start, Mark, Stop, Knob1, Knob2, Knob3, Knob4, Drum, Fan, Cool, Eject, ChaffTray, ButtonCount };
enum Led : uint8_t { LedStart, LedHeat, LedDrum, LedFan, LedCool, LedEject, LedAlarm, LedCount };

struct Knob {
    int8_t a, b;  // TCA lines; kNoLine: not on the expander (knob 1 uses Pins::encA / encB)
};

struct Layout {
    const char* name;
    uint16_t inputs;              // TCA lines configured as inputs (bit = line)
    int8_t button[ButtonCount];   // TCA line per Button
    int8_t led[LedCount];         // TCA line per Led
    Knob knob[kKnobCount];        // knob 1 HEAT, 2 AIR, 3 DRUM, 4 MORE
    int8_t aux;                   // spare relay output line
    int knobs;                    // knobs fitted
};

constexpr int8_t kNo = kNoLine;

#if defined(ROASTER_BOARD_REV_A)
// Rev A panel: six keys (START, HEAT = mark, DRUM, FAN, COOL, EJECT), one encoder, seven LEDs.
constexpr Layout kLayout = {
    "rev-a",
    /*inputs*/ 0x00FF,
    /*button: Start Mark Stop K1 K2 K3 K4 Drum Fan Cool Eject Chaff*/ {0, 1, kNo, 6, kNo, kNo, kNo, 2, 3, 4, 5, 7},
    /*led: Start Heat Drum Fan Cool Eject Alarm*/ {8, 9, 10, 11, 12, 13, 14},
    /*knobs*/ {{kNo, kNo}, {kNo, kNo}, {kNo, kNo}, {kNo, kNo}},
    /*aux*/ 15,
    /*knobs*/ 1,
};
#else
// Panel E2 on LITE rev L3 J16: PNL0..6 = P00..P06, PNL7..13 = P10..P16; P07 chaff switch (J17), P17 AUX relay.
// Knob 1 HEAT: IO18 / IO38 / IO0. Knob 2 AIR: PNL0/1/2. Knob 3 DRUM: PNL3/4/5. Knob 4 MORE: PNL6/7/8.
// START PNL9, MARK PNL10, STOP PNL11, LED HEAT PNL12, LED ALARM PNL13.
constexpr Layout kLayout = {
    "e2",
    /*inputs*/ 0x1FFF,
    /*button: Start Mark Stop K1 K2 K3 K4 Drum Fan Cool Eject Chaff*/ {10, 11, 12, kNo, 2, 5, 9, kNo, kNo, kNo, kNo, 7},
    /*led: Start Heat Drum Fan Cool Eject Alarm*/ {kNo, 13, kNo, kNo, kNo, kNo, 14},
    /*knobs*/ {{kNo, kNo}, {0, 1}, {3, 4}, {6, 8}},
    /*aux*/ 15,
    /*knobs*/ 4,
};
#endif
}  // namespace panel

}  // namespace board
