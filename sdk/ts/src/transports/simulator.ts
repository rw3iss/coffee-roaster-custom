// A pretend roaster in the browser: builds and demos the apps without hardware. It speaks the same protocol, with a
// simple heat model and a shortened state machine (the real logic is the firmware's; see firmware/test for its tests).
import { curveAt, drumAt, fanAt, preheatTemp, roastLength, setpointAt, validateProfile } from '../profile';
import type { BeanMode, LogRow, Phase, Profile, Settings, Status } from '../types';

const BEAN_MODES: BeanMode[] = ['average', 'bean1', 'bean2'];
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
  };
  private s = { phase: 'idle' as Phase, bt: 24, et: 26, heat: 0, phaseSec: 0, roastSec: 0, charged: false, integral: 0, notice: '' };
  private manual = { heat: 0, fan: 0, drum: 0 };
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
    };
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
        if (!['idle', 'done', 'manual'].includes(this.s.phase)) return fail('a roast is running');
        this.log = [];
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
        if (this.s.phase !== 'roasting') return fail('nothing to drop');
        this.marks.drop = this.s.roastSec;
        go('dropping', 'Dropping');
        return ok();
      case 'cool':
        go('cooling', 'Cooling');
        return ok();
      case 'stop':
        go('idle', 'Stopped');
        return ok();
      case 'mark':
        if (this.s.phase !== 'roasting') return fail('not roasting');
        this.marks[String(req.event)] = this.s.roastSec;
        return ok();
      case 'manual':
        go(req.value ? 'manual' : 'idle', req.value ? 'Manual control' : 'Manual off');
        return ok();
      case 'heat':
      case 'fan':
      case 'drum':
        if (this.s.phase !== 'manual') return fail('switch to manual first');
        this.manual[req.cmd] = Number(req.value);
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
        const ns = { ...this.settings, ...(req.settings as Partial<Settings>) };
        if (!BEAN_MODES.includes(ns.beanMode)) return fail('beanMode: "average", "bean1" or "bean2"');
        if (ns.beanProbes !== 1 && ns.beanProbes !== 2) return fail('beanProbes: 1 or 2');
        this.settings = ns;
        return ok();
      }
      case 'log.current':
        return ok({ profile: p.id, profileName: p.name, chargeAt: this.chargeAt, marks: this.marks,
          columns: 't,bt,et,sp,heat,fan,b1,b2', samples: this.log });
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
    s.phaseSec += dt;
    if (s.charged && ['roasting'].includes(s.phase)) s.roastSec += dt;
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
    if (['preheat', 'ready', 'roasting', 'dropping', 'cooling'].includes(s.phase) && Math.floor(s.phaseSec) !== Math.floor(s.phaseSec - dt))
      this.log.push([this.log.length, beans.bt ?? 0, +s.et.toFixed(1), sp ?? 0, Math.round(s.heat), this.status().out.fan,
        beans.b1 ?? 0, beans.b2 ?? 0]);
    const now = Date.now();
    if (this.statusEvery && now - this.lastStatus >= this.statusEvery) {
      this.lastStatus = now;
      this.emit({ event: 'status', data: this.status() });
    }
  }

  private status(): Status {
    const p = this.profiles.get(this.active)!;
    const s = this.s;
    const roasting = s.phase === 'roasting';
    const active = ['preheat', 'ready', 'roasting'].includes(s.phase);
    const window = (Date.now() / 1000) % 2;
    const { b1, b2, bt, split } = this.beans();
    const et = +s.et.toFixed(1);
    const last = this.log.length > 30 ? this.log[this.log.length - 31][1] : (bt ?? 0);
    return {
      phase: s.phase, profile: p.id, bt, et, probes: [b1 ?? null, b2 ?? null, et], bean1: b1, bean2: b2, env: et,
      beanProbes: this.settings.beanProbes, beanMode: this.settings.beanMode,
      ...(split ? { beanSplit: true } : {}),
      ror: this.log.length > 30 && bt !== undefined ? +((bt - last) * 2).toFixed(1) : 0, sp: this.setpoint(), roastSec: s.roastSec,
      phaseSec: s.phaseSec, amps: window < (s.heat / 100) * 2 ? 11 : 0,
      out: {
        heat: Math.round(s.heat), heat1: window < (s.heat / 100) * 2, heat2: false, master: active,
        drum: s.phase === 'manual' ? this.manual.drum : active || s.phase === 'dropping' ? Math.round(drumAt(p, s.roastSec)) : 0,
        fan: s.phase === 'manual' ? this.manual.fan : roasting ? Math.round(fanAt(p, s.roastSec)) : active ? (p.preheat?.fan ?? 15) : 0,
        convection: Math.round(curveAt(p.convection, s.roastSec, 0)), coolMotor: ['dropping', 'cooling'].includes(s.phase) ? 100 : 0,
        coolFan: ['dropping', 'cooling'].includes(s.phase) ? 100 : 0, eject: s.phase === 'dropping', light: active ? 100 : 0,
        aux: false, buzzer: false,
      },
      marks: this.marks, notice: s.notice,
    };
  }
}
