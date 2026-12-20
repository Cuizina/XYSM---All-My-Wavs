// Converts a WAV file to a 320 kbps MP3 in the browser, before upload.
const KBPS = 320;
const MP3_RATES = [32000, 44100, 48000];

function wavSampleRate(bytes) {
  const v = new DataView(bytes);
  // Walk the RIFF chunks to find "fmt ".
  let off = 12;
  while (off + 8 <= v.byteLength) {
    const id = String.fromCharCode(v.getUint8(off), v.getUint8(off + 1), v.getUint8(off + 2), v.getUint8(off + 3));
    const size = v.getUint32(off + 4, true);
    if (id === "fmt ") return v.getUint32(off + 12, true);
    off += 8 + size + (size % 2);
  }
  return 44100;
}

export async function wavToMp3(file, onProgress) {
  const bytes = await file.arrayBuffer();
  const srcRate = wavSampleRate(bytes);
  const rate = MP3_RATES.includes(srcRate) ? srcRate : 44100;
  // An OfflineAudioContext decodes at its own sample rate.
  const ctx = new OfflineAudioContext(2, 1, rate);
  let audio;
  try {
    audio = await ctx.decodeAudioData(bytes);
  } catch {
    throw new Error("Couldn't read this WAV file.");
  }
  const channels = [audio.getChannelData(0)];
  if (audio.numberOfChannels > 1) channels.push(audio.getChannelData(1));

  return new Promise((resolve, reject) => {
    const worker = new Worker(new URL("./mp3.worker.js", import.meta.url), { type: "module" });
    worker.onmessage = (e) => {
      if (e.data.progress !== undefined) onProgress?.(e.data.progress);
      if (e.data.blob) {
        worker.terminate();
        const name = file.name.replace(/\.wav$/i, ".mp3");
        resolve(new File([e.data.blob], name, { type: "audio/mpeg" }));
      }
    };
    worker.onerror = (e) => { worker.terminate(); reject(new Error(e.message || "MP3 conversion failed.")); };
    worker.postMessage({ channels, sampleRate: rate, kbps: KBPS });
  });
}
