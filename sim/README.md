# Simulators

Try the firmware before you order or build anything.

| Folder | What it runs | What it shows | Needs |
|---|---|---|---|
| [`lvgl/`](lvgl/README.md) | The firmware's UI code (`firmware/src/ui`) and roast logic (`firmware/lib/roaster_core`) on your PC | The 480 x 320 screen in a window; the keyboard is the E2 front panel; a simulated roaster heats up | PlatformIO, SDL2 |
| [`wokwi/`](wokwi/README.md) | The real ESP32-S3 firmware (`pio run -e wokwi`) on a simulated LITE board | The 480 x 320 screen (custom ST7796S chip), outputs as LEDs, panel knobs / keys, thermocouple sliders, USB serial (the JSON protocol) | Wokwi for VS Code or `wokwi-cli` (free Wokwi account) |

What each one does not cover:

- **lvgl**: no ESP32 (no tasks, drivers, flash, timing). The screen is exact; touch is the mouse.
- **wokwi**: no touch (the display chip gets no mouse input), no Bluetooth, no I2S speaker. Runs at about 20 %
  of real time, because the simulated ESP32 draws every frame.
- Neither checks the analog circuits (power, MOSFET gates, the amplifier). For that, use KiCad's ngspice on single
  blocks of the schematic.
