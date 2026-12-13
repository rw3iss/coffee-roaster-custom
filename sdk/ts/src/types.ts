// Message shapes of protocol/PROTOCOL.md. Keep in step with firmware/lib/roaster_core/src/roaster/Json.cpp.

export type Phase = 'idle' | 'preheat' | 'ready' | 'roasting' | 'dropping' | 'cooling' | 'done' | 'manual' | 'fault';

export type Fault =
  | 'sensor_bt'
  | 'sensor_et'
  | 'over_temp_bt'
  | 'over_temp_et'
  | 'heater_stuck_on'
  | 'heater_no_current'
  | 'heater_no_effect'
  | 'watchdog';

export type MarkName = 'charge' | 'dry_end' | 'first_crack' | 'first_crack_end' | 'second_crack' | 'drop';
export type ProbeName = 'bt' | 'et';
/** How BT comes from two bean probes (Settings.beanProbes = 2). A probe that fails: BT from the other one. */
export type BeanMode = 'average' | 'bean1' | 'bean2';

/** [seconds since charge, value] */
export type CurvePoint = [number, number];

export interface Outputs {
  heat: number;
  heat1: boolean;
  heat2: boolean;
  master: boolean;
  drum: number;
  fan: number;
  convection: number;
  coolMotor: number;
  coolFan: number;
  eject: boolean;
  light: number;
  aux: boolean;
  buzzer: boolean;
}

export interface Status {
  phase: Phase;
  fault?: Fault;
  profile: string;
  bt?: number;
  et?: number;
  /** Per channel (offsets added): bean 1, bean 2, environment (null = no reading). */
  probes: (number | null)[];
  /** Bean probe 1 / 2 and environment by name; missing = no reading (bean2: also when beanProbes is 1). */
  bean1?: number;
  bean2?: number;
  env?: number;
  beanProbes?: 1 | 2;
  beanMode?: BeanMode;
  ror: number;
  sp?: number;
  spOffset?: number;
  amps?: number;
  roastSec: number;
  phaseSec: number;
  out: Outputs;
  marks: Partial<Record<MarkName, number>>;
  alarm?: boolean;
  beanSplit?: boolean;
  notice?: string;
}

export interface Profile {
  id: string;
  name: string;
  notes?: string;
  controlProbe?: ProbeName;
  preheat?: { temp?: number; probe?: ProbeName; holdSec?: number; maxSec?: number; fan?: number; drum?: number };
  temp: CurvePoint[];
  fan?: CurvePoint[];
  drum?: CurvePoint[];
  convection?: CurvePoint[];
  drop?: { temp?: number; maxSec?: number; auto?: boolean; ejectSec?: number };
  cool?: { seconds?: number; untilTemp?: number; fan?: number; motor?: number };
}

export interface ProfileInfo {
  id: string;
  name: string;
}

export interface Settings {
  deviceName: string;
  fahrenheit: boolean;
  pid: { kp: number; ki: number; kd: number };
  heatWindowSec: number;
  heaterCount: 1 | 2;
  beanProbes: 1 | 2;
  beanMode: BeanMode;
  beanMismatch: number;
  maxHeatPct: number;
  maxBt: number;
  maxEt: number;
  currentSensor: boolean;
  ctAmpsPerVolt: number;
  heaterMinAmps: number;
  heaterOffMaxAmps: number;
  noEffectSec: number;
  noEffectRise: number;
  noEffectBelow: number;
  /** C added to bean 1, bean 2, environment. */
  offset: [number, number, number];
}

export interface Caps {
  probes: [boolean, boolean, boolean];
  heat2: boolean;
  master: boolean;
  drumSpeed: boolean;
  coolMotorSpeed: boolean;
  convection: boolean;
  panel: boolean;
  touch: boolean;
  watchdog: boolean;
  /** I2S speaker amplifier fitted (LITE rev L3); otherwise a buzzer. */
  speaker: boolean;
}

export interface Hello {
  device: 'coffee-roaster';
  firmware: string;
  protocol: number;
  board: 'rev-a' | 'lite' | string;
  name: string;
  caps: Caps;
  storageUsed: number;
  storageTotal: number;
}

export type LogRow =
  | [number, number, number, number, number, number]
  | [number, number, number, number, number, number, number, number];

export interface RoastLog {
  profile: string;
  profileName: string;
  chargeAt: number;
  marks: Partial<Record<MarkName, number>>;
  columns: string;
  /**
   * [t, bt, et, sp, heat, fan, b1, b2] per second; t = s since the log started, b1 / b2 = bean probe 1 / 2
   * (0 = no reading). Logs from older firmware have only the first six columns.
   */
  samples: LogRow[];
}

/** Roast control commands and their arguments. */
export type ControlCommand =
  | { cmd: 'preheat' | 'charge' | 'drop' | 'cool' | 'stop' | 'reset' | 'silence' }
  | { cmd: 'mark'; event: Exclude<MarkName, 'charge' | 'drop'> }
  | { cmd: 'adjust'; value: number }
  | { cmd: 'manual' | 'eject' | 'aux'; value: boolean }
  | { cmd: 'heat' | 'fan' | 'cool_fan' | 'drum' | 'cool_motor' | 'convection' | 'light'; value: number };

export interface Response<T = unknown> {
  id?: number;
  ok: boolean;
  error?: string;
  data?: T;
}

export interface StatusEvent {
  event: 'status';
  data: Status;
}
