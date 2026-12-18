# @roaster/sdk

TypeScript SDK for the roaster firmware (`../../protocol/PROTOCOL.md`). Used by `apps/web`; usable from any app.

```ts
import { RoasterClient, WebSerialTransport, setpointAt } from '@roaster/sdk';

const roaster = new RoasterClient(new WebSerialTransport());   // or WebBluetoothTransport, SimTransport
await roaster.open();                                          // hello + status every 500 ms
roaster.onStatus((s) => console.log(s.phase, s.bt, s.sp));
await roaster.control({ cmd: 'preheat' });
const profile = await roaster.getProfile();
setpointAt(profile, 300);                                      // the same math as the firmware
```

| Module | What |
|---|---|
| `types.ts` | Status, Profile, Settings, Hello, RoastLog, commands |
| `profile.ts` | `curveAt`, `setpointAt`, `fanAt`, `validateProfile` (same rules as the board), formatting |
| `client.ts` | `RoasterClient`: requests with replies, status events, helpers (`resume`, `estop`, `listSounds`, `uploadSound`, `deleteSound`, `testSound`) |
| `settings.ts` | `validateSettings` (same rules as the board), defaults, `mergeSettings`, `normalizeSettings` (older firmware), `tileValue` |
| `sound.ts` | `encodeWav` (16-bit PCM mono), `checkWav` (the board's upload check), base64 |
| `transports/` | `WebSerialTransport` (USB), `WebBluetoothTransport`, `WebSocketTransport` (the firmware in the PC simulator, `ws://127.0.0.1:8765`), `SimTransport` (demo roaster in the browser), `Transport` interface for native shells |

Two bean probes: `Status.bean1` / `bean2` / `env` give each reading, `Settings.beanMode` (`'average' | 'bean1' |
'bean2'`) picks what `bt` is, and `RoastLog` rows have `b1` / `b2` as columns 7 and 8 (see `columns`). The
simulator has two bean probes (slightly different) and honors `beanMode`; set `sim.beanOk = [false, true]` to
demo a lost probe.

Stop / resume / e-stop: `stop` during a roast pauses it (phase `stopped`); `estop()` turns every output off; `resume()`
works within `settings.resumeLimitSec` (`Status.canResume`, `resumeLeftSec`). Sounds: `uploadSound(event, wav)`
sends a 16-bit mono WAV in 2 KB `sound.put` chunks. The simulator supports all of it (`sim.clips`, `sim.played`).

Live overrides: during preheat / roast / stopped, `control({cmd: 'fan' | 'drum' | 'convection' | 'cool_fan' |
'cool_motor', value})` replaces the profile value until the next phase (`Status.overrides`). `setHeatMode(true)`
then `control({cmd: 'heat', value})` sets the heater by hand (`Status.heatManual`); `setHeatMode(false)` returns to
the PID without a jump. `followProfile()` drops all of them.

`npm test` (vitest) checks the profile math, the client against the simulator, the bean modes, stop / resume /
e-stop, live overrides, settings and sound upload.
