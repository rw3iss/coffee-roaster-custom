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

On LITE rev L3 with panel E2 the HEAT knob's push switch is on IO0 (the BOOT strap). **Holding the HEAT knob
down while the board powers up or resets puts it in download mode** (the screen stays dark). Release the knob
and press RESET. That is also a handy way to force download mode without opening the case.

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

## Simulators (no board needed)

| What | Where | Command |
|---|---|---|
| This firmware on your PC: a virtual LITE board, a simulated roaster, the screen, sound, USB (pseudo-terminal) and a WebSocket link | [`../sim/lvgl/`](../sim/lvgl/README.md) | `cd ../sim/lvgl && pio run -t exec` |
| The whole LITE board in Wokwi (display, thermocouple chips, panel expander, outputs as LEDs, USB serial) | [`../sim/wokwi/`](../sim/wokwi/README.md) | `pio run -e wokwi -t buildfs && pio run -e wokwi`, then start Wokwi |

The `wokwi` target is `lite` with `-DROASTER_WOKWI`: no Bluetooth or speaker (Wokwi has no BLE or I2S on the
S3). The display works through a custom ST7796S chip (no touch). The USB link counts as always connected there.
The PC simulator builds these sources with `-DROASTER_SIM` (no Bluetooth link); keep ESP32-only calls behind
`board/` and `ui/Display.cpp`, or add them to `sim/lvgl/shim/`.

## How it works

```
firmware/
  platformio.ini           build targets: lite, lite-8mb, rev-a, wokwi (simulator), native (tests)
  partitions_*.csv         flash layout: 2 app slots (for updates) + LittleFS for profiles / logs
  lib/roaster_core/        the roast logic, no hardware (also built by the tests)
    roaster/Controller     phases: idle > preheat > ready > roasting > dropping > cooling > done (+ manual, fault)
    roaster/Profile        profiles and their curves; Settings; Safety; PID; Json (the protocol shapes)
  src/
    main.cpp               creates the links and starts App + UI
    app/App                owns the board, the controller and storage; the control task (10 Hz)
    board/                 Pins.h (both GPIO maps + front-panel layouts), Board (sensors, outputs, panel
                           scan), Speaker (I2S clips + tones), Drivers (MAX31855, ADS1118, MCP9600, TCA9555,
                           FT6336)
    services/              Storage (LittleFS), Api (JSON commands), SerialLink (USB + Artisan), BleLink
    ui/                    Display (LovyanGFX + LVGL), Ui (task, panel input, backlight), MainScreen (roast /
                           idle screen, tiles, overlays), Menu (settings), Widgets (fonts, formatting),
                           Theme (colors), lv_conf.h
  test/test_core/          native tests
```

**Tasks.** The control task (core 1, every 100 ms) reads the probes, runs `Controller::tick`, drives the outputs
and feeds the watchdogs. The panel task (core 0) scans the keys and knobs: on the expander's INT (IO47) and every
5 ms. The UI task (core 0) runs LVGL, touch, acts on the keys and knobs, and drives the LEDs. The
Arduino `loop()` serves USB and Bluetooth and writes files. They share the roast only through `App`'s locked
methods: the screen, the panel, USB and Bluetooth all send the same `roaster::Command`s.

**Safety.** The heater only runs with the drum (in software, and the board has the same interlock in hardware).
A fault (probe lost, over-temperature, heater current with the heater off, no current with it on, no temperature
rise at full power) locks the heater off until the cause is gone and the user presses Reset. If the control task
stalls, the chip resets; every output has a pull-down, so all of them fall off. Rev A also toggles the TPS3823
watchdog (close JP1 once this firmware runs).

## Using it

### Main screen

```
 [ROASTING] Medium (City+)        DTR 18%  USB · BLE        07:42     <- tap: Start / Mark / Stop / E-STOP / Menu
 BEAN 196.4°   |  chart: bean, env, RoR, target curve ahead,        |
 B1 / B2       |  marks TP DE FC FCe SC, now line                    |
 ENV 231°      |-----------------------------------------------------|
 RoR 9.8       |  DRY 4:10 | MAILLARD 3:32 | DEV 1:05 13%            |
 TARGET 198° +1.6, FC ~0:40
 [ HEAT 62% ]   [ AIR 35% ]   [ DRUM 100% ]   [ CONV 40% ]          <- one tile per knob
```

- The four tiles show the four knobs. **Display > tile** settings pick percent or value per tile: heat value =
  the target temperature, air / drum / convection value = rpm (`percent x max rpm / 100`, "--" until you enter
  the max rpm). A tile is outlined while its knob turns.
- The phase strip shows drying (charge to dry end), Maillard (dry end to first crack) and development
  (first crack to now / drop, with its share of the roast). "FC ~m:ss" estimates first crack from the
  profile's `fcTemp` (expected first-crack temperature; built-in profiles: 196 °C; 0 = no estimate) at the
  present RoR; TP is found from the log.
- **Idle / done**: the tiles become soft keys: PROFILE (HEAT knob turn = next profile, push / tap = list),
  PREHEAT (push = start), MANUAL (push = manual control), MENU (push = settings).
- Tap the top bar for the keys on the screen (Start / Charge / Drop / Resume / Reset, Mark, Stop, E-STOP, Menu):
  Rev A has no STOP key.

### Front panel E2 (LITE rev L3)

| Control | Turn | Push |
|---|---|---|
| HEAT (knob 1) | auto: shift the target 1 °C per click; manual heat: heater % | preheat / roast: heat auto <-> manual (bumpless back to the PID); manual mode: leave it |
| AIR (knob 2) | exhaust fan % (or convection) | swap exhaust / convection |
| DRUM (knob 3) | drum % (or cooling stirrer) | swap drum / stirrer |
| MORE (knob 4) | opens the tile-4 chooser: convection, cooling fan, stirrer, light, eject, target offset | chooser open: adjust that item with the turn (push again or wait 6 s to leave); else: open the menu |
| START | Preheat > Charge > Drop; Stopped: Resume; E-STOP: Resume after a second press; Fault: Reset | |
| MARK | next mark: dry end, first crack, first crack end, second crack (TP is automatic) | |
| STOP | roasting: "Stop roast? Press STOP again" (3 s); stopped: "Turn everything off?"; alarm: silence first | hold 2 s anywhere: **E-STOP** |

AIR / DRUM / MORE turns during preheat, roast or stop are live overrides: the output leaves the profile (tile
says "manual") until the next phase, or **Menu > Manual control > Follow the profile again**. Knobs turned
quickly move 5 % per click. Any knob push silences a sounding alarm first. LEDs: HEAT = heater on,
ALARM = blinks on alarm, fault or e-stop. On the speaker, alarms (fault, e-stop, drop ready) repeat every 5 s until silenced or cleared; other events play once.

Rev A keeps its panel: START, HEAT (= mark), DRUM / FAN (manual mode), COOL, EJECT (= drop), one encoder
(the HEAT knob) with push, seven LEDs.

### Stop, resume, e-stop

| | Heater | Drum | Exhaust | Other outputs | Clock + log | Next |
|---|---|---|---|---|---|---|
| **Stop** (roasting, confirmed) | off | keeps its % | profile value | eject closed | keep running | START / Resume, Drop, or STOP again = everything off |
| **E-STOP** (STOP held 2 s, any phase but fault) | off | off | off | all off, eject closed | keep running | START twice = Resume, Drop, Stop |

Resume works within **Roast > Resume limit** (no limit, or 1 to 5 min; default 2 min) and only after charge; the
roast clock, profile and marks continue and the PID restarts from the present temperature. After the limit:
Drop or Off. The screen shows the time since the stop and the time left to resume.

### Settings menu

MORE push (or the MENU tile, or the top bar > Menu). Touch: tap a row; values have − / + buttons. MORE knob:
turn = select, push = enter / toggle / edit (turn changes the value, push or STOP ends the edit), STOP = back.
Changes are saved a moment after the last change.

| Page | Items |
|---|---|
| Sound | on / off, volume, voice clips, events (preheat done, drop ready, roast end, cooling done, stop / resume), 3 temperature alerts (on, temperature, bean / env probe), test |
| Display | tile modes (heat, air, drum, conv), max rpm (air, drum, conv), refresh (100 / 250 / 500 / 1000 ms), font size (small / normal / large), brightness, chart length (10 / 15 / 20 min), dim after (never, 1 to 30 min; idle / done only, to 20 %), decimals, °C / °F |
| Roast | resume limit, bean probes, BT from (bean mode), heaters |
| Profiles | pick the active profile (edit them in the app) |
| Manual control | manual mode, every output by hand (the heater still needs the drum; safety stays on) |
| About | board, panel, firmware, probes, connections, PID, limits, speaker, storage, last log |

### Sounds

Boards with a speaker (LITE L3) play the controller's sound events: preheat done, drop ready, roast end,
alerts 1 to 3, stopped, resumed, e-stop, fault, beep. Faults and e-stop always sound; the others follow the Sound
settings. Rev A and LITE L2 use their buzzer (beeps) instead.

For each event the speaker plays `/sounds/<event>.wav` from the flash when **Voice clips** is on and the file is
there, else a tone pattern. Event names: `preheatDone`, `dropReady`, `roastEnd`, `alert1`, `alert2`, `alert3`,
`stopped`, `resumed`, `estop`, `fault`, `beep`.

Clip format: WAV, 16-bit PCM, mono (stereo is mixed down), 8 to 22.05 kHz (up to 48 kHz plays, but uses more
flash), max 256 KB (about 6 s at 22.05 kHz). The speaker switches to the file's sample rate, so there is no
resampling. Make one with:

```bash
ffmpeg -i in.mp3 -ac 1 -ar 22050 -sample_fmt s16 -t 6 preheatDone.wav
```

Upload from the app (`sound.put`, chunked; `sound.list`, `sound.delete`, `sound.test`), or put the files in
`data/sounds/` and run `pio run -e lite -t uploadfs` (this replaces the whole file system, profiles included).

On a new board the firmware creates three profiles (light, medium, dark). Profiles and settings stay in the flash
across firmware updates.

### Artisan

Artisan can log (and in manual mode drive) the roast over USB: **Config → Device → TC4**, pick the board's serial
port. ET = environment probe, BT = bean probe.

## Customizing

| To change | Edit |
|---|---|
| A GPIO / your own wiring | `src/board/Pins.h` |
| Front-panel wiring (keys, knobs, LEDs on the TCA9555) | `panel::kLayout` in `src/board/Pins.h` |
| Knob clicks per step (encoders with half-cycle detents) | `panel::kEdgesPerDetent` in `src/board/Pins.h` |
| Tone patterns | `src/board/Speaker.cpp` |
| Touch taps land mirrored | `kTouchSwapXY` / `kTouchFlipX` / `kTouchFlipY` in `src/ui/Display.cpp` |
| Colors / look of the screen | `src/ui/Theme.h` (the web app uses the same palette); try it in `../sim/lvgl` first |
| PID gains, limits, CT, second heater, second bean probe | Settings, from the app (`settings.put`), stored on the board |
| Built-in profiles | `Profile::defaults()` / `builtins()` in `lib/roaster_core/src/roaster/Profile.cpp` |
| Roast behavior (phases, drop, cooling) | `lib/roaster_core/src/roaster/Controller.cpp`, then `pio test -e native` |
| A new command | `Command.h` + `Json.cpp` (`command()` table) + `Controller::handle`; then `../protocol/PROTOCOL.md` and `../sdk/ts/src/types.ts` |

**PID tuning.** Start with the defaults (kp 4, ki 0.05, kd 20). If the bean temperature overshoots the curve,
lower kp or ki; if it lags behind, raise kp. Watch the chart and the heater % in the app while you change them.

### Bean probes

With `beanProbes` 2, `beanMode` (menu Roast > **BT from**, or `settings.put`) picks what BT is. Both probes are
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
| Speaker (LITE L3) | MAX98357A I2S amplifier on the board; 8 Ω 3 W speaker on J22. Plays the sound events (clips or tones, see "Sounds"; `hello.caps.speaker`). Rev A and LITE L2 use their buzzer. |
| Convection fan | LITE L2: J19 (IO42). Rev A: PWM on the expansion header (IO48 = J7 pin 5) through a 12 V MOSFET module. Set the profile's `convection` curve. |
| Drum / cooling stirrer speed | The relay outputs switch the stock AC motors on / off. LITE L2 also has 12 V DC motor PWM channels: J20 drum (IO48), J21 stirrer (IO46). Fit DC gear motors there for real speed control (`hello.caps.drumSpeed` / `coolMotorSpeed` = true). The drum relay output still switches, so the heater interlock works. |

### Panel E2 wiring (LITE rev L3, J16 2x10)

All PNL lines have 10 kΩ pull-ups on the board. Keys and knob contacts switch to GND. LEDs: anode through a
resistor to +3V3, cathode to the PNL line (the TCA9555 pulls the line low = LED on).

| J16 pin | Net | Goes to | Panel |
|---|---|---|---|
| 1 | +3V3 | | LED anodes (via resistors) |
| 2, 20 | GND | | key / knob commons |
| 3 | ENC_A | IO18 | HEAT knob A |
| 4 | ENC_B | IO38 | HEAT knob B |
| 5 | ENC_SW | IO0 (BOOT) | HEAT knob push (see "If the upload does not start") |
| 6 | PNL0 | TCA P00 | AIR knob A |
| 7 | PNL1 | TCA P01 | AIR knob B |
| 8 | PNL2 | TCA P02 | AIR knob push |
| 9 | PNL3 | TCA P03 | DRUM knob A |
| 10 | PNL4 | TCA P04 | DRUM knob B |
| 11 | PNL5 | TCA P05 | DRUM knob push |
| 12 | PNL6 | TCA P06 | MORE knob A |
| 13 | PNL7 | TCA P10 | MORE knob B |
| 14 | PNL8 | TCA P11 | MORE knob push |
| 15 | PNL9 | TCA P12 | START key |
| 16 | PNL10 | TCA P13 | MARK key |
| 17 | PNL11 | TCA P14 | STOP key |
| 18 | PNL12 | TCA P15 (output) | HEAT LED (cathode) |
| 19 | PNL13 | TCA P16 (output) | ALARM LED (cathode) |

TCA P07 = chaff-tray switch (J17), P17 = AUX relay. The expander INT goes to IO47. A knob turning the wrong way:
swap its A and B wires (or the two lines in `panel::kLayout`).

## Updating

Flash a new build over USB as above. Profiles, settings and logs stay. To also wipe them:
`pio run -e lite -t erase` before the upload. (Over-the-air updates from the app: planned; the flash already has
the two app slots.)
