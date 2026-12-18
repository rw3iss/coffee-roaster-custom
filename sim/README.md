# Simulators

Try the firmware before you order or build anything.

| Folder | What it runs | What it shows | Needs |
|---|---|---|---|
| [`lvgl/`](lvgl/README.md) | The whole firmware (`firmware/src` + `firmware/lib/roaster_core`, unchanged) on a virtual LITE board on your PC, x1 to x20 | The 480 x 320 screen (mouse = touch, keyboard = E2 panel), a plant window (the roaster model, its faults), sound; USB port as a pseudo-terminal (Artisan), WebSocket for the web app | PlatformIO, SDL2, Linux |
| [`wokwi/`](wokwi/README.md) | The real ESP32-S3 firmware (`pio run -e wokwi`) on a simulated LITE board | The 480 x 320 screen (custom ST7796S chip), outputs as LEDs, panel knobs / keys, thermocouple sliders, USB serial (the JSON protocol) | Wokwi for VS Code or `wokwi-cli` (free Wokwi account) |

What each one does not cover:

- **lvgl**: no ESP32 drivers (`board/Board.cpp`, `Drivers.cpp`, LovyanGFX), no Bluetooth, no ESP32 speed or memory
  limits. The screen is exact; touch is the mouse; the roaster is a model.
- **wokwi**: no touch (the display chip gets no mouse input), no Bluetooth, no I2S speaker. Runs at about 20 %
  of real time, because the simulated ESP32 draws every frame.
- Neither checks the analog circuits (power, MOSFET gates, the amplifier). For that, use KiCad's ngspice on single
  blocks of the schematic.
