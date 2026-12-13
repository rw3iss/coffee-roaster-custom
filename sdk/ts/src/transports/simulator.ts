// A pretend roaster in the browser: builds and demos the apps without hardware. It speaks the same protocol, with a
// simple heat model and a shortened state machine (the real logic is the firmware's; see firmware/test for its tests).
import { curveAt, drumAt, fanAt, preheatTemp, roastLength, setpointAt, validateProfile } from '../profile';
import { defaultDisplaySettings, defaultSoundSettings, mergeSettings, validateSettings } from '../settings';
import { CLIP_CHUNK_BYTES, CLIP_MAX_BYTES, checkWav, fromBase64 } from '../sound';
import type { LogRow, OverrideName, Phase, Profile, RoastLog, Settings, SettingsPatch, SoundEventName, Status } from '../types';
import { SOUND_EVENTS } from '../types';
import type { Transport } from './transport';

const BUILTIN: Profile[] = [
  {
    id: 'medium',
    name: 'Medium (City+)',
    notes: 'General purpose 12 minute roast.',
    preheat: { temp: 190, holdSec: 30, maxSec: 1200, fan: 15, drum: 100 },
    temp: [[0, 190], [60, 150], [240, 165], [420, 185], [600, 205], [720, 216]],
    fan: [[0, 20], [300, 30], [540, 45], [720, 60]],
    drop: { temp: 218, maxSec: 780, auto: false, ejectSec: 10 },
    cool: { seconds: 240, fan: 100, motor: 100 },
  },
  {
    id: 'light',
    name: 'Light (City)',
    preheat: { temp: 185 },
    temp: [[0, 185], [60, 148], [240, 162], [420, 182], [570, 200], [660, 208]],
    fan: [[0, 20], [300, 30], [540, 45], [720, 60]],
    drop: { temp: 210, maxSec: 690 },
  },
];

export class SimTransport implements Transport {
  readonly kind = 'sim';
  /** Seconds of simulated time per real second. */
  speed = 1;
  /** Bean probe 1 / 2 reading (false: a lost probe, to demo the fallback). */
  beanOk: [boolean, boolean] = [true, true];
  private lineCb: (l: string) => void = () => {};
  private closeCb: () => void = () => {};
  private timer?: ReturnType<typeof setInterval>;
  private statusEvery = 0;
  private lastStatus = 0;
  private profiles = new Map(BUILTIN.map((p) => [p.id, structuredClone(p)]));
  private active = 'medium';
  private settings: Settings = {
    deviceName: 'Simulator', fahrenheit: false, pid: { kp: 4, ki: 0.05, kd: 20 }, heatWindowSec: 2, heaterCount: 1,
    beanProbes: 2, beanMode: 'average', beanMismatch: 15, maxHeatPct: 100, maxBt: 240, maxEt: 280, currentSensor: true, ctAmpsPerVolt: 20,
    heaterMinAmps: 3, heaterOffMaxAmps: 1, noEffectSec: 90, noEffectRise: 3, noEffectBelow: 120, offset: [0, 0, 0],
    sound: defaultSoundSettings(), display: defaultDisplaySettings(), resumeLimitSec: 120,
  };
  /** Uploaded clips (event -> WAV bytes) and uploads in progress. */
  readonly clips = new Map<SoundEventName, Uint8Array>();
  private uploads = new Map<SoundEventName, Uint8Array>();
  /** Events played with sound.test (newest last). */
  readonly played: SoundEventName[] = [];
  private stopAt = 0;
  private resumable = false;
  private events: NonNullable<RoastLog['events']> = [];
  private s = { phase: 'idle' as Phase, bt: 24, et: 26, heat: 0, phaseSec: 0, roastSec: 0, charged: false, integral: 0, notice: '' };
  private manual = { heat: 0, fan: 0, drum: 0 };
  /** Live overrides outside manual mode; cleared when the phase changes (preheat -> ready keeps them). */
  private ov: Partial<Record<OverrideName, number>> = {};
  private ovPhase: Phase | '' = '';
  private heatManual = false;
  private heatManualPct = 0;
  private marks: Record<string, number> = {};
  private log: LogRow[] = [];
  private clock = 0;
  private beanFallback = false;
  private chargeAt = -1;

  async connect() {
    this.timer = setInterval(() => this.step(0.1 * this.speed), 100);
  }
  async disconnect() {
    clearInterval(this.timer);
    this.closeCb();
  }
  onLine(cb: (l: string) => void) {
    this.lineCb = cb;
  }
  onClose(cb: () => void) {
    this.closeCb = cb;
  }

  async send(line: string) {
    const req = JSON.parse(line) as { id?: number; cmd: string; [k: string]: unknown };
    const ok = (data?: unknown) => this.emit({ id: req.id, ok: true, ...(data === undefined ? {} : { data }) });
    const fail = (error: string) => this.emit({ id: req.id, ok: false, error });
    const p = this.profiles.get(this.active)!;
    const go = (phase: Phase, notice: string) => {
      this.s.phase = phase;
      this.s.phaseSec = 0;
      this.s.notice = notice;
      if (!['preheat', 'ready', 'roasting', 'manual'].includes(phase)) this.s.heat = 0;
    };
    const stopped = this.s.phase === 'stopped' || this.s.phase === 'estop';
    const logT = () => this.log.length;
    switch (req.cmd) {
      case 'hello':
        return ok({ device: 'coffee-roaster', firmware: 'sim', protocol: 1, board: 'sim', name: 'Simulator',
          caps: { probes: [true, true, true], heat2: true, master: true, drumSpeed: false, coolMotorSpeed: false,
            convection: true, panel: false, touch: false, watchdog: false, speaker: true }, storageUsed: 12000, storageTotal: 1900000 });
      case 'status':
        return ok(this.status());
      case 'subscribe':
        this.statusEvery = Number(req.interval ?? 500);
        return ok();
      case 'preheat':
        if (this.s.phase === 'stopped' || (this.s.phase === 'estop' && this.canResume())) return fail('resume or stop the roast first');
        if (!['idle', 'done', 'manual', 'estop'].includes(this.s.phase)) return fail('a roast is running');
        this.log = [];
        this.events = [];
        this.marks = {};
        this.chargeAt = -1;
        this.s.charged = false;
        go('preheat', 'Preheating');
        return ok();
      case 'charge':
        if (!['preheat', 'ready'].includes(this.s.phase)) return fail('preheat first');
        this.s.charged = true;
        this.s.roastSec = 0;
        this.chargeAt = this.log.length;
        this.marks.charge = 0;
        this.s.bt -= 60;  // cold beans
        go('roasting', 'Roasting');
        return ok();
      case 'drop':
        if (this.s.phase !== 'roasting' && !stopped) return fail('nothing to drop');
        if (this.s.phase === 'roasting' || this.resumable) this.marks.drop = this.s.roastSec;
        go('dropping', 'Dropping');
        return ok();
      case 'cool':
        go('cooling', 'Cooling');
        return ok();
      case 'stop':
        if (this.s.phase === 'fault') return fail('clear the fault first');
        if (this.s.phase === 'roasting') {
          this.stopAt = this.clock;
          this.resumable = true;
          this.events.push([logT(), 'stop']);
          go('stopped', 'Roast stopped: heater off');
          return ok();
        }
        this.resumable = false;
        go('idle', 'Stopped');
        return ok();
      case 'estop':
        if (this.s.phase === 'fault') return fail('fault: heater already locked off');
        if (this.s.phase === 'estop') return ok();
        if (this.s.phase !== 'stopped') {
          this.resumable = this.s.phase === 'roasting';
          this.stopAt = this.clock;
        }
        if (this.log.length) this.events.push([logT(), 'estop']);
        go('estop', 'EMERGENCY STOP: all outputs off');
        return ok();
      case 'resume':
        if (!stopped) return fail('not stopped');
        if (!this.resumable) return fail('no roast to resume');
        if (!this.canResume()) return fail('resume window passed');
        this.events.push([logT(), 'resume']);
        go('roasting', 'Roast resumed');
        return ok();
      case 'mark':
        if (this.s.phase !== 'roasting' && !(stopped && this.resumable)) return fail('not roasting');
        this.marks[String(req.event)] = this.s.roastSec;
        return ok();
      case 'manual':
        go(req.value ? 'manual' : 'idle', req.value ? 'Manual control' : 'Manual off');
        return ok();
      case 'heat':
      case 'fan':
      case 'drum':
      case 'convection':
      case 'cool_fan':
      case 'cool_motor': {
        const v = Math.max(0, Math.min(100, Number(req.value)));
        if (['preheat', 'ready', 'roasting', 'stopped'].includes(this.s.phase)) {
          if (req.cmd === 'heat') {
            if (this.s.phase === 'stopped') return fail('stopped: heater off');
            if (!this.heatManual) return fail('heat is automatic: switch heat to manual first');
            this.heatManualPct = v;
            this.s.heat = v;
            return ok();
          }
          const names: Record<string, OverrideName> = { fan: 'fan', drum: 'drum', convection: 'convection', cool_fan: 'coolFan', cool_motor: 'coolMotor' };
          this.ov[names[req.cmd]] = v;
          this.ovPhase = this.s.phase;
          return ok();
        }
        if (this.s.phase !== 'manual') return fail('switch to manual first');
        if (req.cmd !== 'heat' && req.cmd !== 'fan' && req.cmd !== 'drum') return fail('not in the simulator');
        this.manual[req.cmd] = v;
        return ok();
      }
      case 'heat_mode':
        if (!['preheat', 'ready', 'roasting'].includes(this.s.phase)) return fail('no heater control now');
        if (req.value && !this.heatManual) {
          this.heatManual = true;
          this.heatManualPct = this.s.heat;
          this.ovPhase = this.s.phase;
        } else if (!req.value && this.heatManual) this.leaveHeatManual();
        return ok();
      case 'follow':
        if (this.heatManual) this.leaveHeatManual();
        this.ov = {};
        return ok();
      case 'profile.list':
        return ok({ profiles: [...this.profiles.values()].map(({ id, name }) => ({ id, name })), active: this.active });
      case 'profile.get':
        return ok(this.profiles.get(String(req.profileId ?? this.active)) ?? fail('no such profile'));
      case 'profile.put': {
        const np = req.profile as Profile;
        const err = validateProfile(np);
        if (err) return fail(err);
        this.profiles.set(np.id, structuredClone(np));
        return ok();
      }
      case 'profile.delete':
        if (req.profileId === this.active) return fail('cannot delete the active profile');
        this.profiles.delete(String(req.profileId));
        return ok();
      case 'profile.select':
        if (!this.profiles.has(String(req.profileId))) return fail('no such profile');
        this.active = String(req.profileId);
        return ok();
      case 'settings.get':
        return ok(this.settings);
      case 'settings.put': {
        const ns = mergeSettings(this.settings, req.settings as SettingsPatch);
        const err = validateSettings(ns);
        if (err) return fail(err);
        this.settings = ns;
        return ok();
      }
      case 'log.current':
        return ok({ profile: p.id, profileName: p.name, chargeAt: this.chargeAt, marks: this.marks, events: this.events,
          columns: 't,bt,et,sp,heat,fan,b1,b2', samples: this.log });
      case 'sound.list':
        return ok([...this.clips].map(([event, b]) => ({ event, bytes: b.length })));
      case 'sound.delete':
      case 'sound.test':
      case 'sound.put': {
        const event = req.event as SoundEventName;
        if (!SOUND_EVENTS.includes(event)) return fail('unknown sound event');
        if (req.cmd === 'sound.delete') return this.clips.delete(event) ? ok() : fail('no clip for that event');
        if (req.cmd === 'sound.test') {
          this.played.push(event);
          return ok();
        }
        const chunk = fromBase64(String(req.data ?? ''));
        if (chunk.length > CLIP_CHUNK_BYTES) return fail('chunk too large (max 2048 bytes)');
        const offset = Number(req.offset ?? 0);
        const have = offset === 0 ? new Uint8Array(0) : this.uploads.get(event) ?? new Uint8Array(0);
        if (have.length !== offset) return fail(`offset ${offset} does not match the ${have.length} bytes received`);
        if (offset + chunk.length > CLIP_MAX_BYTES) {
          this.uploads.delete(event);
          return fail('clip too large (max 256 KB)');
        }
        const next = new Uint8Array(have.length + chunk.length);
        next.set(have);
        next.set(chunk, have.length);
        this.uploads.set(event, next);
        if (req.final) {
          this.uploads.delete(event);
          const err = checkWav(next.buffer);
          if (err) return fail(err);
          this.clips.set(event, next);
        }
        return ok({ received: next.length });
      }
      case 'log.list':
        return ok({ logs: [] });
      default:
        return ok();  // other commands: accepted, no effect in the simulator
    }
  }

  private emit(msg: unknown) {
    queueMicrotask(() => this.lineCb(JSON.stringify(msg)));
  }

  private setpoint(): number | undefined {
    const p = this.profiles.get(this.active)!;
    if (this.s.phase === 'preheat' || this.s.phase === 'ready') return preheatTemp(p);
    if (this.s.phase === 'roasting') return setpointAt(p, this.s.roastSec);
    return undefined;
  }

  /** The bean probes see the bean mass slightly differently (placement, lag); BT per beanProbes / beanMode. */
  private beans() {
    const t = this.clock;
    const two = this.settings.beanProbes === 2;
    const b1 = this.beanOk[0] ? +(this.s.bt - 0.6 + 0.8 * Math.sin(t / 40)).toFixed(1) : undefined;
    const b2 = two && this.beanOk[1] ? +(this.s.bt + 1.4 + 0.6 * Math.sin(t / 25)).toFixed(1) : undefined;
    const mode = two ? this.settings.beanMode : 'bean1';
    let bt: number | undefined;
    if (b1 !== undefined && b2 !== undefined && mode === 'average') bt = +((b1 + b2) / 2).toFixed(1);
    else if (mode === 'bean2') bt = b2 ?? b1;
    else bt = b1 ?? b2;
    const split = b1 !== undefined && b2 !== undefined && Math.abs(b1 - b2) > this.settings.beanMismatch;
    return { b1, b2, bt, split };
  }

  private step(dt: number) {
    const p = this.profiles.get(this.active)!;
    const s = this.s;
    this.clock += dt;
    if (this.ovPhase && s.phase !== this.ovPhase && !(this.ovPhase === 'preheat' && s.phase === 'ready')) {
      this.ov = {};
      this.heatManual = false;
      this.ovPhase = '';
    }
    s.phaseSec += dt;
    if (s.charged && ['roasting', 'stopped', 'estop'].includes(s.phase)) s.roastSec += dt;
    const sp = this.setpoint();
    const beans = this.beans();
    const bt = beans.bt ?? s.bt;
    const fallback = this.settings.beanProbes === 2 && (beans.b1 === undefined) !== (beans.b2 === undefined);
    if (fallback && !this.beanFallback)
      s.notice = beans.b1 !== undefined ? 'Bean probe 2 lost: BT from bean 1' : 'Bean probe 1 lost: BT from bean 2';
    this.beanFallback = fallback;
    if (sp !== undefined) {
      const err = sp - bt;
      s.integral = Math.max(-100, Math.min(100, s.integral + 0.05 * err * dt));
      s.heat = Math.max(0, Math.min(100, 4 * err + s.integral));
      if (this.heatManual) s.heat = this.heatManualPct;
    } else s.heat = s.phase === 'manual' ? this.manual.heat : 0;
    s.et += ((s.heat / 100) * 6 - (s.et - 24) * 0.02) * dt;
    s.bt += (s.et - s.bt) * 0.05 * dt;
    if (s.phase === 'preheat' && bt >= preheatTemp(p) - 2 && s.phaseSec > 30) {
      s.phase = 'ready';
      s.notice = 'Preheat done: add the beans, then Charge';
    }
    if (s.phase === 'roasting' && (s.roastSec >= roastLength(p) || (p.drop?.temp && bt >= p.drop.temp)))
      s.notice = 'Drop now';
    if (s.phase === 'dropping' && s.phaseSec >= (p.drop?.ejectSec ?? 10)) {
      s.phase = 'cooling';
      s.phaseSec = 0;
    }
    if (s.phase === 'cooling') s.bt += (24 - s.bt) * 0.02 * dt;
    if (s.phase === 'cooling' && s.phaseSec >= (p.cool?.seconds ?? 240)) {
      s.phase = 'done';
      s.notice = 'Roast done';
    }
    if ((['preheat', 'ready', 'roasting', 'dropping', 'cooling'].includes(s.phase) ||
        (['stopped', 'estop'].includes(s.phase) && this.log.length > 0)) && Math.floor(s.phaseSec) !== Math.floor(s.phaseSec - dt))
      this.log.push([this.log.length, beans.bt ?? 0, +s.et.toFixed(1), sp ?? 0, Math.round(s.heat), this.status().out.fan,
        beans.b1 ?? 0, beans.b2 ?? 0]);
    const now = Date.now();
    if (this.statusEvery && now - this.lastStatus >= this.statusEvery) {
      this.lastStatus = now;
      this.emit({ event: 'status', data: this.status() });
    }
  }

  /** Back to the PID without a jump: the integral picks up the manual demand. */
  private leaveHeatManual() {
    this.heatManual = false;
    const sp = this.setpoint();
    if (sp !== undefined) this.s.integral = Math.max(-100, Math.min(100, this.heatManualPct - 4 * (sp - (this.beans().bt ?? this.s.bt))));
  }

  private canResume() {
    if ((this.s.phase !== 'stopped' && this.s.phase !== 'estop') || !this.resumable) return false;
    const limit = this.settings.resumeLimitSec;
    return limit <= 0 || this.clock - this.stopAt <= limit;
  }

  private stopFields(): Partial<Status> {
    const can = this.canResume();
    if (this.s.phase !== 'stopped' && this.s.phase !== 'estop') return { canResume: false };
    const limit = this.settings.resumeLimitSec;
    const since = this.clock - this.stopAt;
    return {
      canResume: can,
      stoppedSec: +since.toFixed(1),
      resumeLeftSec: !can ? 0 : limit <= 0 ? -1 : +Math.max(0.1, limit - since).toFixed(1),
    };
  }

  private status(): Status {
    const p = this.profiles.get(this.active)!;
    const s = this.s;
    const roasting = s.phase === 'roasting' || s.phase === 'stopped';
    const active = ['preheat', 'ready', 'roasting'].includes(s.phase);
    const window = (Date.now() / 1000) % 2;
    const { b1, b2, bt, split } = this.beans();
    const et = +s.et.toFixed(1);
    const o = (k: OverrideName, v: number) => this.ov[k] ?? v;
    const overrides = Object.keys(this.ov) as OverrideName[];
    const last = this.log.length > 30 ? this.log[this.log.length - 31][1] : (bt ?? 0);
    return {
      phase: s.phase, profile: p.id, bt, et, probes: [b1 ?? null, b2 ?? null, et], bean1: b1, bean2: b2, env: et,
      beanProbes: this.settings.beanProbes, beanMode: this.settings.beanMode,
      ...(split ? { beanSplit: true } : {}),
      ror: this.log.length > 30 && bt !== undefined ? +((bt - last) * 2).toFixed(1) : 0, sp: this.setpoint(), roastSec: s.roastSec,
      phaseSec: s.phaseSec, amps: window < (s.heat / 100) * 2 ? 11 : 0,
      out: {
        heat: Math.round(s.heat), heat1: window < (s.heat / 100) * 2, heat2: false, master: active,
        drum: s.phase === 'manual' ? this.manual.drum : active || roasting || s.phase === 'dropping' ? o('drum', Math.round(drumAt(p, s.roastSec))) : 0,
        fan: s.phase === 'manual' ? this.manual.fan : roasting ? o('fan', Math.round(fanAt(p, s.roastSec))) : active ? o('fan', p.preheat?.fan ?? 15) : 0,
        convection: active || roasting ? o('convection', active ? Math.round(curveAt(p.convection, s.roastSec, 0)) : 0) : 0,
        coolMotor: ['dropping', 'cooling'].includes(s.phase) ? 100 : active || roasting ? o('coolMotor', 0) : 0,
        coolFan: ['dropping', 'cooling'].includes(s.phase) ? 100 : active || roasting ? o('coolFan', 0) : 0, eject: s.phase === 'dropping', light: active || roasting ? 100 : 0,
        aux: false, buzzer: false,
      },
      marks: this.marks, notice: s.notice, ...this.stopFields(), heatManual: this.heatManual,
      ...(overrides.length ? { overrides } : {}),
    };
  }
}
