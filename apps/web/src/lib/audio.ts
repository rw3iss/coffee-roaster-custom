// Browser-side clip conversion: any audio file the browser can decode -> 16 kHz mono 16-bit WAV (sound.put format).
import { CLIP_MAX_BYTES, CLIP_RATE, encodeWav } from '@roaster/sdk';

export const CLIP_MAX_SEC = Math.floor((CLIP_MAX_BYTES - 44) / 2 / CLIP_RATE);

export interface ConvertedClip {
  wav: ArrayBuffer;
  seconds: number;
  trimmed: boolean;  // longer than CLIP_MAX_SEC: cut
}

export async function convertClip(file: File): Promise<ConvertedClip> {
  const ctx = new AudioContext();
  let decoded: AudioBuffer;
  try {
    decoded = await ctx.decodeAudioData(await file.arrayBuffer());
  } finally {
    void ctx.close();
  }
  const seconds = Math.min(decoded.duration, CLIP_MAX_SEC);
  const length = Math.max(1, Math.floor(seconds * CLIP_RATE));
  // OfflineAudioContext with 1 channel down-mixes and resamples.
  const off = new OfflineAudioContext(1, length, CLIP_RATE);
  const src = off.createBufferSource();
  src.buffer = decoded;
  src.connect(off.destination);
  src.start();
  const rendered = await off.startRendering();
  return { wav: encodeWav(rendered.getChannelData(0), CLIP_RATE), seconds, trimmed: decoded.duration > CLIP_MAX_SEC };
}
