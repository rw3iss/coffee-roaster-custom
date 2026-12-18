# Wokwi board simulation (LITE rev L3 + panel E2)

The real ESP32-S3 firmware on a simulated LITE board in [Wokwi](https://wokwi.com). It checks the parts the
screen simulator (`../lvgl`) cannot: boot, the pin map, the ADS1118 / MCP9600 / TCA9555 drivers, the outputs,
the panel knobs and keys, and the USB serial protocol.

| Part (diagram id) | Simulates | Connected to |
|---|---|---|
| `esp` | ESP32-S3-DevKitC-1, 16 MB flash, 8 MB octal PSRAM, USB serial | |
| `roaster` (custom chip) | ADS1118 (bean 1 + env), MCP9600 at 0x60 (bean 2), and a heat model | SPI IO12 / IO11 / IO13, CS IO41; I2C IO1 / IO2; HEAT1 IO4, HEAT2 IO39, DRUM IO5, EJECT IO7 |
| `tca` (custom chip) | TCA9555 at 0x20, the front-panel expander | I2C IO1 / IO2, INT IO47 |
| `knobHeat` | HEAT knob | IO18 / IO38, push IO0 |
| `knobAir`, `knobDrum`, `knobMore` | AIR, DRUM, MORE knobs | TCA P00-P02, P03-P05, P06 / P10 / P11 |
| `btnStart`, `btnMark`, `btnStop` | START, MARK, STOP | TCA P12, P13, P14 |
| `ledPanelHeat`, `ledPanelAlarm` | Panel LEDs (sink) | TCA P15, P16 |
| `out*` LEDs | Board outputs: HEAT1, HEAT2, MASTER, DRUM, COOL, EJECT, EXHAUST, COOLFAN, LIGHT, CONV, DRUMPWM, STIR | IO4, 39, 40, 5, 6, 7, 15, 16, 17, 42, 48, 46 |

The `roaster` chip has sliders: **Beans** (move to 1 when you Charge, back to 0 after the roast), **Room
temperature**, **Probe fault** (1 bean 1, 2 env, 3 bean 2 open) and **Heat model speed**.

Not simulated: the display (no ST7796S in Wokwi; the firmware's `wokwi` build skips it, so the UI runs in
keys-only mode: START = preheat, STOP = stop / silence, hold STOP 2 s = e-stop), Bluetooth and the I2S speaker
(Wokwi has neither on the S3; the build skips them), the fan PWM's effect on the heat model. Wokwi's USB serial
reports no connected host, so the `wokwi` build always treats the USB link as connected. Use `../lvgl` for
the screen.

## Run in VS Code

1. Install the **Wokwi Simulator** extension and get a free license (F1 > "Wokwi: Request a New License").
2. Build: `cd firmware && pio run -e wokwi -t buildfs && pio run -e wokwi` (the first command once; it makes the
   file-system image that goes into `firmware.wokwi.bin`).
3. Open `sim/wokwi/diagram.json` and press F1 > "Wokwi: Start Simulator" (or open this folder as the workspace).
4. In the serial monitor, send JSON lines (`protocol/PROTOCOL.md`), for example `{"id":1,"cmd":"status"}`.

## Run from the terminal (CI)

```bash
# Token: https://wokwi.com/dashboard/ci  ->  export WOKWI_CLI_TOKEN=...
curl -L https://wokwi.com/ci/install.sh | sh     # or put the wokwi-cli binary from its GitHub releases on your PATH
cd firmware && pio run -e wokwi -t buildfs && pio run -e wokwi && cd ../sim/wokwi
wokwi-cli --scenario smoke-test.yaml --timeout 60000 .
```

`smoke-test.yaml` (passes, about 1 minute): boot, `hello` (board `lite`), status `idle`, START key -> `preheat` with HEAT1 on, STOP held
2.5 s -> `estop` with HEAT1 off.

## Custom chips

`chips/*.chip.c` are compiled to the `*.chip.wasm` files next to them (committed, so you do not need the
toolchain). After a change:

```bash
wokwi-cli chip compile chips/roaster.chip.c -o chips/roaster.chip.wasm
wokwi-cli chip compile chips/tca9555.chip.c -o chips/tca9555.chip.wasm
```

`chips/wokwi-api.h` is the chip API header (from `wokwi-cli`).
