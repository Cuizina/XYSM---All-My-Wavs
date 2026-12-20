"use client";

import { useEffect, useRef, useState } from "react";

function fmt(s) {
  if (!isFinite(s)) return "0:00";
  const m = Math.floor(s / 60);
  return `${m}:${String(Math.floor(s % 60)).padStart(2, "0")}`;
}

export default function Player({ title, src, onNext, onPrev }) {
  const audio = useRef(null);
  const [playing, setPlaying] = useState(false);
  const [time, setTime] = useState(0);
  const [duration, setDuration] = useState(0);

  useEffect(() => {
    const a = audio.current;
    if (!a) return;
    if (src) { a.src = src; a.play().catch(() => {}); }
    else { a.pause(); a.removeAttribute("src"); a.load(); setTime(0); setDuration(0); }
  }, [src]);

  const toggle = () => {
    const a = audio.current;
    if (!a || !src) return;
    a.paused ? a.play() : a.pause();
  };
  const restart = () => {
    const a = audio.current;
    if (!a || !src) return;
    a.currentTime = 0;
  };

  return (
    <footer className="player">
      <audio
        ref={audio}
        onPlay={() => setPlaying(true)}
        onPause={() => setPlaying(false)}
        onTimeUpdate={(e) => setTime(e.currentTarget.currentTime)}
        onLoadedMetadata={(e) => setDuration(e.currentTarget.duration)}
        onEnded={onNext}
      />
      <div className="now">{title || "Pick a demo"}</div>
      <div className="controls">
        <button onClick={restart} title="Back to start" aria-label="Back to start" disabled={!src}>⏮</button>
        <button onClick={onPrev} title="Previous" aria-label="Previous demo" disabled={!src}>⏪</button>
        <button className="play" onClick={toggle} title={playing ? "Pause" : "Play"}
          aria-label={playing ? "Pause" : "Play"} disabled={!src}>{playing ? "❚❚" : "▶"}</button>
        <button onClick={onNext} title="Skip" aria-label="Skip to next demo" disabled={!src}>⏩</button>
      </div>
      <div className="progress">
        <span>{fmt(time)}</span>
        <input type="range" min="0" max={duration || 0} step="0.1" value={time} disabled={!src}
          onChange={(e) => { if (audio.current) audio.current.currentTime = Number(e.target.value); }} />
        <span>{fmt(duration)}</span>
      </div>
    </footer>
  );
}
