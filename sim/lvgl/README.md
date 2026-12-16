# LVGL screen simulator

The firmware's own screen code (`firmware/src/ui/*.cpp`, built unchanged) in an SDL2 window on your PC. The roast
logic is the real `firmware/lib/roaster_core`, driving a simple simulated roaster (the same heat model as the
native tests). Change the UI, rebuild, look: no board needed.

![Roasting](screenshots/roast.png)

## Run

Install SDL2 once (Fedora `sudo dnf install SDL2-devel`, Debian / Ubuntu `sudo apt install libsdl2-dev`,
macOS `brew install sdl2`). Then:

```bash
cd sim/lvgl
pio run -t exec                    # build and run
.pio/build/sim/program --zoom 3    # run again; options below
```

| Option | Does |
|---|---|
| `--zoom 1..4` | Window scale (default 2) |
| `--speed 1\|2\|5\|10\|20` | Roast time speed (default 1). Key **T** changes it while running |
| `--headless` | No window (SDL offscreen driver), for screenshots and checks |
| `--script "steps"` | Runs steps, below |

## Keys (front panel E2)

| Control | Keys |
|---|---|
| HEAT knob | **Q** / **W** turn, **E** push |
| AIR knob | **A** / **S** turn, **D** push |
| DRUM knob | **Z** / **X** turn, **C** push |
| MORE knob | **Left** / **Right** or the mouse wheel turn, **Enter** push |
| START / MARK / STOP | **1** / **2** / **3** (hold **3** for 2 s = emergency stop) |
| Touch screen | the mouse |
| Time speed x1 / x2 / x5 / x10 / x20 | **T** |
| Bean 1 / bean 2 / environment probe fault (toggle) | **F5** / **F6** / **F7** |
| Cold room (10 C / 24 C) | **F8** |
| Help in the terminal | **F1** |

The window title shows the time speed, the two panel LEDs (HEAT, ALARM), the phase, the model's BT / ET and the
backlight. Sound events print in the terminal (`[sound] preheatDone ...`). Settings you change in the menu are
saved to `sim-settings.json` in the folder you run from.

## Scripts (screenshots, demos, checks)

`--script` takes space-separated steps:

| Step | Does |
|---|---|
| `wait:S` | Wait S seconds (real time) |
| `press:KEY[:S]` | Press a key: `start`, `mark`, `stop`, `heat`, `air`, `drum`, `more` (knob pushes); held S seconds (default 0.15) |
| `turn:KNOB:N` | Turn `heat` / `air` / `drum` / `more` by N detents (`+3`, `-2`) |
| `click:X:Y` | Tap the screen at X, Y (pixels, 480 x 320) |
| `speed:N` | Time speed |
| `probe:bean1\|bean2\|env` | Toggle a probe fault |
| `shot:FILE.bmp` | Save the screen (480 x 320 BMP) |
| `quit` | Exit |

Example: a roast up to 9 minutes, then the stop dialog:

```bash
.pio/build/sim/program --headless --script \
  "press:start speed:20 wait:20 press:start wait:28 speed:1 shot:roast.bmp press:stop wait:0.5 shot:stop.bmp quit"
```

## How it is built

| File | Role |
|---|---|
| `src/fw_*.cpp` | Include `firmware/src/ui/Ui.cpp`, `MainScreen.cpp`, `Menu.cpp`, `Widgets.cpp` unchanged |
| `shim/` | Stand-ins found before the firmware headers: `Arduino.h` (millis, the UI task), `app/App.h` (same methods, no FreeRTOS), `board/Board.h` (LITE caps, keyboard panel), `lv_conf.h` (firmware config + SDL) |
| `src/App.cpp` | The real `roaster::Controller` + the heat model (`Plant`), stepped at 10 Hz of simulated time |
| `src/Storage.cpp` | Built-in profiles in memory, settings in `sim-settings.json` |
| `src/Display.cpp` | SDL window + mouse instead of the ST7796S + FT6336 |
| `src/main.cpp` | Keys, time speed, scripts, screenshots; runs the firmware's UI task loop on the main thread |

When the firmware's UI starts to use a new `App` or `Board` method, add it to the shim too.

## Screens

| | |
|---|---|
| ![Idle](screenshots/idle.png) | ![Stop confirm](screenshots/stop-confirm.png) |
| ![Stopped](screenshots/stopped.png) | ![Menu](screenshots/menu.png) |
