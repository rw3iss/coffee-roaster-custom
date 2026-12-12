import { describe, expect, it } from 'vitest';
import { RoasterClient, SimTransport, curveAt, setpointAt, validateProfile, type Profile } from '../src';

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
