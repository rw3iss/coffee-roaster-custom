import { useEffect, useRef, useState } from 'preact/hooks';
import {
  defaultDisplaySettings,
  formatClock,
  formatTemp,
  setpointAt,
  tileValue,
  type BeanMode,
  type ControlCommand,
  type Profile,
  type RoastLog,
  type TileMode,
  type OverrideName,
} from '@roaster/sdk';
import { CurveChart } from '../components/CurveChart';
import { connection, useConnection } from '../state';

const PRIMARY: Record<string, { label: string; cmd?: ControlCommand['cmd'] }> = {
  idle: { label: 'Preheat', cmd: 'preheat' },
  done: { label: 'Preheat', cmd: 'preheat' },
  preheat: { label: 'Charge', cmd: 'charge' },
  ready: { label: 'Charge', cmd: 'charge' },
  roasting: { label: 'Drop', cmd: 'drop' },
  fault: { label: 'Reset', cmd: 'reset' },
  dropping: { label: 'Dropping' },
  cooling: { label: 'Cooling' },
  manual: { label: 'Manual' },
  stopped: { label: 'Drop', cmd: 'drop' },
  estop: { label: 'Drop', cmd: 'drop' },
};
// Stop needs a second press in these phases.
const CONFIRM_STOP = ['preheat', 'ready', 'roasting', 'dropping', 'cooling', 'manual'];

const BEAN_MODES: Record<BeanMode, string> = { average: 'average', bean1: 'bean 1', bean2: 'bean 2' };

export function Dashboard() {
  const conn = useConnection();
  const s = conn.status;
  const [profile, setProfile] = useState<Profile>();
  const [log, setLog] = useState<RoastLog>();
  const [error, setError] = useState('');
  const [confirmStop, setConfirmStop] = useState(false);
  const confirmTimer = useRef<ReturnType<typeof setTimeout>>();

  useEffect(() => {
    void conn.client?.getProfile().then(setProfile);
  }, [s?.profile]);
  useEffect(() => {
    const t = setInterval(() => void conn.client?.currentLog().then(setLog).catch(() => {}), 2000);
    return () => clearInterval(t);
  }, [conn.client]);

  if (!s) return <p class="muted">Waiting for status…</p>;
  const send = (c: ControlCommand) => connection.client?.control(c).then(() => setError('')).catch((e) => setError(e.message));
  const primary = PRIMARY[s.phase];
  const st = conn.settings;
  const disp = st?.display ?? defaultDisplaySettings();
  const fahrenheit = st?.fahrenheit ?? false;
  const temp = (c: number | undefined) => formatTemp(c, fahrenheit, disp.tempDecimals);
  const ov = (name: OverrideName) => (s.overrides?.includes(name) ? ' · manual' : '');
  const tile = (mode: TileMode, pct: number, maxRpm?: number) => {
    const v = tileValue(mode, pct, maxRpm === undefined ? { setpoint: s.sp } : { maxRpm });
    if (v.unit === 'C') return temp(v.value);
    return v.value === undefined ? '--' : `${Math.round(v.value)}${v.unit === '%' ? '%' : ' rpm'}`;
  };
  const stopped = s.phase === 'stopped' || s.phase === 'estop';
  const stop = () => {
    if (s.alarm) return send({ cmd: 'silence' });
    if (CONFIRM_STOP.includes(s.phase) && !confirmStop) {
      setConfirmStop(true);
      clearTimeout(confirmTimer.current);
      confirmTimer.current = setTimeout(() => setConfirmStop(false), 3000);
      return;
    }
    clearTimeout(confirmTimer.current);
    setConfirmStop(false);
    return send({ cmd: 'stop' });
  };
  const resumeLabel =
    s.resumeLeftSec === undefined || s.resumeLeftSec < 0 ? 'Resume' : `Resume (${formatClock(s.resumeLeftSec)} left)`;
  const twoBeans = s.beanProbes === 2;
  const column = (i: number): [number, number][] =>
    log?.samples.filter((r) => r[i]).map((r) => [r[0], r[i] as number]) ?? [];
  const chargeAt = log && log.chargeAt >= 0 ? log.chargeAt : (log?.samples.length ?? 0);
  const maxT = Math.max(log?.samples.length ?? 0, chargeAt + (profile?.drop?.maxSec ?? 900) + 60);
  const plan: [number, number][] = profile
    ? Array.from({ length: 120 }, (_, i) => {
        const t = (maxT * i) / 119;
        return [t, t < chargeAt ? (profile.preheat?.temp ?? 200) : setpointAt(profile, t - chargeAt)];
      })
    : [];

  return (
    <section class="dashboard">
      <header class="row">
        <span class={`phase phase-${s.phase}`}>{s.phase}</span>
        <span class="muted grow">{profile?.name}</span>
        <span class="clock">{formatClock(s.roastSec || s.phaseSec)}</span>
      </header>
      {(s.fault || s.notice) && <p class={s.fault ? 'banner fault' : 'banner'}>{s.fault ? `Fault: ${s.fault}` : s.notice}</p>}
      <div class="readings">
        <Reading label={twoBeans ? `Bean (${BEAN_MODES[s.beanMode ?? 'average']})` : 'Bean'} value={temp(s.bt)} class="bt" />
        {twoBeans && <Reading label="Bean 1" value={temp(s.bean1)} class={s.beanSplit ? 'b1 split' : 'b1'} />}
        {twoBeans && <Reading label="Bean 2" value={temp(s.bean2)} class={s.beanSplit ? 'b2 split' : 'b2'} />}
        <Reading label="Env" value={temp(s.et)} class="et" />
        <Reading label="Target" value={temp(s.sp)} class="sp" />
        <Reading label="RoR" value={`${s.ror.toFixed(1)}/min`} />
        <Reading
          label={s.heatManual ? 'Heat (manual)' : 'Heat'}
          value={`${disp.heat === 'value' ? tile('value', s.out.heat) : `${Math.round(s.out.heat)}%`}${s.amps !== undefined ? ` · ${s.amps.toFixed(1)} A` : ''}`}
          class="heat"
        />
      </div>
      <CurveChart
        maxT={maxT}
        series={[
          { className: 'sp', points: plan },
          ...(twoBeans ? [{ className: 'b1', points: column(6) }, { className: 'b2', points: column(7) }] : []),
          { className: 'et', points: column(2) },
          { className: 'bt', points: column(1) },
        ]}
      />
      <div class="chips">
        <Chip on={s.out.drum > 0}>Drum {tile(disp.drum, s.out.drum, disp.drumMaxRpm)}{ov('drum')}</Chip>
        <Chip on={s.out.fan > 0}>Air {tile(disp.air, s.out.fan, disp.airMaxRpm)}{ov('fan')}</Chip>
        <Chip on={s.out.convection > 0}>Convection {tile(disp.conv, s.out.convection, disp.convMaxRpm)}{ov('convection')}</Chip>
        <Chip on={s.out.coolMotor > 0 || s.out.coolFan > 0}>Cooling{ov('coolFan') || ov('coolMotor')}</Chip>
        {(s.overrides?.length ?? 0) > 0 && (
          <button class="small" onClick={() => send({ cmd: 'follow' } as ControlCommand)}>Follow profile</button>
        )}
        <Chip on={s.out.eject}>Eject</Chip>
        <Chip on={s.out.light > 0}>Light</Chip>
      </div>
      <div class="row actions">
        {stopped && (
          <button class="primary" disabled={!s.canResume} onClick={() => connection.client?.resume().then(() => setError('')).catch((e) => setError(e.message))}>
            {s.canResume ? resumeLabel : 'Resume window passed'}
          </button>
        )}
        <button class={stopped ? '' : 'primary'} disabled={!primary?.cmd} onClick={() => primary?.cmd && send({ cmd: primary.cmd } as ControlCommand)}>
          {primary?.label}
        </button>
        <button disabled={s.phase !== 'roasting' && !(stopped && s.canResume)} onClick={() => send({ cmd: 'mark', event: 'first_crack' })}>First crack</button>
        <button onClick={() => send({ cmd: 'adjust', value: -1 })}>−1°</button>
        <button onClick={() => send({ cmd: 'adjust', value: 1 })}>+1°</button>
        <button class={confirmStop ? 'danger confirm' : 'danger'} onClick={stop}>
          {s.alarm ? 'Silence' : confirmStop ? 'Stop roast? Press again' : 'Stop'}
        </button>
        <span class="grow" />
        <button class="estop" disabled={s.phase === 'fault' || s.phase === 'estop'} onClick={() => send({ cmd: 'estop' })}>
          E-STOP
        </button>
      </div>
      {stopped && (
        <p class="banner fault">
          {s.phase === 'estop' ? 'Emergency stop: every output is off.' : 'Stopped: heater off, drum and air still running.'}{' '}
          {s.stoppedSec !== undefined && `Stopped ${formatClock(s.stoppedSec)} ago.`}
        </p>
      )}
      {error && <p class="banner fault">{error}</p>}
    </section>
  );
}

function Reading(props: { label: string; value: string; class?: string }) {
  return (
    <div class={`reading ${props.class ?? ''}`}>
      <span class="muted">{props.label}</span>
      <strong>{props.value}</strong>
    </div>
  );
}

function Chip(props: { on: boolean; children: preact.ComponentChildren }) {
  return <span class={props.on ? 'chip on' : 'chip'}>{props.children}</span>;
}
