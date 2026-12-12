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
| `client.ts` | `RoasterClient`: requests with replies, status events, helpers |
| `transports/` | `WebSerialTransport` (USB), `WebBluetoothTransport`, `SimTransport` (demo roaster), `Transport` interface for native shells |

Two bean probes: `Status.bean1` / `bean2` / `env` give each reading, `Settings.beanMode` (`'average' | 'bean1' |
'bean2'`) picks what `bt` is, and `RoastLog` rows have `b1` / `b2` as columns 7 and 8 (see `columns`). The
simulator has two bean probes (slightly different) and honors `beanMode`; set `sim.beanOk = [false, true]` to
demo a lost probe.

`npm test` (vitest) checks the profile math, the client against the simulator and the bean modes.
