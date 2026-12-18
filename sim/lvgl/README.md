# PC simulator (the whole firmware on a virtual board)

The firmware itself, built for your PC: `firmware/src` (app, services, UI) and `firmware/lib/roaster_core`, all
unchanged, on a virtual LITE board. Its tasks (control at 10 Hz, UI, speaker) are threads, its flash is a folder,
its USB port is a pseudo-terminal, and a simulated roaster answers its outputs. It runs at full PC speed, x1 to
x20, so you can do a whole roast in a minute.

Two windows: the 480 x 320 screen (the mouse is the touch screen, the keyboard is the E2 front panel) and the
**plant window**: what the roaster really does (true bean and drum temperature, heater watts and amps, moisture,
first / second crack, cooling tray) and its controls (batch, room, mains voltage, probe and heater faults).

| Screen | Plant window |
|---|---|
| ![Roasting](screenshots/roast.png) | ![Plant](screenshots/plant.png) |

## Run

Install SDL2 once (Fedora `sudo dnf install SDL2-devel`, Debian / Ubuntu `sudo apt install libsdl2-dev`). Then:

```bash
cd sim/lvgl
pio run -t exec                         # build and run
.pio/build/sim/program --speed 5        # run again; options below
```

Linux only for now: the USB port uses a Linux pseudo-terminal and the WebSocket link uses POSIX sockets.

| Option | Does |
|---|---|
| `--zoom 1..4` | Screen window scale (default 2) |
| `--speed 1\|2\|5\|10\|20` | Time speed (default 1). **T** changes it, **Space** pauses |
| `--data DIR` | The board's flash (settings, profiles, roast logs, sound clips). Default `sim-data/` here |
| `--fresh` | A new, empty flash in `/tmp` (built-in profiles, default settings) |
| `--ws-port N` | WebSocket link for the web app (default 8765; 0 = off) |
| `--no-plant` | No plant window (**P** shows / hides it while running) |
| `--mute` | No sound |
| `--headless` | No windows, no sound (SDL offscreen), for scripts and screenshots |
| `--script "steps"` | Runs steps, below |

## Connect apps

| App | How |
|---|---|
| Web app (`apps/web`) | **PC simulator** button: `ws://127.0.0.1:8765` (SDK: `new WebSocketTransport()`) |
| Artisan | Device **TC4**, port `/tmp/roaster-sim-usb` (the pseudo-terminal the simulator prints at start) |
| A terminal | `picocom /tmp/roaster-sim-usb`, then type `{"id":1,"cmd":"status"}` |

The firmware's `reboot` command restarts the simulator with the same options (the data folder stays).

## Keys

| Control | Keys |
|---|---|
| HEAT knob | **Q** / **W** turn, **E** push |
| AIR knob | **A** / **S** turn, **D** push |
| DRUM knob | **Z** / **X** turn, **C** push |
| MORE knob | **Left** / **Right** or the mouse wheel turn, **Enter** push |
| START / MARK / STOP | **1** / **2** / **3** (hold **3** for 2 s = emergency stop) |
| Touch screen | the mouse |
| Time x1 / x2 / x5 / x10 / x20, pause | **T**, **Space** |
| Plant window | **P** |
| Load beans / empty the cooling tray | **B** (with **Auto charge** on, beans go in at Charge by themselves) |
| Bean 1 / bean 2 / environment probe open | **F5** / **F6** / **F7** |
| Cold room (8 C / 22 C) | **F8** |
| Heater stuck on (shorted SSR) / heater dead (open element) / noisy probes | **F9** / **F10** / **F11** |
| Screenshot (`screen-N.bmp`) | **F12** |
| Help in the terminal | **F1** |

The screen window's title shows the time speed, the two panel LEDs (HEAT, ALARM), the phase, the true bean and
drum temperatures and the backlight. Sounds play on the PC's speakers (tone patterns and uploaded WAV clips).

## The roaster model (`src/Plant.cpp`)

| Part | Model |
|---|---|
| Heater | 1300 W element (+800 W on HEAT2 when `heaterCount` is 2) through the master relay; power scales with mains voltage squared; the element has its own heat capacity (it glows on after the SSR opens) |
| Drum + air (ET) | 1.5 kJ/K; loses heat to the room through the body, the exhaust fan and the convection fan |
| Beans (BT) | Heat from the drum (more with the drum turning and the convection fan, scales with batch size); 11 % moisture boils off (drying stalls the RoR), a small exothermic push near first crack (~196 C), second crack ~224 C |
| Eject + cooling tray | The door empties the drum in about 4 s; the cooling fan and stirrer cool the tray |
| Probes | Bean probes sit in the bean pile and see some drum air (lag 4 s / 2.5 s, bean 2 reads +1 C), env probe lag 1.5 s; ADS1118 / MCP9600 resolution and noise; cold junction warms with the roaster |
| Current sensor | Element current (W / V) when **Settings > current sensor** is on |

Tuned so a 250 g batch at about 80 % heat reaches first crack 8 to 10 minutes after a 200 C charge, and an empty
drum preheats to 200 C in about 7 minutes. It is a model, not your roaster: use it to test the firmware's logic
and UI, then tune PID and profiles on the real machine.

## Scripts (screenshots, demos, checks)

`--script` takes space-separated steps; times are simulated seconds:

| Step | Does |
|---|---|
| `wait:S` | Wait S seconds |
| `press:KEY[:S]` | Press `start`, `mark`, `stop` or a knob push (`heat`, `air`, `drum`, `more`); held S seconds (default 0.15) |
| `turn:KNOB:N` | Turn `heat` / `air` / `drum` / `more` by N detents (`+3`, `-2`) |
| `click:X:Y` | Tap the screen at X, Y (pixels, 480 x 320) |
| `plantclick:X:Y` | Click the plant window at X, Y (pixels, 800 x 430), e.g. `plantclick:590:252` = Bean 1 probe open |
| `speed:N`, `pause`, `run` | Time speed, pause, run |
| `fault:NAME` | Toggle `bean1`, `bean2`, `env` (probe open), `stuck`, `dead`, `noisy` |
| `beans` | Same as **B** |
| `room:C`, `batch:G`, `mains:V` | Plant settings |
| `api:{...}` | Send one JSON request to the firmware's API; the reply prints as `[api] ...` (no spaces in the JSON) |
| `shot:FILE.bmp`, `plantshot:FILE.bmp` | Save the screen / the plant window (BMP) |
| `quit` | Exit |

Example: preheat, charge, 9 minutes of roast, then the stop dialog (about 1 minute of real time):

```bash
.pio/build/sim/program --headless --fresh --speed 20 --script \
  'press:start wait:480 press:start wait:540 speed:1 shot:roast.bmp plantshot:plant.bmp press:stop wait:0.5 shot:stop.bmp quit'
```

## How it is built

| File | Role |
|---|---|
| `src/fw_*.cpp` | Include the firmware's sources unchanged: `main.cpp` (setup / loop), `app/App.cpp`, `services/Api`, `SerialLink`, `Storage`, `board/Speaker`, `ui/Ui`, `MainScreen`, `Menu`, `Widgets` |
| `shim/` | Headers found before the ESP32 ones: `Arduino.h` (time, `Serial`, `ESP`), `freertos/*` (`sim_rtos.h`), `LittleFS.h`, `ESP_I2S.h`, `esp_task_wdt.h`, `lv_conf.h` (the firmware's + SDL) |
| `src/SimRtos.cpp` | Simulated time (x1..x20, pause); tasks = threads; mutexes, queues, delays. The UI task's frame delay is real time, so the windows stay live while paused |
| `src/SimFs.cpp`, `SimSerial.cpp`, `SimAudio.cpp` | Flash = a folder; USB = a pseudo-terminal; I2S = SDL2 audio |
| `src/VirtualBoard.cpp` | `board::Board` (the firmware's `Board.h`): sensors from the plant, outputs to it, panel from the keyboard |
| `src/Plant.cpp` | The roaster model above |
| `src/Display.cpp` | `ui::beginDisplay`: SDL windows, mouse, keys, window title |
| `src/PlantWindow.cpp` | The plant window (a second LVGL display) |
| `src/WsLink.cpp` | WebSocket link (one more `services::Link`, sim only) |
| `src/Script.cpp`, `Keys.cpp`, `main.cpp` | Scripts and screenshots, the keyboard panel, options and start-up |
| `src/Watchdog.cpp` | If the UI thread stops for 3 s, prints every thread's backtrace (needs `gdb`). A failed LVGL assert prints its file and line and stops |

Not simulated: the drivers below `Board` (`board/Board.cpp`, `Drivers.cpp`: SPI, I2C, GPIO timing),
`ui/Display.cpp` (LovyanGFX), Bluetooth, ESP32 speed and memory. Wokwi (`../wokwi`) covers the drivers;
the real board covers the rest. When the firmware adds a new ESP32 / Arduino call, add it to `shim/`.

## Screens

| | |
|---|---|
| ![Idle](screenshots/idle.png) | ![Stop confirm](screenshots/stop-confirm.png) |
| ![Stopped](screenshots/stopped.png) | ![Menu](screenshots/menu.png) |
