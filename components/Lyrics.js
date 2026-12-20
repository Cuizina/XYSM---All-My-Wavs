"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { supabase } from "@/lib/supabase";

const SETUP_HINT = "To use Lyrics, run supabase/add-lyrics.sql in Supabase first (see README).";

function friendly(error) {
  const msg = error?.message || String(error);
  return /lyrics/.test(msg) && /(does not exist|schema cache|not find)/i.test(msg) ? SETUP_HINT : msg;
}

const byRecent = (list) => [...list].sort((a, b) => (b.updated_at || "").localeCompare(a.updated_at || ""));

// The list of lyrics folders, or the editor for one of them.
export default function Lyrics({ openId, onOpen, onBack }) {
  const [items, setItems] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState("");
  const [editingId, setEditingId] = useState(null);
  const [draft, setDraft] = useState("");
  const editingRef = useRef(null);
  const [creating, setCreating] = useState(false);
  const [freshId, setFreshId] = useState(null); // just created: focus its name in the editor

  const load = useCallback(async () => {
    const { data, error } = await supabase
      .from("lyrics")
      .select("id, title, body, updated_at")
      .order("updated_at", { ascending: false });
    setLoading(false);
    if (error) { setError(friendly(error)); return; }
    setItems(data);
  }, []);

  useEffect(() => { load(); }, [load]);

  async function create() {
    setCreating(true);
    setError("");
    const { data, error } = await supabase.from("lyrics").insert({ title: "Untitled" }).select().single();
    setCreating(false);
    if (error) { setError(friendly(error)); return; }
    setItems((l) => [data, ...l]);
    setFreshId(data.id);
    onOpen(data.id);
  }

  function startRename(item) {
    editingRef.current = item.id;
    setEditingId(item.id);
    setDraft(item.title);
  }

  async function saveRename(item) {
    if (editingRef.current !== item.id) return;
    editingRef.current = null;
    setEditingId(null);
    const title = draft.trim();
    if (!title || title === item.title) return;
    setItems((l) => l.map((x) => (x.id === item.id ? { ...x, title } : x)));
    const { error } = await supabase.from("lyrics").update({ title }).eq("id", item.id);
    if (error) {
      setError(friendly(error));
      setItems((l) => l.map((x) => (x.id === item.id ? { ...x, title: item.title } : x)));
    }
  }

  async function remove(item) {
    if (!window.confirm(`Delete "${item.title}"?`)) return;
    const { error } = await supabase.from("lyrics").delete().eq("id", item.id);
    if (error) { setError(friendly(error)); return; }
    setItems((l) => l.filter((x) => x.id !== item.id));
  }

  // The editor reports each save so the list is up to date when you go back.
  const onSaved = useCallback((id, fields) => {
    setItems((l) => byRecent(l.map((x) => (x.id === id ? { ...x, ...fields } : x))));
  }, []);

  const current = openId ? items.find((x) => x.id === openId) : null;

  if (openId) {
    if (loading) return <p className="empty">Loading…</p>;
    if (!current) {
      return (
        <div className="lyrics-editor">
          <button className="back" onClick={onBack}>← All lyrics</button>
          <p className="empty">{error || "This lyrics folder no longer exists."}</p>
        </div>
      );
    }
    return (
      <Editor key={current.id} item={current} focusTitle={freshId === current.id}
        onSaved={onSaved} onBack={onBack} />
    );
  }

  return (
    <div className="lyrics">
      <div className="lyrics-head">
        <span className="section-name">Lyrics</span>
        <button className="upload" onClick={create} disabled={creating}>+ New</button>
      </div>

      {error && <p className="error banner" onClick={() => setError("")}>{error}</p>}
      {loading && <p className="empty">Loading…</p>}
      {!loading && items.length === 0 && !error && <p className="empty">No lyrics yet. Hit New.</p>}

      <ul className="folders">
        {items.map((item) => (
          <li key={item.id}>
            {editingId === item.id ? (
              <input
                className="rename"
                value={draft}
                autoFocus
                onFocus={(e) => e.target.select()}
                onChange={(e) => setDraft(e.target.value)}
                onKeyDown={(e) => {
                  if (e.key === "Enter") saveRename(item);
                  if (e.key === "Escape") { editingRef.current = null; setEditingId(null); }
                }}
                onBlur={() => saveRename(item)}
                aria-label="New name"
              />
            ) : (
              <button className="title" onClick={() => onOpen(item.id)}>{item.title}</button>
            )}
            <button className="icon" title="Rename" aria-label={`Rename ${item.title}`} onClick={() => startRename(item)}>
              <svg viewBox="0 0 24 24" width="18" height="18" aria-hidden="true">
                <path fill="currentColor" d="M3 17.25V21h3.75L17.8 9.94l-3.75-3.75L3 17.25zM20.7 7.04a1 1 0 0 0 0-1.41l-2.34-2.34a1 1 0 0 0-1.41 0l-1.83 1.83 3.75 3.75 1.83-1.83z" />
              </svg>
            </button>
            <button className="icon trash" title="Delete" aria-label={`Delete ${item.title}`} onClick={() => remove(item)}>
              <svg viewBox="0 0 24 24" width="18" height="18" aria-hidden="true">
                <path fill="currentColor" d="M9 3h6l1 2h4v2H4V5h4l1-2zm-3 6h12l-1 12H7L6 9zm4 2v8h2v-8h-2zm4 0v8h2v-8h-2z" />
              </svg>
            </button>
          </li>
        ))}
      </ul>
    </div>
  );
}

// Plain text only. Saves by itself a moment after you stop typing, and again when you leave.
function Editor({ item, focusTitle, onSaved, onBack }) {
  const [title, setTitle] = useState(item.title);
  const [body, setBody] = useState(item.body || "");
  const [status, setStatus] = useState("Saved");
  const pending = useRef(null); // fields not saved yet
  const timer = useRef(null);
  const area = useRef(null);

  const flush = useCallback(async () => {
    clearTimeout(timer.current);
    const fields = pending.current;
    if (!fields) return;
    pending.current = null;
    const changes = { ...fields, updated_at: new Date().toISOString() };
    onSaved(item.id, changes);
    setStatus("Saving…");
    const { error } = await supabase.from("lyrics").update(changes).eq("id", item.id);
    if (error) {
      pending.current = { ...fields, ...pending.current }; // try again with the next change
      setStatus(`Not saved: ${friendly(error)}`);
    } else if (!pending.current) {
      setStatus("Saved");
    }
  }, [item.id, onSaved]);

  function change(fields) {
    pending.current = { ...pending.current, ...fields };
    setStatus("Editing…");
    clearTimeout(timer.current);
    timer.current = setTimeout(flush, 700);
  }

  // Save on leaving the page or closing the tab.
  useEffect(() => {
    const onHide = () => flush();
    window.addEventListener("pagehide", onHide);
    document.addEventListener("visibilitychange", onHide);
    return () => {
      window.removeEventListener("pagehide", onHide);
      document.removeEventListener("visibilitychange", onHide);
      flush();
    };
  }, [flush]);

  // Grow the writing area with the text so the whole page scrolls, not a little box.
  useEffect(() => {
    const a = area.current;
    if (!a) return;
    a.style.height = "auto";
    a.style.height = `${a.scrollHeight}px`;
  }, [body]);

  function back() {
    flush();
    onBack();
  }

  return (
    <div className="lyrics-editor">
      <div className="editor-bar">
        <button className="back" onClick={back}>← All lyrics</button>
        <span className="status">{status}</span>
      </div>
      <input
        className="lyrics-title"
        value={title}
        autoFocus={focusTitle}
        onFocus={(e) => focusTitle && e.target.select()}
        onChange={(e) => { setTitle(e.target.value); if (e.target.value.trim()) change({ title: e.target.value.trim() }); }}
        onKeyDown={(e) => { if (e.key === "Enter") { e.preventDefault(); area.current?.focus(); } }}
        placeholder="Name"
        aria-label="Name"
      />
      <textarea
        ref={area}
        className="lyrics-body"
        value={body}
        onChange={(e) => { setBody(e.target.value); change({ body: e.target.value }); }}
        placeholder="Start writing…"
        spellCheck
        aria-label="Lyrics"
      />
    </div>
  );
}
