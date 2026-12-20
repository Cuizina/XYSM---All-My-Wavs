"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { supabase, BUCKET } from "@/lib/supabase";
import { uploadResumable } from "@/lib/upload";
import { wavToMp3 } from "@/lib/convert";
import Player from "@/components/Player";
import Lyrics from "@/components/Lyrics";
import {
  DndContext, DragOverlay, closestCenter, MouseSensor, TouchSensor, useDroppable, useSensor, useSensors,
} from "@dnd-kit/core";
import {
  SortableContext, arrayMove, useSortable, verticalListSortingStrategy,
} from "@dnd-kit/sortable";
import { restrictToVerticalAxis } from "@dnd-kit/modifiers";
import { CSS } from "@dnd-kit/utilities";

const SECTIONS = [
  { id: "v1", name: "V1" },
  { id: "v2", name: "V2" },
];

function titleFromFile(name) {
  return name.replace(/\.(mp3|wav)$/i, "");
}

const sectionOf = (d) => d.section || "v1";

// Where you are lives in the address (#demos, #lyrics, #lyrics/<id>), so the
// phone's back gesture and a refresh keep you in the same place.
function readHash() {
  const [tab, id] = window.location.hash.replace(/^#\/?/, "").split("/");
  return tab === "lyrics" ? { tab: "lyrics", lyricId: id || null } : { tab: "demos", lyricId: null };
}

function useRoute() {
  const [route, setRoute] = useState({ tab: "demos", lyricId: null });
  useEffect(() => {
    const sync = () => setRoute(readHash());
    sync();
    window.addEventListener("hashchange", sync);
    return () => window.removeEventListener("hashchange", sync);
  }, []);
  return route;
}

const go = (hash) => { if (window.location.hash !== hash) window.location.hash = hash; };

// Position for a song dropped between two neighbours (either may be missing).
function between(prev, next) {
  if (prev == null && next == null) return 0;
  if (prev == null) return next - 1;
  if (next == null) return prev + 1;
  return (prev + next) / 2;
}

function byPosition(list) {
  return [...list].sort((a, b) => (a.position ?? -Infinity) - (b.position ?? -Infinity));
}

function topPosition(list) {
  return list.reduce((m, d) => (d.position != null && d.position < m ? d.position : m), 1);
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

// A section header is also a drop target: drop a song on it to put it at the top of that section.
function SectionHead({ section, children }) {
  const { setNodeRef } = useDroppable({ id: `section:${section}` });
  return <div ref={setNodeRef} className="section-head">{children}</div>;
}

export default function Library({ user }) {
  const { tab, lyricId } = useRoute();
  const openedFromList = useRef(false);
  const [demos, setDemos] = useState([]);
  const [loading, setLoading] = useState(true);
  const [uploading, setUploading] = useState(null); // { section, text }
  const [error, setError] = useState("");
  const [currentId, setCurrentId] = useState(null);
  const [src, setSrc] = useState(null);
  const [open, setOpen] = useState({ v1: false, v2: false }); // both closed when the app opens
  const [editingId, setEditingId] = useState(null);
  const [draft, setDraft] = useState("");
  const editingRef = useRef(null); // guards against blur firing after Enter/Esc
  const fileInput = useRef(null);
  const uploadSection = useRef("v1");
  const justDragged = useRef(false); // stops the click at the end of a drag from playing the song
  const [canReorder, setCanReorder] = useState(true);
  const [hasSections, setHasSections] = useState(true);
  const [dropTarget, setDropTarget] = useState(null); // section highlighted while dragging into it
  const [draggingId, setDraggingId] = useState(null);

  const sensors = useSensors(
    useSensor(MouseSensor, { activationConstraint: { distance: 6 } }),
    useSensor(TouchSensor, { activationConstraint: { delay: 250, tolerance: 8 } }),
  );

  const load = useCallback(async () => {
    const query = (cols, ordered) => {
      let q = supabase.from("demos").select(cols);
      if (ordered) q = q.order("position", { ascending: true, nullsFirst: true });
      return q.order("created_at", { ascending: false });
    };
    // Fall back gracefully if the newer columns have not been added in Supabase yet.
    let { data, error } = await query("id, title, path, created_at, position, section", true);
    if (error && /section/.test(error.message)) {
      setHasSections(false);
      ({ data, error } = await query("id, title, path, created_at, position", true));
    }
    if (error && /position/.test(error.message)) {
      setHasSections(false);
      setCanReorder(false);
      ({ data, error } = await query("id, title, path, created_at", false));
    }
    setLoading(false);
    if (error) { setError(error.message); return []; }
    setDemos(data);
    return data;
  }, []);

  useEffect(() => { load(); }, [load]);

  const listFor = (section) => demos.filter((d) => sectionOf(d) === section);

  async function play(demo) {
    if (justDragged.current || !demo) return;
    const { data, error } = await supabase.storage
      .from(BUCKET)
      .createSignedUrl(demo.path, 60 * 60 * 6);
    if (error) { setError(error.message); return; }
    setCurrentId(demo.id);
    setSrc(data.signedUrl);
  }

  // Skip and previous stay inside the section of the song that is playing.
  function step(delta) {
    const playing = demos.find((d) => d.id === currentId);
    if (!playing) return;
    const list = listFor(sectionOf(playing));
    const i = list.findIndex((d) => d.id === currentId);
    play(list[(i + delta + list.length) % list.length]);
  }

  function startUpload(section) {
    uploadSection.current = section;
    setOpen((o) => ({ ...o, [section]: true }));
    fileInput.current?.click();
  }

  async function onFiles(e) {
    const files = Array.from(e.target.files || []);
    e.target.value = "";
    setError("");
    const section = uploadSection.current;
    const show = (text) => setUploading({ section, text });
    // New uploads go to the top of their section.
    let top = topPosition(listFor(section));
    for (let file of files) {
      if (!/\.(mp3|wav)$/i.test(file.name)) {
        setError(`${file.name} is not an MP3 or WAV.`);
        continue;
      }
      show(file.name);
      if (/\.wav$/i.test(file.name)) {
        const original = file.name;
        try {
          file = await wavToMp3(file, (pct) => show(`${original}: converting ${pct}%`));
        } catch (err) {
          setError(`${original}: ${err.message || err}`);
          continue;
        }
      }
      const path = `${user.id}/${crypto.randomUUID()}-${file.name.replace(/[^\w.\-]+/g, "_")}`;
      try {
        await uploadResumable(file, path, (pct) => show(`${file.name}: uploading ${pct}%`));
      } catch (err) {
        setError(`${file.name}: ${err.message || err}`);
        continue;
      }
      const row = { user_id: user.id, title: titleFromFile(file.name), path };
      if (canReorder) row.position = --top;
      if (hasSections) row.section = section;
      const ins = await supabase.from("demos").insert(row);
      if (ins.error) {
        await supabase.storage.from(BUCKET).remove([path]);
        setError(`${file.name}: ${ins.error.message}`);
      }
    }
    setUploading(null);
    await load();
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
    const { error } = await supabase.from("demos").delete().eq("id", demo.id);
    if (error) { setError(error.message); return; }
    await supabase.storage.from(BUCKET).remove([demo.path]);
    setDemos((d) => d.filter((x) => x.id !== demo.id));
    if (currentId === demo.id) { setCurrentId(null); setSrc(null); }
  }

  async function move(demo, to) {
    if (!hasSections) {
      setError("To use V1 and V2, run supabase/add-sections.sql in Supabase first (see README).");
      return;
    }
    const before = demos;
    const changes = { section: to };
    if (canReorder) changes.position = topPosition(listFor(to)) - 1;
    setDemos(byPosition(demos.map((d) => (d.id === demo.id ? { ...d, ...changes } : d))));
    const { error } = await supabase.from("demos").update(changes).eq("id", demo.id);
    if (error) { setError(`Could not move "${demo.title}": ${error.message}`); setDemos(before); }
  }

  // Which section, and which song in it, the pointer is over while dragging.
  function dropSpot(over) {
    if (!over) return null;
    const id = String(over.id);
    if (id.startsWith("section:")) return { section: id.slice(8), demo: null };
    const demo = demos.find((d) => d.id === id);
    return demo ? { section: sectionOf(demo), demo } : null;
  }

  function onDragOver({ active, over }) {
    const spot = dropSpot(over);
    const from = demos.find((d) => d.id === active.id);
    setDropTarget(spot && from && spot.section !== sectionOf(from) ? spot.section : null);
  }

  async function onDragEnd({ active, over }) {
    justDragged.current = true;
    setTimeout(() => { justDragged.current = false; }, 0);
    setDropTarget(null);
    setDraggingId(null);
    const spot = dropSpot(over);
    const dragged = demos.find((d) => d.id === active.id);
    if (!spot || !dragged || active.id === over.id) return;
    if (!canReorder) {
      setError("To save your own order, run supabase/add-order.sql in Supabase first (see README).");
      return;
    }
    const before = demos;
    const section = spot.section;
    const moving = section !== sectionOf(dragged);
    if (moving && !hasSections) {
      setError("To use V1 and V2, run supabase/add-sections.sql in Supabase first (see README).");
      return;
    }

    // The target section's songs in their new order, with the dragged song placed.
    const others = listFor(section).filter((d) => d.id !== dragged.id);
    let next;
    if (!spot.demo) {
      next = [dragged, ...others]; // dropped on the header: top of the section
    } else if (!moving) {
      const list = listFor(section);
      next = arrayMove(list, list.findIndex((d) => d.id === dragged.id), list.findIndex((d) => d.id === spot.demo.id));
    } else {
      const at = others.findIndex((d) => d.id === spot.demo.id);
      next = [...others.slice(0, at), dragged, ...others.slice(at)]; // just above the song it was dropped on
    }
    const to = next.findIndex((d) => d.id === dragged.id);
    const prev = next[to - 1]?.position;
    const after = next[to + 1]?.position;

    const pos = between(prev, after);
    const roomy = next.every((d, i) => i === to || d.position != null) &&
      (prev == null || pos !== prev) && (after == null || pos !== after);
    let updates;
    if (roomy) {
      updates = [{ ...dragged, position: pos }];
    } else {
      // No room left between neighbours (or old rows without a position): renumber this section.
      updates = next.map((d, i) => ({ ...d, position: i + 1 }));
    }
    const changed = new Map(updates.map((d) => [d.id, d.position]));
    setDemos(byPosition(demos.map((d) => {
      const c = changed.has(d.id) ? { ...d, position: changed.get(d.id) } : d;
      return moving && d.id === dragged.id ? { ...c, section } : c;
    })));
    if (moving) setOpen((o) => ({ ...o, [section]: true }));

    const results = await Promise.all(updates.map((d) => {
      const fields = { position: d.position };
      if (moving && d.id === dragged.id) fields.section = section;
      return supabase.from("demos").update(fields).eq("id", d.id);
    }));
    const failed = results.find((r) => r.error);
    if (failed) {
      setError(`Could not save: ${failed.error.message}`);
      setDemos(before);
    }
  }

  const playing = demos.find((d) => d.id === currentId) || null;

  return (
    <div className="app">
      <header>
        <h1>All My Wavs</h1>
        <nav className="tabs">
          <button className={`tab${tab === "demos" ? " on" : ""}`} onClick={() => go("#demos")}>Demos</button>
          <button className={`tab${tab === "lyrics" ? " on" : ""}`} onClick={() => go("#lyrics")}>Lyrics</button>
        </nav>
        <div className="actions">
          <button className="link" onClick={() => supabase.auth.signOut()}>Log out</button>
          <input ref={fileInput} type="file" accept=".mp3,.wav,audio/mpeg,audio/wav,audio/x-wav"
            multiple hidden onChange={onFiles} />
        </div>
      </header>

      {tab === "lyrics" && (
        <Lyrics openId={lyricId}
          onOpen={(id) => { openedFromList.current = true; go(`#lyrics/${id}`); }}
          onBack={() => {
            // Step back in history when we came from the list, so the phone's back gesture doesn't reopen the song.
            if (openedFromList.current) { openedFromList.current = false; window.history.back(); }
            else go("#lyrics");
          }} />
      )}

      {tab === "demos" && error && <p className="error banner" onClick={() => setError("")}>{error}</p>}
      {tab === "demos" && loading && <p className="empty">Loading…</p>}

      {tab === "demos" && !loading && (
      <DndContext sensors={sensors} collisionDetection={closestCenter}
        modifiers={[restrictToVerticalAxis]}
        onDragStart={({ active }) => setDraggingId(active.id)}
        onDragOver={onDragOver} onDragEnd={onDragEnd}
        onDragCancel={() => { justDragged.current = false; setDropTarget(null); setDraggingId(null); }}>
      {SECTIONS.map((s) => {
        const list = listFor(s.id);
        const other = SECTIONS.find((x) => x.id !== s.id);
        const isOpen = open[s.id];
        return (
          <section key={s.id}
            className={`section${isOpen ? " open" : ""}${dropTarget === s.id ? " drop-target" : ""}`}>
            <SectionHead section={s.id}>
              <button className="section-toggle" aria-expanded={isOpen}
                onClick={() => setOpen((o) => ({ ...o, [s.id]: !o[s.id] }))}>
                <svg className="chevron" viewBox="0 0 24 24" width="18" height="18" aria-hidden="true">
                  <path fill="currentColor" d="M9 6l6 6-6 6z" />
                </svg>
                <span className="section-name">{s.name}</span>
              </button>
              <button className="upload" onClick={() => startUpload(s.id)} disabled={!!uploading}
                aria-label={`Upload to ${s.name}`}>
                {uploading?.section === s.id ? uploading.text : "+ Upload"}
              </button>
            </SectionHead>

            {isOpen && (
                <SortableContext items={list.map((d) => d.id)} strategy={verticalListSortingStrategy}>
                  <ul className="list">
                    {list.length === 0 && <li className="empty">No demos in {s.name} yet. Hit Upload.</li>}
                    {list.map((demo) => (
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
                          <button className="title" onClick={() => play(demo)}>{demo.title}</button>
                        )}
                        <button className="icon move" title={`Move to ${other.name}`}
                          aria-label={`Move ${demo.title} to ${other.name}`} onClick={() => move(demo, other.id)}>
                          {other.name}
                          <svg viewBox="0 0 24 24" width="14" height="14" aria-hidden="true">
                            <path fill="currentColor" d={s.id === "v1" ? "M12 4l8 8-8 8-1.4-1.4 5.6-5.6H4v-2h12.2l-5.6-5.6z" : "M12 20l-8-8 8-8 1.4 1.4L7.8 11H20v2H7.8l5.6 5.6z"} />
                          </svg>
                        </button>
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
            )}
          </section>
        );
      })}
      <DragOverlay>
        {draggingId && (
          <div className="drag-ghost">{demos.find((d) => d.id === draggingId)?.title}</div>
        )}
      </DragOverlay>
      </DndContext>
      )}

      <Player
        title={playing?.title}
        src={src}
        onNext={() => step(1)}
        onPrev={() => step(-1)}
      />
    </div>
  );
}
