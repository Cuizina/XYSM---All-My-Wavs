import { Mp3Encoder } from "@breezystack/lamejs";

// Receives float PCM channels, sends back an MP3 Blob.
self.onmessage = (e) => {
  const { channels, sampleRate, kbps } = e.data;
  const left = toInt16(channels[0]);
  const right = channels[1] ? toInt16(channels[1]) : null;
  const encoder = new Mp3Encoder(right ? 2 : 1, sampleRate, kbps);
  const block = 1152 * 20;
  const parts = [];
  let lastPct = -1;
  for (let i = 0; i < left.length; i += block) {
    const l = left.subarray(i, i + block);
    const buf = right ? encoder.encodeBuffer(l, right.subarray(i, i + block)) : encoder.encodeBuffer(l);
    if (buf.length) parts.push(new Uint8Array(buf));
    const pct = Math.floor((i / left.length) * 100);
    if (pct !== lastPct) { lastPct = pct; self.postMessage({ progress: pct }); }
  }
  const end = encoder.flush();
  if (end.length) parts.push(new Uint8Array(end));
  self.postMessage({ blob: new Blob(parts, { type: "audio/mpeg" }) });
};

function toInt16(f32) {
  const out = new Int16Array(f32.length);
  for (let i = 0; i < f32.length; i++) {
    const s = Math.max(-1, Math.min(1, f32[i]));
    out[i] = s < 0 ? s * 0x8000 : s * 0x7fff;
  }
  return out;
}
