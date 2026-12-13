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
    int encA, encB;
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
    /*watchdog*/ 46, /*heaterCurrent*/ 3, /*enc*/ 18, 38,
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
    /*watchdog*/ kNone, /*heaterCurrent*/ 3, /*enc*/ 18, 38,
};
#elif !defined(ROASTER_NATIVE)
#error "Build with -e rev-a or -e lite (sets ROASTER_BOARD_REV_A / ROASTER_BOARD_LITE)"
#endif

// TCA9555 front panel (I2C 0x20): port 0 inputs (active low), port 1 LED sinks (active low) + P17 spare relay.
namespace panel {
constexpr uint8_t kAddr = 0x20;
enum Button : uint8_t { Start, Heat, Drum, Fan, Cool, Eject, EncoderPush, ChaffTray, ButtonCount };
enum Led : uint8_t { LedStart, LedHeat, LedDrum, LedFan, LedCool, LedEject, LedAlarm, LedCount };
constexpr uint8_t kAuxBit = 7;  // P17
}  // namespace panel

}  // namespace board
