# Roaster protocol (v1)

One protocol for every connection to the roaster: USB, Bluetooth LE (and Wi-Fi later). The firmware
(`firmware/src/services/Api.cpp`, `firmware/lib/roaster_core/src/roaster/Json.cpp`) and the TypeScript SDK
(`sdk/ts`) implement it. Change both, and this file, together.

## Transports

| Transport | Details |
|---|---|
| USB | The board's USB-C port (native USB CDC). Any baud rate. One JSON object per line (`\n`). Lines that do not start with `{` are Artisan TC4 commands (below) or log text: apps ignore them. |
| Bluetooth LE | Service `6e2d0001-5c1a-4c8e-9a39-7f3b1e5a0c11`. Write requests to RX `6e2d0002-…`, receive on TX `6e2d0003-…` (notify). Same JSON lines; a message can span several notifications and ends with `\n`. Device name = `settings.deviceName` (default "Roaster"). |

## Messages

Request (app → roaster):

```json
{"id": 7, "cmd": "profile.get", "profileId": "medium"}
```

Response (one per request, same `id`):

```json
{"id": 7, "ok": true, "data": { ... }}
{"id": 7, "ok": false, "error": "no such profile"}
```

Event (roaster → app, no `id`):

```json
{"event": "status", "data": { ... }}
```

## Commands

### Roast control

All return `{"ok": true}` or an error that says why the command does not fit now (for example `"preheat first"`).

| `cmd` | Arguments | Does |
|---|---|---|
| `preheat` | | Start: drum, exhaust fan and heater to the profile's charge temperature. |
| `charge` | | The beans are in: the roast clock starts and the temperature curve runs. |
| `drop` | | Eject door open, then cooling. |
| `cool` | | Skip to cooling. |
| `stop` | | Everything off. |
| `reset` | | Clear a fault (only when its cause is gone). |
| `mark` | `event`: `dry_end`, `first_crack`, `first_crack_end`, `second_crack` | Mark a roast event. |
| `adjust` | `value`: C (relative) | Shift the setpoint curve during preheat / roast (-40..40 in total). |
| `silence` | | Stop the alarm beeps. |
| `manual` | `value`: `true` / `false` | Enter / leave manual mode. |
| `heat`, `fan`, `cool_fan`, `drum`, `cool_motor`, `convection` | `value`: 0..100 (%) | Manual mode outputs. `true` = 100. |
| `eject` | `value`: `true` / `false` | Manual mode. |
| `light` | `value`: 0..100, or -1 = automatic | Window light, any phase. |
| `aux` | `value`: `true` / `false` | Spare mains output (relay 4), any phase. |

### Device

| `cmd` | Arguments | `data` |
|---|---|---|
| `hello` | | `device`, `firmware`, `protocol`, `board` (`rev-a` / `lite`), `name`, `caps` (below), `storageUsed`, `storageTotal` |
| `status` | | The status object (below) |
| `subscribe` | `interval`: ms (default 500, min 100, 0 = stop) | Then `status` events at that rate on this connection |
| `reboot` | | Only when idle, done or faulted |

`caps`: `probes` [bean 1, bean 2, environment] fitted, `heat2`, `master`, `drumSpeed`, `coolMotorSpeed`
(false: the output is a relay, any value > 0 = on), `convection`, `panel`, `touch`, `watchdog`, `speaker` (I2S speaker instead of a buzzer).

### Profiles, settings, logs

| `cmd` | Arguments | `data` |
|---|---|---|
| `profile.list` | | `{"profiles": [{"id", "name"}], "active": "<id>"}` |
| `profile.get` | `profileId` (none: the active one) | A profile |
| `profile.put` | `profile` | Saves (adds or replaces by `id`). Refused with the reason when invalid |
| `profile.delete` | `profileId` | Not the active one |
| `profile.select` | `profileId` | Makes it active (not during a roast) |
| `settings.get` | | Settings |
| `settings.put` | `settings` (any subset) | Validated, saved |
| `log.current` | | The roast in progress / just finished |
| `log.list` | | `{"logs": ["00001", ...]}` (oldest first, the newest 50 are kept) |
| `log.get` | `name` | A saved roast log |

## Status

```json
{
  "phase": "roasting",          // idle preheat ready roasting dropping cooling done manual fault
  "fault": "over_temp_bt",      // only in phase "fault"
  "profile": "medium",
  "bt": 187.3, "et": 231.0,     // missing = no reading. BT per beanProbes / beanMode (Settings)
  "probes": [187.1, 187.5, 231.0], // per channel (offsets added): bean 1, bean 2, environment; null = no reading
  "bean1": 187.1, "bean2": 187.5, "env": 231.0, // the same by name; missing = no reading (bean2: also when beanProbes is 1)
  "beanProbes": 2, "beanMode": "average",       // copies of the settings, so a display knows what BT is
  "ror": 9.4,                   // BT C/min (30 s fit)
  "sp": 189.0, "spOffset": 2,   // setpoint on the control probe, user shift
  "amps": 11.2,                 // heater current (with a CT)
  "roastSec": 412.5, "phaseSec": 412.5,
  "out": {"heat": 62.0, "heat1": true, "heat2": false, "master": true, "drum": 100, "fan": 35,
          "convection": 0, "coolMotor": 0, "coolFan": 0, "eject": false, "light": 100, "aux": false, "buzzer": false},
  "marks": {"charge": 0, "dry_end": 245.0},
  "alarm": true,                // beeping for the user (drop time, fault)
  "beanSplit": true,            // two bean probes disagree
  "notice": "Drop temperature reached: press Drop"
}
```

Faults: `sensor_bt`, `sensor_et`, `over_temp_bt`, `over_temp_et`, `heater_stuck_on`, `heater_no_current`,
`heater_no_effect`, `watchdog`.

## Profile

Schema: [`schema/profile.schema.json`](schema/profile.schema.json). Temperatures in C, times in s since charge,
curves are `[[t, value], ...]` in time order (straight lines between points, flat outside them).

```json
{
  "id": "medium", "name": "Medium (City+)", "notes": "",
  "controlProbe": "bt",
  "preheat": {"temp": 190, "probe": "bt", "holdSec": 30, "maxSec": 1200, "fan": 15, "drum": 100},
  "temp": [[0, 190], [60, 150], [240, 165], [420, 185], [600, 205], [720, 216]],
  "fan": [[0, 20], [300, 30], [540, 45], [720, 60]],
  "drum": [], "convection": [],
  "drop": {"temp": 218, "maxSec": 780, "auto": false, "ejectSec": 10},
  "cool": {"seconds": 240, "untilTemp": 0, "fan": 100, "motor": 100}
}
```

## Settings

`deviceName`, `fahrenheit` (display only), `pid` {`kp`, `ki`, `kd`}, `heatWindowSec`, `heaterCount` (1 / 2),
`beanProbes` (1 / 2), `beanMode` (below), `beanMismatch`, `maxHeatPct`, `maxBt`, `maxEt`, `currentSensor`, `ctAmpsPerVolt`,
`heaterMinAmps`, `heaterOffMaxAmps`, `noEffectSec`, `noEffectRise`, `noEffectBelow`, `offset` [bean 1, bean 2, env].
Meanings and limits: `firmware/lib/roaster_core/src/roaster/Settings.h`.

`beanMode`: how BT comes from the bean probes. Default `"average"`. Only used when `beanProbes` is 2; with one
bean probe, BT = bean 1.

| `beanMode` | Both read | Only bean 1 reads | Only bean 2 reads | Neither |
|---|---|---|---|---|
| `"average"` | (bean 1 + bean 2) / 2 | bean 1 + notice | bean 2 + notice | fault `sensor_bt` |
| `"bean1"` | bean 1 | bean 1 + notice | bean 2 + notice | fault `sensor_bt` |
| `"bean2"` | bean 2 | bean 1 + notice | bean 2 + notice | fault `sensor_bt` |

`beanSplit` is set in every mode when both read and differ by more than `beanMismatch`.

## Roast log

```json
{"profile": "medium", "profileName": "Medium (City+)", "chargeAt": 612, "marks": {"charge": 0, "first_crack": 540},
 "columns": "t,bt,et,sp,heat,fan,b1,b2", "samples": [[0, 24.5, 26.0, 190.0, 100, 15, 24.4, 24.6], ...]}
```

`t` = s since the log started (preheat); roast time = `t - chargeAt`. One sample per second. `b1` / `b2` = bean
probe 1 / 2 (C, offsets added); 0 = no reading or not fitted (as for `bt` / `et`). Logs from older firmware have
only the first six columns: read `columns`.

## Artisan (TC4) over USB

Set Artisan's device to **TC4** on the board's serial port. `READ` returns `ambient,ET,BT,heat%,fan%`. `OT1;n`
(heater %) and `IO3;n` (fan %) work in manual mode. `CHAN`, `UNITS`, `FILT` are accepted.
