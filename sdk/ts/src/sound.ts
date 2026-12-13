// Sound clips: WAV encoding (16-bit PCM mono) and the chunked upload format of sound.put.

export const CLIP_MAX_BYTES = 256 * 1024;
export const CLIP_CHUNK_BYTES = 2048;
export const CLIP_RATE = 16000;

/** 16-bit PCM mono WAV from samples in -1..1. */
export function encodeWav(samples: Float32Array, sampleRate = CLIP_RATE): ArrayBuffer {
  const buf = new ArrayBuffer(44 + samples.length * 2);
  const v = new DataView(buf);
  const str = (at: number, s: string) => [...s].forEach((c, i) => v.setUint8(at + i, c.charCodeAt(0)));
  str(0, 'RIFF');
  v.setUint32(4, 36 + samples.length * 2, true);
  str(8, 'WAVE');
  str(12, 'fmt ');
  v.setUint32(16, 16, true);
  v.setUint16(20, 1, true);  // PCM
  v.setUint16(22, 1, true);  // mono
  v.setUint32(24, sampleRate, true);
  v.setUint32(28, sampleRate * 2, true);
  v.setUint16(32, 2, true);
  v.setUint16(34, 16, true);
  str(36, 'data');
  v.setUint32(40, samples.length * 2, true);
  for (let i = 0; i < samples.length; i++) {
    const x = Math.max(-1, Math.min(1, samples[i]));
    v.setInt16(44 + i * 2, x < 0 ? x * 0x8000 : x * 0x7fff, true);
  }
  return buf;
}

/** The header check the firmware runs on upload: '' when fine, else the reason. */
export function checkWav(data: ArrayBuffer): string {
  const v = new DataView(data);
  const tag = (at: number) => String.fromCharCode(...new Uint8Array(data, at, 4));
  if (data.byteLength < 12 || tag(0) !== 'RIFF' || tag(8) !== 'WAVE') return 'not a WAV file';
  if (data.byteLength > CLIP_MAX_BYTES) return 'clip too large (max 256 KB)';
  let fmt = false;
  for (let at = 12; at + 8 <= data.byteLength; ) {
    const size = v.getUint32(at + 4, true);
    if (tag(at) === 'fmt ') {
      if (at + 24 > data.byteLength) break;
      if (v.getUint16(at + 8, true) !== 1 || v.getUint16(at + 10, true) !== 1 || v.getUint16(at + 22, true) !== 16)
        return 'WAV must be PCM 16-bit mono';
      const rate = v.getUint32(at + 12, true);
      if (rate < 8000 || rate > 22050) return 'WAV sample rate must be 8000..22050 Hz';
      fmt = true;
    } else if (tag(at) === 'data') return fmt ? '' : 'WAV has no fmt chunk';
    at += 8 + size + (size & 1);
  }
  return fmt ? 'WAV has no data chunk' : 'WAV has no fmt chunk';
}

export function toBase64(bytes: Uint8Array): string {
  let s = '';
  for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]);
  return btoa(s);
}

export function fromBase64(b64: string): Uint8Array {
  const s = atob(b64);
  const out = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
  return out;
}
