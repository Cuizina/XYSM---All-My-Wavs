"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { supabase, BUCKET } from "@/lib/supabase";
import { uploadResumable } from "@/lib/upload";
import { wavToMp3 } from "@/lib/convert";
import Player from "@/components/Player";

function titleFromFile(name) {
  return name.replace(/\.(mp3|wav)$/i, "");
}

export default function Library({ user }) {
  const [demos, setDemos] = useState([]);
  const [loading, setLoading] = useState(true);
  const [uploading, setUploading] = useState("");
  const [error, setError] = useState("");
  const [current, setCurrent] = useState(null); // index into demos
  const [src, setSrc] = useState(null);
  const fileInput = useRef(null);

  const load = useCallback(async () => {
    const { data, error } = await supabase
      .from("demos")
      .select("id, title, path, created_at")
      .order("created_at", { ascending: false });
    setLoading(false);
    if (error) { setError(error.message); return []; }
    setDemos(data);
    return data;
  }, []);

  useEffect(() => { load(); }, [load]);

  async function play(index) {
    const demo = demos[index];
    if (!demo) return;
    const { data, error } = await supabase.storage
      .from(BUCKET)
      .createSignedUrl(demo.path, 60 * 60 * 6);
    if (error) { setError(error.message); return; }
    setCurrent(index);
    setSrc(data.signedUrl);
  }

  async function onFiles(e) {
    const files = Array.from(e.target.files || []);
    e.target.value = "";
    setError("");
    for (let file of files) {
      if (!/\.(mp3|wav)$/i.test(file.name)) {
        setError(`${file.name} is not an MP3 or WAV.`);
        continue;
      }
      setUploading(file.name);
      if (/\.wav$/i.test(file.name)) {
        const original = file.name;
        try {
          file = await wavToMp3(file, (pct) => setUploading(`${original}: converting ${pct}%`));
        } catch (err) {
          setError(`${original}: ${err.message || err}`);
          continue;
        }
      }
      const path = `${user.id}/${crypto.randomUUID()}-${file.name.replace(/[^\w.\-]+/g, "_")}`;
      try {
        await uploadResumable(file, path, (pct) => setUploading(`${file.name}: uploading ${pct}%`));
      } catch (err) {
        setError(`${file.name}: ${err.message || err}`);
        continue;
      }
      const ins = await supabase.from("demos").insert({
        user_id: user.id, title: titleFromFile(file.name), path,
      });
      if (ins.error) {
        await supabase.storage.from(BUCKET).remove([path]);
        setError(`${file.name}: ${ins.error.message}`);
      }
    }
    setUploading("");
    const playingId = current !== null ? demos[current]?.id : null;
    const fresh = await load();
    if (playingId) setCurrent(fresh.findIndex((x) => x.id === playingId));
  }

  async function remove(demo) {
    if (!window.confirm(`Delete "${demo.title}"?`)) return;
    const playingId = current !== null ? demos[current]?.id : null;
    const { error } = await supabase.from("demos").delete().eq("id", demo.id);
    if (error) { setError(error.message); return; }
    await supabase.storage.from(BUCKET).remove([demo.path]);
    const next = demos.filter((d) => d.id !== demo.id);
    setDemos(next);
    if (playingId === demo.id) { setCurrent(null); setSrc(null); }
    else if (playingId) setCurrent(next.findIndex((d) => d.id === playingId));
  }

  const playing = current !== null ? demos[current] : null;

  return (
    <div className="app">
      <header>
        <h1>All My Wavs</h1>
        <div className="actions">
          <button className="upload" onClick={() => fileInput.current?.click()} disabled={!!uploading}>
            {uploading || "+ Upload"}
          </button>
          <button className="link" onClick={() => supabase.auth.signOut()}>Log out</button>
          <input ref={fileInput} type="file" accept=".mp3,.wav,audio/mpeg,audio/wav,audio/x-wav"
            multiple hidden onChange={onFiles} />
        </div>
      </header>

      {error && <p className="error banner" onClick={() => setError("")}>{error}</p>}

      <ul className="list">
        {loading && <li className="empty">Loading…</li>}
        {!loading && demos.length === 0 && <li className="empty">No demos yet. Hit Upload.</li>}
        {demos.map((demo, i) => (
          <li key={demo.id} className={playing?.id === demo.id ? "active" : ""}>
            <button className="title" onClick={() => play(i)}>{demo.title}</button>
            <button className="trash" title="Delete" aria-label={`Delete ${demo.title}`} onClick={() => remove(demo)}>
              <svg viewBox="0 0 24 24" width="18" height="18" aria-hidden="true">
                <path fill="currentColor" d="M9 3h6l1 2h4v2H4V5h4l1-2zm-3 6h12l-1 12H7L6 9zm4 2v8h2v-8h-2zm4 0v8h2v-8h-2z" />
              </svg>
            </button>
          </li>
        ))}
      </ul>

      <Player
        title={playing?.title}
        src={src}
        onNext={() => demos.length && play(((current ?? -1) + 1) % demos.length)}
        onPrev={() => demos.length && play(((current ?? 0) - 1 + demos.length) % demos.length)}
      />
    </div>
  );
}
