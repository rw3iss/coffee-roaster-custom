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
| `drop` | | Eject door open, then cooling. Also from `stopped` / `estop`. |
| `cool` | | Skip to cooling. |
| `stop` | | Roasting: pause (phase `stopped`, below). Stopped / e-stop / any other phase: everything off (`idle`). |
| `estop` | | Emergency stop, any phase but `fault`: every output off at once (phase `estop`), alarm. |
| `resume` | | `stopped` / `estop` back to `roasting` within `resumeLimitSec` of the stop (refused: `"resume window passed"`). |
| `reset` | | Clear a fault (only when its cause is gone). |
| `mark` | `event`: `dry_end`, `first_crack`, `first_crack_end`, `second_crack` | Mark a roast event. |
| `adjust` | `value`: C (relative) | Shift the setpoint curve during preheat / roast (-40..40 in total). |
| `silence` | | Stop the alarm beeps. |
| `manual` | `value`: `true` / `false` | Enter / leave manual mode. |
| `heat`, `fan`, `cool_fan`, `drum`, `cool_motor`, `convection` | `value`: 0..100 (%) | Manual mode outputs. `true` = 100. Also live during `preheat` / `ready` / `roasting` / `stopped` (below). |
| `heat_mode` | `value`: `true` / `false` | `preheat` / `ready` / `roasting`: heater by hand (`true`, then `heat`) or back to the PID (`false`, bumpless). |
| `follow` | | Drop every live override and manual heat: the profile drives again. |
| `eject` | `value`: `true` / `false` | Manual mode. |
| `light` | `value`: 0..100, or -1 = automatic | Window light, any phase. |
| `aux` | `value`: `true` / `false` | Spare mains output (relay 4), any phase. |

### Live overrides (outside manual mode)

During `preheat`, `ready`, `roasting` and `stopped`, `fan`, `drum`, `convection`, `cool_fan` and `cool_motor`
replace the profile's value for that output (status `overrides`). `heat` needs `heat_mode` true first (status
`heatManual`); in `stopped` the heater stays off. Overrides and manual heat end on the next phase change
(`preheat` to `ready` keeps them) or with `follow`. `eject` stays manual-mode only. Safety still applies: with
the heater on, the drum runs at 60 % or more.

| Command | `preheat` / `ready` | `roasting` | `stopped` | other phases |
|---|---|---|---|---|
| `fan` `drum` `convection` `cool_fan` `cool_motor` | override | override | override | manual mode only |
| `heat` | after `heat_mode` true | after `heat_mode` true | refused | manual mode only |
| `heat_mode` | yes | yes | refused | refused |

### Device

| `cmd` | Arguments | `data` |
|---|---|---|
| `hello` | | `device`, `firmware`, `protocol`, `board` (`rev-a` / `lite`), `name`, `caps` (below), `storageUsed`, `storageTotal` |
| `status` | | The status object (below) |
| `subscribe` | `interval`: ms (default 500, min 100, 0 = stop) | Then `status` events at that rate on this connection |
| `reboot` | | Only when idle, done or faulted |

### Stop, resume, emergency stop

| From | `stop` | `estop` | `resume` | `drop` |
|---|---|---|---|---|
| `roasting` | `stopped` | `estop` (resumable) | refused | `dropping` |
| `stopped` | `idle` | `estop` (keeps the stop time) | `roasting` if allowed | `dropping` |
| `estop` | `idle` | no change | `roasting` if it stopped a roast and allowed | `dropping` |
| other (not `fault`) | `idle` | `estop` (not resumable) | refused | as before |

- `stopped`: heater and supply relay off, the drum keeps its speed, the exhaust fan follows the profile, eject
  closed. The roast clock (`roastSec`) and the log keep running. Marks are allowed.
- `estop`: heater, supply relay, drum, every fan, stirrer, light and aux off; eject closed. Alarm until `silence`.
- `resume` is allowed when `resumeLimitSec` is 0 (no limit) or the stop was at most `resumeLimitSec` ago. The roast
  time, profile and marks continue; the PID restarts from the present reading (no integral jump).
- A second press to confirm a stop is the app's / screen's job, not the roaster's.
- `preheat` from `estop` works when there is nothing to resume.

### Sounds

| `cmd` | Arguments | `data` |
|---|---|---|
| `sound.list` | | `[{"event": "dropReady", "bytes": 32044}, ...]`: uploaded clips |
| `sound.put` | `event`, `offset`, `data` (base64, at most 2048 bytes decoded), `final` | `{"received": n}`. Chunked upload: `offset` 0 starts a new clip; each chunk starts where the last ended. `final`: header check, then it replaces the old clip |
| `sound.delete` | `event` | Removes the clip (the event plays a tone again) |
| `sound.test` | `event` | Plays it now (refused without a speaker) |

Events: `preheatDone`, `dropReady`, `roastEnd`, `alert1`, `alert2`, `alert3`, `stopped`, `resumed`, `estop`,
`fault`, `beep`. Clips: `/sounds/<event>.wav` on the board; WAV, PCM 16-bit mono, 8000..22050 Hz, at most 256 KB
(the apps convert any audio file to 16 kHz mono). With `sound.voice` on and a clip present the speaker plays it,
else a tone pattern. Boards with a buzzer instead of a speaker (`caps.speaker` false) beep as before.

When an event sounds (filtered by `settings.sound`):

| Event | When | Setting |
|---|---|---|
| `preheatDone` | preheat done or timed out | `preheatDone` |
| `dropReady` | drop temperature / time reached (auto drop or the drop alarm) | `dropReady` |
| `roastEnd` | cooling finished | `roastEnd` (or `coolDone`) |
| `alert1..3` | the alert's probe rises through its temperature while roasting; once per roast | `alerts[i].enabled` |
| `stopped`, `resumed` | `stop` during a roast, `resume` | `stopResume` |
| `estop`, `fault` | always, even with `enabled` false | |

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
  "phase": "roasting",          // idle preheat ready roasting dropping cooling done manual fault stopped estop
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
  "notice": "Drop temperature reached: press Drop",
  "canResume": false,           // resume possible now
  "stoppedSec": 12.0,           // stopped / estop only: s since the stop
  "resumeLeftSec": 108.0,       // stopped / estop only: -1 = no limit, 0 = cannot resume, else s left
  "heatManual": false,          // heat_mode true: heater % set by hand
  "overrides": ["fan", "drum"]  // live overrides: fan drum convection coolFan coolMotor (missing = none)
}
```

Faults: `sensor_bt`, `sensor_et`, `over_temp_bt`, `over_temp_et`, `heater_stuck_on`, `heater_no_current`,
`heater_no_effect`, `watchdog`.

## Profile

Schema: [`schema/profile.schema.json`](schema/profile.schema.json). Temperatures in C, times in s since charge,
curves are `[[t, value], ...]` in time order (straight lines between points, flat outside them).
`fcTemp`: expected first-crack bean temperature (C); the screen shows a first-crack countdown from it. 0 or absent = no estimate.

```json
{
  "id": "medium", "name": "Medium (City+)", "notes": "",
  "controlProbe": "bt",
  "fcTemp": 196,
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
`sound` {...}, `display` {...}, `resumeLimitSec` (below). Meanings and limits:
`firmware/lib/roaster_core/src/roaster/Settings.h`. `settings.put` takes any subset, also inside `sound` /
`display` (`alerts` by index). Keys a settings file does not have keep their defaults (files from older firmware
load).

`resumeLimitSec`: after `stop` / `estop`, how long `resume` stays possible. Default 120; 0 = no limit, else 60..300.

`sound`:

| Key | Default | Meaning |
|---|---|---|
| `enabled` | true | false: only faults and e-stop sound |
| `volume` | 70 | 0..100 |
| `voice` | true | play the uploaded clip for an event when there is one, else a tone |
| `preheatDone`, `dropReady`, `roastEnd`, `stopResume` | true | sound for these events |
| `coolDone` | false | also sounds `roastEnd` (kept separate for later) |
| `alerts` | 3 x off | `[{"enabled": false, "temp": 0, "probe": "bt"}, ...]`: temp C (0..300), probe `"bt"` / `"et"` |

`display` (the roaster's screen):

| Key | Default | Values |
|---|---|---|
| `heat`, `air`, `drum`, `conv` | `"percent"` | tile shows `"percent"` or `"value"` (heat: the setpoint; air / drum / conv: rpm = % x max rpm / 100) |
| `airMaxRpm`, `drumMaxRpm`, `convMaxRpm` | 0 | rpm at 100 % (0..20000); 0 = unknown, value tiles show "--" |
| `refreshMs` | 250 | 100, 250, 500, 1000: screen refresh |
| `fontScale` | 1 | 0 small, 1 normal, 2 large |
| `brightness` | 100 | 10..100 % backlight |
| `chartMinutes` | 15 | 10, 15, 20 |
| `dimAfterMin` | 0 | 0 = never, else dim to 20 % after N idle minutes (0..120; not while roasting) |
| `tempDecimals` | 1 | 0 or 1 |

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
 "events": [[1100, "stop"], [1145, "resume"]],
 "columns": "t,bt,et,sp,heat,fan,b1,b2", "samples": [[0, 24.5, 26.0, 190.0, 100, 15, 24.4, 24.6], ...]}
```

`t` = s since the log started (preheat); roast time = `t - chargeAt`. One sample per second. `b1` / `b2` = bean
probe 1 / 2 (C, offsets added); `events`: `[t, "stop" | "estop" | "resume"]`, `t` on the same clock as the samples
(missing in older logs); 0 = no reading or not fitted (as for `bt` / `et`). Logs from older firmware have
only the first six columns: read `columns`.

## Artisan (TC4) over USB

Set Artisan's device to **TC4** on the board's serial port. `READ` returns `ambient,ET,BT,heat%,fan%`. `OT1;n`
(heater %) and `IO3;n` (fan %) work in manual mode. `CHAN`, `UNITS`, `FILT` are accepted.
