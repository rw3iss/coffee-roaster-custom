# Roaster firmware (ESP32-S3)

Firmware for both controller boards in `../hardware`: **Rev A** (`roaster-controller`) and **LITE**
(`roaster-lite`). It runs the roast (profiles, PID heater control, safety), the touch screen and front panel,
and talks to the apps over USB and Bluetooth (`../protocol/PROTOCOL.md`).

## Quick start

1. Install PlatformIO Core (once):
   ```bash
   pipx install platformio        # or: uv tool install platformio  /  pip install --user platformio
   ```
   Or install the **PlatformIO IDE** extension in VS Code and open this `firmware/` folder.
2. Connect the board's **USB-C** port to your computer.
3. Build and flash for your board:
   ```bash
   cd firmware
   pio run -e lite -t upload      # LITE board (16 MB module; use -e lite-8mb for an N8R8)
   pio run -e rev-a -t upload     # Rev A board
   ```
4. Watch the log / talk to it:
   ```bash
   pio device monitor
   ```
   Type `{"id":1,"cmd":"hello"}` and press Enter: the board answers with its info.

The first build downloads the ESP32 toolchain and libraries (~1 GB, a few minutes). After that a build takes
about 20 s.

### If the upload does not start

The ESP32-S3 flashes over its own USB, so you normally need nothing else. If the port does not show up (for
example after a crash), put it in download mode: **hold BOOT, press RESET, release BOOT**, then upload again,
then press RESET.

- Linux: add yourself to the serial group once (`sudo usermod -aG dialout $USER` on Debian/Ubuntu,
  `uucp` on Arch/Fedora), then log out and in.
- The port is `/dev/ttyACM0` (Linux), `/dev/cu.usbmodem…` (macOS) or `COMx` (Windows). PlatformIO finds it;
  add `--upload-port <port>` if you have several boards.

## Tests (no board needed)

The roast logic (state machine, PID, safety, profiles, JSON, thermocouple math) is a plain C++ library and runs on
your PC:

```bash
pio test -e native
```

Run them after every change to `lib/roaster_core`.

## How it works

```
firmware/
  platformio.ini           build targets: lite, rev-a, native (tests)
  partitions_*.csv         flash layout: 2 app slots (for updates) + LittleFS for profiles / logs
  lib/roaster_core/        the roast logic, no hardware (also built by the tests)
    roaster/Controller     phases: idle > preheat > ready > roasting > dropping > cooling > done (+ manual, fault)
    roaster/Profile        profiles and their curves; Settings; Safety; PID; Json (the protocol shapes)
  src/
    main.cpp               creates the links and starts App + UI
    app/App                owns the board, the controller and storage; the control task (10 Hz)
    board/                 Pins.h (both GPIO maps), Board (sensors + outputs), Drivers (MAX31855, ADS1118,
                           MCP9600, TCA9555, FT6336)
    services/              Storage (LittleFS), Api (JSON commands), SerialLink (USB + Artisan), BleLink
    ui/                    Display (LovyanGFX + LVGL), Ui (screens), Theme (colors), lv_conf.h
  test/test_core/          native tests
```

**Tasks.** The control task (core 1, every 100 ms) reads the probes, runs `Controller::tick`, drives the outputs
and feeds the watchdogs. The UI task (core 0) runs LVGL, touch, the front panel buttons, LEDs and encoder. The
Arduino `loop()` serves USB and Bluetooth and writes files. They share the roast only through `App`'s locked
methods: the screen, the panel, USB and Bluetooth all send the same `roaster::Command`s.

**Safety.** The heater only runs with the drum (in software, and the board has the same interlock in hardware).
A fault (probe lost, over-temperature, heater current with the heater off, no current with it on, no temperature
rise at full power) locks the heater off until the cause is gone and the user presses Reset. If the control task
stalls, the chip resets; every output has a pull-down, so all of them fall off. Rev A also toggles the TPS3823
watchdog (close JP1 once this firmware runs).

## Using it

- **Roast tab**: phase, timer, bean / environment / target temperature, rate of rise, heater power, the chart
  (bean, environment and the profile's planned curve ahead; with two bean probes also bean 1 / bean 2 as
  readings and dim chart lines), the outputs, and the buttons: **Preheat → Charge →
  Drop**, **Mark** (dry end, first crack, …), **−/+** (shift the target), **Stop / Silence**.
- **Profiles tab**: pick the active profile and preview its curves. Edit profiles in the app (`../apps/web`).
- **Manual tab**: drive every output by hand (the heater still needs the drum, and the safety checks stay on).
- **Settings tab**: device info, probes, connections, °C / °F, **BT from** (bean mode, with two bean probes).
- **Front panel**: START = the main action (Preheat / Charge / Drop / Reset), HEAT = mark the next event while
  roasting, COOL = cool now, EJECT = drop, encoder = shift the target (manual: heater ±5 %), encoder push = silence.

On a new board the firmware creates three profiles (light, medium, dark). Profiles and settings stay in the flash
across firmware updates.

### Artisan

Artisan can log (and in manual mode drive) the roast over USB: **Config → Device → TC4**, pick the board's serial
port. ET = environment probe, BT = bean probe.

## Customizing

| To change | Edit |
|---|---|
| A GPIO / your own wiring | `src/board/Pins.h` |
| Touch taps land mirrored | `kTouchSwapXY` / `kTouchFlipX` / `kTouchFlipY` in `src/ui/Display.cpp` |
| Colors / look of the screen | `src/ui/Theme.h` (the web app uses the same palette) |
| PID gains, limits, CT, second heater, second bean probe | Settings, from the app (`settings.put`), stored on the board |
| Built-in profiles | `Profile::defaults()` / `builtins()` in `lib/roaster_core/src/roaster/Profile.cpp` |
| Roast behavior (phases, drop, cooling) | `lib/roaster_core/src/roaster/Controller.cpp`, then `pio test -e native` |
| A new command | `Command.h` + `Json.cpp` (`command()` table) + `Controller::handle`; then `../protocol/PROTOCOL.md` and `../sdk/ts/src/types.ts` |

**PID tuning.** Start with the defaults (kp 4, ki 0.05, kd 20). If the bean temperature overshoots the curve,
lower kp or ki; if it lags behind, raise kp. Watch the chart and the heater % in the app while you change them.

### Bean probes

With `beanProbes` 2, `beanMode` (Settings tab **BT from**, or `settings.put`) picks what BT is. Both probes are
always shown (status `bean1` / `bean2`, log columns `b1` / `b2`). With one bean probe, BT = bean 1.

| `beanMode` | Both read | One reads | Neither |
|---|---|---|---|
| `average` (default) | mean of both | that one + notice | fault `sensor_bt` |
| `bean1` | bean 1 | that one + notice | fault `sensor_bt` |
| `bean2` | bean 2 | that one + notice | fault `sensor_bt` |

`beanSplit` (status, bean line in red on the screen) when both read and differ by more than `beanMismatch`.

### Optional parts

| Part | Setting / wiring |
|---|---|
| Second bean probe | LITE L2: on the board (MCP9600 U6, probe on J18). Rev A: an MCP9600 board (I2C 0x60) on the Qwiic connector J6. It is found at start-up. Set `beanProbes` to 2 and pick `beanMode` (see "Bean probes"). |
| Heater current (CT) | Clip the SCT-013-020 on one heater wire, plug it in (Rev A J19, LITE J8), set `currentSensor` to true. |
| Second heater (LITE) | A second SSR on J11 pin 3, set `heaterCount` to 2. Heater 1 takes the first half of the demand, heater 2 the rest. |
| Speaker (LITE L3) | MAX98357A I2S amplifier on the board; 8 Ω 3 W speaker on J22. Plays the alarm and beep tone (`hello.caps.speaker`). Rev A and LITE L2 use their buzzer. |
| Convection fan | LITE L2: J19 (IO42). Rev A: PWM on the expansion header (IO48 = J7 pin 5) through a 12 V MOSFET module. Set the profile's `convection` curve. |
| Drum / cooling stirrer speed | The relay outputs switch the stock AC motors on / off. LITE L2 also has 12 V DC motor PWM channels: J20 drum (IO48), J21 stirrer (IO46). Fit DC gear motors there for real speed control (`hello.caps.drumSpeed` / `coolMotorSpeed` = true). The drum relay output still switches, so the heater interlock works. |

## Updating

Flash a new build over USB as above. Profiles, settings and logs stay. To also wipe them:
`pio run -e lite -t erase` before the upload. (Over-the-air updates from the app: planned; the flash already has
the two app slots.)
