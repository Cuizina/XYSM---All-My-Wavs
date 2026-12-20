"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { supabase, BUCKET } from "@/lib/supabase";
import { uploadResumable } from "@/lib/upload";
import { wavToMp3 } from "@/lib/convert";
import Player from "@/components/Player";
import {
  DndContext, closestCenter, MouseSensor, TouchSensor, useSensor, useSensors,
} from "@dnd-kit/core";
import {
  SortableContext, arrayMove, useSortable, verticalListSortingStrategy,
} from "@dnd-kit/sortable";
import { restrictToVerticalAxis, restrictToParentElement } from "@dnd-kit/modifiers";
import { CSS } from "@dnd-kit/utilities";

function titleFromFile(name) {
  return name.replace(/\.(mp3|wav)$/i, "");
}

// Position for a song dropped between two neighbours (either may be missing).
function between(prev, next) {
  if (prev == null && next == null) return 0;
  if (prev == null) return next - 1;
  if (next == null) return prev + 1;
  return (prev + next) / 2;
}

function SortableRow({ id, disabled, className, children }) {
  const { listeners, setNodeRef, transform, transition, isDragging } =
    useSortable({ id, disabled });
  const style = { transform: CSS.Transform.toString(transform), transition };
  return (
    <li ref={setNodeRef} style={style}
      className={[className, isDragging && "dragging"].filter(Boolean).join(" ")}
      {...listeners}>
      {children}
    </li>
  );
}

export default function Library({ user }) {
  const [demos, setDemos] = useState([]);
  const [loading, setLoading] = useState(true);
  const [uploading, setUploading] = useState("");
  const [error, setError] = useState("");
  const [current, setCurrent] = useState(null); // index into demos
  const [src, setSrc] = useState(null);
  const [editingId, setEditingId] = useState(null);
  const [draft, setDraft] = useState("");
  const editingRef = useRef(null); // guards against blur firing after Enter/Esc
  const fileInput = useRef(null);
  const justDragged = useRef(false); // stops the click at the end of a drag from playing the song
  const [canReorder, setCanReorder] = useState(true);

  const sensors = useSensors(
    useSensor(MouseSensor, { activationConstraint: { distance: 6 } }),
    useSensor(TouchSensor, { activationConstraint: { delay: 250, tolerance: 8 } }),
  );

  const load = useCallback(async () => {
    let { data, error } = await supabase
      .from("demos")
      .select("id, title, path, created_at, position")
      .order("position", { ascending: true, nullsFirst: true })
      .order("created_at", { ascending: false });
    if (error && /position/.test(error.message)) {
      // The order column has not been added in Supabase yet (supabase/add-order.sql).
      setCanReorder(false);
      ({ data, error } = await supabase
        .from("demos")
        .select("id, title, path, created_at")
        .order("created_at", { ascending: false }));
    }
    setLoading(false);
    if (error) { setError(error.message); return []; }
    setDemos(data);
    return data;
  }, []);

  useEffect(() => { load(); }, [load]);

  async function play(index) {
    if (justDragged.current) return;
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
    // New uploads go to the top of the list.
    let top = demos.reduce((m, d) => (d.position != null && d.position < m ? d.position : m), 1);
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
      const row = { user_id: user.id, title: titleFromFile(file.name), path };
      if (canReorder) row.position = --top;
      const ins = await supabase.from("demos").insert(row);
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

  function startRename(demo) {
    editingRef.current = demo.id;
    setEditingId(demo.id);
    setDraft(demo.title);
  }

  async function saveRename(demo) {
    if (editingRef.current !== demo.id) return;
    editingRef.current = null;
    setEditingId(null);
    const title = draft.trim();
    if (!title || title === demo.title) return;
    setDemos((d) => d.map((x) => (x.id === demo.id ? { ...x, title } : x)));
    const { error } = await supabase.from("demos").update({ title }).eq("id", demo.id);
    if (error) {
      setError(error.message);
      setDemos((d) => d.map((x) => (x.id === demo.id ? { ...x, title: demo.title } : x)));
    }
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

  async function onDragEnd({ active, over }) {
    justDragged.current = true;
    setTimeout(() => { justDragged.current = false; }, 0);
    if (!over || active.id === over.id) return;
    if (!canReorder) {
      setError("To save your own order, run supabase/add-order.sql in Supabase first (see README).");
      return;
    }
    const before = demos;
    const from = demos.findIndex((d) => d.id === active.id);
    const to = demos.findIndex((d) => d.id === over.id);
    const next = arrayMove(demos, from, to);
    const prev = next[to - 1]?.position;
    const after = next[to + 1]?.position;

    let updates;
    const pos = between(prev, after);
    const roomy = next.every((d, i) => i === to || d.position != null) &&
      (prev == null || pos !== prev) && (after == null || pos !== after);
    if (roomy) {
      next[to] = { ...next[to], position: pos };
      updates = [next[to]];
    } else {
      // No room left between neighbours (or old rows without a position): renumber everything.
      for (let i = 0; i < next.length; i++) next[i] = { ...next[i], position: i + 1 };
      updates = next;
    }

    const playingId = current !== null ? demos[current]?.id : null;
    setDemos(next);
    if (playingId) setCurrent(next.findIndex((d) => d.id === playingId));

    const results = await Promise.all(updates.map((d) =>
      supabase.from("demos").update({ position: d.position }).eq("id", d.id)));
    const failed = results.find((r) => r.error);
    if (failed) {
      setError(`Could not save the new order: ${failed.error.message}`);
      setDemos(before);
      if (playingId) setCurrent(before.findIndex((d) => d.id === playingId));
    }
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

      <DndContext sensors={sensors} collisionDetection={closestCenter}
        modifiers={[restrictToVerticalAxis, restrictToParentElement]} onDragEnd={onDragEnd}
        onDragCancel={() => { justDragged.current = false; }}>
      <SortableContext items={demos.map((d) => d.id)} strategy={verticalListSortingStrategy}>
      <ul className="list">
        {loading && <li className="empty">Loading…</li>}
        {!loading && demos.length === 0 && <li className="empty">No demos yet. Hit Upload.</li>}
        {demos.map((demo, i) => (
          <SortableRow key={demo.id} id={demo.id} disabled={editingId !== null}
            className={playing?.id === demo.id ? "active" : ""}>
            {editingId === demo.id ? (
              <input
                className="rename"
                value={draft}
                autoFocus
                onFocus={(e) => e.target.select()}
                onChange={(e) => setDraft(e.target.value)}
                onKeyDown={(e) => {
                  if (e.key === "Enter") saveRename(demo);
                  if (e.key === "Escape") { editingRef.current = null; setEditingId(null); }
                }}
                onBlur={() => saveRename(demo)}
                aria-label="New title"
              />
            ) : (
              <button className="title" onClick={() => play(i)}>{demo.title}</button>
            )}
            <button className="icon" title="Rename" aria-label={`Rename ${demo.title}`} onClick={() => startRename(demo)}>
              <svg viewBox="0 0 24 24" width="18" height="18" aria-hidden="true">
                <path fill="currentColor" d="M3 17.25V21h3.75L17.8 9.94l-3.75-3.75L3 17.25zM20.7 7.04a1 1 0 0 0 0-1.41l-2.34-2.34a1 1 0 0 0-1.41 0l-1.83 1.83 3.75 3.75 1.83-1.83z" />
              </svg>
            </button>
            <button className="icon trash" title="Delete" aria-label={`Delete ${demo.title}`} onClick={() => remove(demo)}>
              <svg viewBox="0 0 24 24" width="18" height="18" aria-hidden="true">
                <path fill="currentColor" d="M9 3h6l1 2h4v2H4V5h4l1-2zm-3 6h12l-1 12H7L6 9zm4 2v8h2v-8h-2zm4 0v8h2v-8h-2z" />
              </svg>
            </button>
          </SortableRow>
        ))}
      </ul>
      </SortableContext>
      </DndContext>

      <Player
        title={playing?.title}
        src={src}
        onNext={() => demos.length && play(((current ?? -1) + 1) % demos.length)}
        onPrev={() => demos.length && play(((current ?? 0) - 1 + demos.length) % demos.length)}
      />
    </div>
  );
}
