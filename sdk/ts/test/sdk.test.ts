import { describe, expect, it } from 'vitest';
import {
  RoasterClient,
  SimTransport,
  checkWav,
  curveAt,
  encodeWav,
  setpointAt,
  tileValue,
  validateProfile,
  validateSettings,
  type Profile,
  type RoastLog,
  type Status,
} from '../src';

const medium: Profile = {
  id: 'medium',
  name: 'Medium',
  preheat: { temp: 190 },
  temp: [[0, 190], [60, 150], [240, 165], [420, 185], [600, 205], [720, 216]],
};

describe('profile math (same as the firmware)', () => {
  it('interpolates and clamps', () => {
    expect(curveAt([[0, 100], [100, 200]], -5)).toBe(100);
    expect(curveAt([[0, 100], [100, 200]], 50)).toBe(150);
    expect(curveAt([[0, 100], [100, 200]], 500)).toBe(200);
    expect(curveAt([], 10, 42)).toBe(42);
    expect(setpointAt(medium, 150)).toBeCloseTo(157.5);
  });

  it('validates like the roaster', () => {
    expect(validateProfile(medium)).toBe('');
    expect(validateProfile({ ...medium, id: 'Bad Id' })).toMatch(/^id/);
    expect(validateProfile({ ...medium, temp: [[10, 100], [5, 120]] })).toMatch(/time order/);
  });
});

describe('client over the simulator', () => {
  it('connects, lists profiles and runs commands', async () => {
    const client = new RoasterClient(new SimTransport());
    const hello = await client.open(0);
    expect(hello.device).toBe('coffee-roaster');
    const { profiles, active } = await client.listProfiles();
    expect(profiles.length).toBeGreaterThan(0);
    expect(active).toBe('medium');
    await expect(client.control({ cmd: 'charge' })).rejects.toThrow('preheat first');
    await client.control({ cmd: 'preheat' });
    expect((await client.request<{ phase: string }>('status')).phase).toBe('preheat');
    await client.close();
  });
});

describe('bean probes in the simulator', () => {
  const statusOf = (client: RoasterClient) => client.request<Status>('status');

  it('reports both bean probes and follows beanMode', async () => {
    const sim = new SimTransport();
    const client = new RoasterClient(sim);
    await client.open(0);
    let s = await statusOf(client);
    expect(s.beanProbes).toBe(2);
    expect(s.beanMode).toBe('average');
    expect(s.bean1).toBeTypeOf('number');
    expect(s.bean2).toBeTypeOf('number');
    expect(s.bean1).not.toBe(s.bean2);
    expect(s.probes).toEqual([s.bean1, s.bean2, s.env]);
    expect(s.bt).toBeCloseTo((s.bean1! + s.bean2!) / 2, 0);

    await client.saveSettings({ beanMode: 'bean2' });
    s = await statusOf(client);
    expect(s.bt).toBe(s.bean2);
    await client.saveSettings({ beanMode: 'bean1' });
    s = await statusOf(client);
    expect(s.bt).toBe(s.bean1);
    await expect(client.saveSettings({ beanMode: 'both' as never })).rejects.toThrow('beanMode');

    await client.saveSettings({ beanProbes: 1, beanMode: 'bean2' });
    s = await statusOf(client);
    expect(s.bean2).toBeUndefined();
    expect(s.bt).toBe(s.bean1);
    await client.close();
  });

  it('falls back to the other probe with a notice', async () => {
    const sim = new SimTransport();
    const client = new RoasterClient(sim);
    await client.open(0);
    await client.saveSettings({ beanMode: 'bean1' });
    sim.beanOk = [false, true];
    await new Promise((r) => setTimeout(r, 150));
    const s = await statusOf(client);
    expect(s.bean1).toBeUndefined();
    expect(s.bt).toBe(s.bean2);
    expect(s.notice).toMatch(/bean 2/);
    await client.close();
  });

  it('logs b1 and b2 per sample', async () => {
    const sim = new SimTransport();
    sim.speed = 20;
    const client = new RoasterClient(sim);
    await client.open(0);
    await client.control({ cmd: 'preheat' });
    await new Promise((r) => setTimeout(r, 250));
    const log = await client.request<RoastLog>('log.current');
    expect(log.columns).toBe('t,bt,et,sp,heat,fan,b1,b2');
    expect(log.samples.length).toBeGreaterThan(0);
    const row = log.samples[0];
    expect(row).toHaveLength(8);
    expect(row[6]).toBeGreaterThan(0);
    expect(row[7]).toBeGreaterThan(0);
    await client.close();
  });
});

describe('stop, resume, e-stop in the simulator', () => {
  const statusOf = (client: RoasterClient) => client.request<Status>('status');
  const roasting = async () => {
    const sim = new SimTransport();
    sim.speed = 50;
    const client = new RoasterClient(sim);
    await client.open(0);
    await client.control({ cmd: 'preheat' });
    await client.control({ cmd: 'charge' });
    await new Promise((r) => setTimeout(r, 120));
    return { sim, client };
  };

  it('stops, keeps the clock running and resumes', async () => {
    const { client } = await roasting();
    await client.control({ cmd: 'stop' });
    let s = await statusOf(client);
    expect(s.phase).toBe('stopped');
    expect(s.out.heat).toBe(0);
    expect(s.out.drum).toBeGreaterThan(0);
    expect(s.canResume).toBe(true);
    expect(s.resumeLeftSec).toBeGreaterThan(0);
    const t0 = s.roastSec;
    await new Promise((r) => setTimeout(r, 120));
    s = await statusOf(client);
    expect(s.roastSec).toBeGreaterThan(t0);
    expect(s.stoppedSec).toBeGreaterThan(0);
    await client.resume();
    s = await statusOf(client);
    expect(s.phase).toBe('roasting');
    const log = await client.currentLog();
    expect(log.events?.map((e) => e[1])).toEqual(['stop', 'resume']);
    await client.close();
  });

  it('refuses resume after the window; 0 = no limit', async () => {
    const { client } = await roasting();
    await client.saveSettings({ resumeLimitSec: 60 });
    await client.control({ cmd: 'stop' });
    await new Promise((r) => setTimeout(r, 1400));  // 70 s simulated
    let s = await statusOf(client);
    expect(s.canResume).toBe(false);
    expect(s.resumeLeftSec).toBe(0);
    await expect(client.resume()).rejects.toThrow('resume window passed');
    await client.saveSettings({ resumeLimitSec: 0 });
    s = await statusOf(client);
    expect(s.resumeLeftSec).toBe(-1);
    await client.resume();
    await client.close();
  });

  it('e-stop turns every output off; drop works from it', async () => {
    const { client } = await roasting();
    await client.estop();
    const s = await statusOf(client);
    expect(s.phase).toBe('estop');
    const o = s.out;
    expect([o.heat, o.drum, o.fan, o.convection, o.coolFan, o.coolMotor, o.light]).toEqual([0, 0, 0, 0, 0, 0, 0]);
    expect(o.eject).toBe(false);
    expect(s.canResume).toBe(true);
    await client.control({ cmd: 'drop' });
    expect((await statusOf(client)).phase).toBe('dropping');
    await client.close();
  });

  it('takes live overrides and manual heat during the roast', async () => {
    const { client } = await roasting();
    await expect(client.control({ cmd: 'heat', value: 50 })).rejects.toThrow('heat is automatic');
    await client.control({ cmd: 'fan', value: 77 });
    await client.control({ cmd: 'convection', value: 33 });
    let s = await statusOf(client);
    expect(s.out.fan).toBe(77);
    expect(s.out.convection).toBe(33);
    expect(s.overrides).toEqual(['fan', 'convection']);
    await client.setHeatMode(true);
    await client.control({ cmd: 'heat', value: 40 });
    await new Promise((r) => setTimeout(r, 40));
    s = await statusOf(client);
    expect(s.heatManual).toBe(true);
    expect(s.out.heat).toBe(40);
    await client.followProfile();
    s = await statusOf(client);
    expect(s.heatManual).toBe(false);
    expect(s.overrides).toBeUndefined();
    await client.control({ cmd: 'fan', value: 90 });
    await client.control({ cmd: 'stop' });
    await new Promise((r) => setTimeout(r, 40));
    expect((await statusOf(client)).overrides).toBeUndefined();  // a phase change clears them
    await client.close();
  });
});

describe('settings and sounds', () => {
  it('has defaults, merges nested patches and validates', async () => {
    const client = new RoasterClient(new SimTransport());
    await client.open(0);
    let st = await client.getSettings();
    expect(st.resumeLimitSec).toBe(120);
    expect(st.sound.volume).toBe(70);
    expect(st.display.refreshMs).toBe(250);
    await client.saveSettings({ sound: { volume: 30, alerts: [{ enabled: true, temp: 196, probe: 'bt' }] as never }, display: { air: 'value' } });
    st = await client.getSettings();
    expect(st.sound.volume).toBe(30);
    expect(st.sound.enabled).toBe(true);
    expect(st.sound.alerts[0]).toEqual({ enabled: true, temp: 196, probe: 'bt' });
    expect(st.sound.alerts[1].enabled).toBe(false);
    expect(st.display.air).toBe('value');
    expect(st.display.heat).toBe('percent');
    await expect(client.saveSettings({ resumeLimitSec: 30 })).rejects.toThrow('resumeLimitSec');
    await expect(client.saveSettings({ display: { refreshMs: 300 as never } })).rejects.toThrow('refreshMs');
    expect(validateSettings(st)).toBe('');
    expect(tileValue('value', 50, { maxRpm: 3000 })).toEqual({ value: 1500, unit: 'rpm' });
    expect(tileValue('value', 50, { maxRpm: 0 }).value).toBeUndefined();
    expect(tileValue('percent', 50, { maxRpm: 3000 })).toEqual({ value: 50, unit: '%' });
    await client.close();
  });

  it('uploads a clip in chunks, lists, tests and deletes it', async () => {
    const sim = new SimTransport();
    const client = new RoasterClient(sim);
    await client.open(0);
    const samples = new Float32Array(16000 * 0.5).map((_, i) => Math.sin(i / 10) * 0.5);
    const wav = encodeWav(samples, 16000);
    expect(checkWav(wav)).toBe('');
    const progress: number[] = [];
    await client.uploadSound('dropReady', wav, (sent) => progress.push(sent));
    expect(progress.length).toBe(Math.ceil(wav.byteLength / 2048));
    expect(await client.listSounds()).toEqual([{ event: 'dropReady', bytes: wav.byteLength }]);
    expect(sim.clips.get('dropReady')).toEqual(new Uint8Array(wav));
    await client.testSound('dropReady');
    expect(sim.played).toEqual(['dropReady']);
    await client.deleteSound('dropReady');
    expect(await client.listSounds()).toEqual([]);
    await expect(client.uploadSound('roastEnd', new ArrayBuffer(10))).rejects.toThrow('not a WAV');
    const stereo = encodeWav(samples, 44100);
    expect(checkWav(stereo)).toMatch(/sample rate/);
    await expect(client.request('sound.put', { event: 'roastEnd', offset: 100, data: '', final: false })).rejects.toThrow('offset');
    await client.close();
  });
});
