import { describe, expect, it } from 'vitest';
import { RoasterClient, SimTransport, curveAt, setpointAt, validateProfile, type Profile, type RoastLog, type Status } from '../src';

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
