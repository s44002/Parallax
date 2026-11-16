import { Check, FolderPlus, Gamepad2, Radar, X } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useEffect, useMemo, useState } from "react";
import { createPortal } from "react-dom";
import { toast } from "sonner";
import { Badge, Button, SectionLabel, cn } from "../components/ui";
import { onParallaxEvent } from "../lib/api";
import { useStore } from "../lib/store";
import type { ScanResult } from "../lib/types";

const SOURCES = ["Steam", "Epic", "GOG", "Xbox", "Ubisoft", "Custom"] as const;

function SourceTile({ name, state }: { name: string; state: "idle" | "active" | "done" }) {
  return (
    <motion.div
      animate={{ scale: state === "active" ? 1.04 : 1 }}
      className={cn(
        "relative flex h-[74px] flex-col justify-between overflow-hidden rounded-2xl border p-3.5 transition-colors duration-500",
        state === "idle" && "border-white/[0.06] bg-white/[0.02]",
        state === "active" && "border-white/25 bg-white/[0.07]",
        state === "done" && "border-emerald-300/20 bg-emerald-400/[0.05]",
      )}
    >
      {state === "active" && <div className="shimmer absolute inset-0" />}
      <div className="relative text-[13px] font-medium text-white/85">{name === "Custom" ? "Your folders" : name}</div>
      <div className="relative flex items-center gap-1.5 text-[11px] text-white/40">
        {state === "done" ? <><Check size={12} className="text-emerald-300" /> Scanned</> : state === "active" ? "Scanning..." : "Ready"}
      </div>
    </motion.div>
  );
}

function RadarPulse() {
  return (
    <div className="relative h-24 w-24">
      {[0, 1, 2].map((i) => (
        <motion.span
          key={i}
          className="absolute inset-0 rounded-full border border-white/30"
          initial={{ scale: 0.3, opacity: 0.8 }}
          animate={{ scale: 1.6, opacity: 0 }}
          transition={{ duration: 2.4, repeat: Infinity, delay: i * 0.8, ease: "easeOut" }}
        />
      ))}
      <div className="absolute inset-0 animate-spin-slow rounded-full" style={{ background: "conic-gradient(from 0deg, transparent 70%, rgba(139,123,255,0.55))" }} />
      <div className="absolute inset-[38%] rounded-full bg-white shadow-[0_0_20px_white]" />
    </div>
  );
}

export function DiscoverView() {
  const { api, boot, upsertGame, navigate } = useStore();
  const [folders, setFolders] = useState<string[]>([]);
  const [scanning, setScanning] = useState(false);
  const [progress, setProgress] = useState("");
  const [visited, setVisited] = useState<string[]>([]);
  const [results, setResults] = useState<ScanResult[] | null>(null);
  const [selected, setSelected] = useState<Set<number>>(new Set());

  useEffect(() => setFolders(boot?.settings.custom_folders ?? []), [boot]);
  useEffect(
    () =>
      onParallaxEvent((e) => {
        if (e.event !== "scan-progress") return;
        setProgress(e.payload);
        const src = SOURCES.find((s) => e.payload.toLowerCase().includes(s === "Custom" ? "custom" : s.toLowerCase()));
        if (src) setVisited((v) => (v.includes(src) ? v : [...v, src]));
      }),
    [],
  );

  const current = visited[visited.length - 1];
  const tileState = (s: string) => (!scanning && results ? "done" : s === current && scanning ? "active" : visited.includes(s) ? "done" : "idle");

  const scan = async () => {
    setScanning(true);
    setResults(null);
    setVisited([]);
    const r = await api!.scan(folders);
    setScanning(false);
    setResults(r);
    setSelected(new Set(r.filter((x) => x.supported && !x.inLibrary && x.anticheat.length === 0).map((x) => x.index)));
  };

  const addFolder = async () => {
    const f = await api!.pick_folder();
    if (f && !folders.includes(f)) {
      const next = [...folders, f];
      setFolders(next);
      api!.save_settings({ custom_folders: next });
    }
  };
  const removeFolder = (f: string) => {
    const next = folders.filter((x) => x !== f);
    setFolders(next);
    api!.save_settings({ custom_folders: next });
  };

  const addSelected = async () => {
    const added = await api!.add_scanned([...selected]);
    added.forEach(upsertGame);
    toast.success(`Added ${added.length} ${added.length === 1 ? "game" : "games"}`, { description: "Artwork is downloading in the background." });
    navigate({ name: "library" });
  };

  const toggle = (i: number) => setSelected((s) => {
    const n = new Set(s);
    if (n.has(i)) n.delete(i);
    else n.add(i);
    return n;
  });
  const fresh = useMemo(() => results?.filter((r) => !r.inLibrary) ?? [], [results]);

  return (
    <div className="mx-auto max-w-[1100px] px-10 pb-32">
      <header className="mb-10 flex items-center justify-between gap-8">
        <div>
          <h1 className="font-display text-[34px] font-semibold tracking-tight">Discover</h1>
          <p className="mt-1 max-w-[520px] text-[13.5px] leading-relaxed text-white/45">
            Parallax reads Steam, Epic, GOG, Xbox and Ubisoft directly. For folders with no launcher, it treats each subfolder as one game and picks the real game file for you.
          </p>
        </div>
        <motion.button
          whileHover={{ scale: 1.03 }}
          whileTap={{ scale: 0.97 }}
          onClick={scan}
          disabled={scanning}
          className="relative grid h-36 w-36 shrink-0 place-items-center rounded-full disabled:cursor-wait"
        >
          <span className="play-ring absolute inset-0 rounded-full opacity-30 blur-2xl" />
          <span className="glass absolute inset-2 rounded-full" />
          {scanning ? <RadarPulse /> : (
            <span className="relative flex flex-col items-center gap-1.5 text-[13px] font-semibold">
              <Radar size={26} /> {results ? "Scan again" : "Scan this PC"}
            </span>
          )}
        </motion.button>
      </header>

      <div className="mb-8 grid grid-cols-6 gap-3">
        {SOURCES.map((s) => <SourceTile key={s} name={s} state={tileState(s)} />)}
      </div>

      <div className="glass mb-10 rounded-[24px] p-6">
        <div className="flex items-center justify-between">
          <SectionLabel>Your game folders</SectionLabel>
          <Button variant="ghost" className="-mt-3 h-9" icon={<FolderPlus size={15} />} onClick={addFolder}>Add folder</Button>
        </div>
        {folders.length === 0 ? (
          <p className="text-[13px] text-white/40">Add folders like D:\Games that hold games outside any launcher.</p>
        ) : (
          <div className="flex flex-wrap gap-2">
            <AnimatePresence>
              {folders.map((f) => (
                <motion.span key={f} layout initial={{ opacity: 0, scale: 0.9 }} animate={{ opacity: 1, scale: 1 }} exit={{ opacity: 0, scale: 0.9 }}
                  className="flex h-9 items-center gap-2 rounded-full border border-white/10 bg-white/[0.04] pl-4 pr-2 font-mono text-[12px] text-white/75">
                  {f}
                  <button onClick={() => removeFolder(f)} className="grid h-6 w-6 place-items-center rounded-full text-white/40 hover:bg-white/10 hover:text-white"><X size={13} /></button>
                </motion.span>
              ))}
            </AnimatePresence>
          </div>
        )}
      </div>

      {scanning && <p className="mb-6 text-center text-[13px] text-white/45">{progress}</p>}

      {results && (
        <motion.div initial={{ opacity: 0 }} animate={{ opacity: 1 }}>
          <SectionLabel>{results.length} games found · {fresh.length} new</SectionLabel>
          <div className="space-y-2">
            {results.map((r, i) => {
              const on = selected.has(r.index);
              return (
                <motion.button
                  key={r.index}
                  disabled={r.inLibrary}
                  onClick={() => toggle(r.index)}
                  initial={{ opacity: 0, x: -12 }}
                  animate={{ opacity: 1, x: 0 }}
                  transition={{ delay: i * 0.04 }}
                  className={cn(
                    "flex w-full items-center gap-4 rounded-2xl border px-4 py-3.5 text-left transition-colors",
                    r.inLibrary ? "cursor-default border-transparent opacity-45" : on ? "border-white/20 bg-white/[0.06]" : "border-white/[0.05] bg-white/[0.02] hover:border-white/15",
                  )}
                >
                  <span className={cn("grid h-5 w-5 shrink-0 place-items-center rounded-md border transition-colors", on ? "border-transparent bg-white text-ink-950" : "border-white/25")}>
                    {on && <Check size={13} strokeWidth={3} />}
                  </span>
                  <Gamepad2 size={18} className="shrink-0 text-white/30" />
                  <div className="min-w-0 flex-1">
                    <div className="truncate text-[14px] font-medium text-white/90">{r.name}</div>
                    <div className="truncate font-mono text-[11px] text-white/35">{r.gameExe}</div>
                  </div>
                  <div className="flex shrink-0 flex-wrap justify-end gap-1.5">
                    <Badge tone="muted">{r.source}</Badge>
                    <Badge tone={r.supported ? "neutral" : "warn"}>{r.graphicsApi}</Badge>
                    {r.presetLabel && <Badge tone="installed">Lenovo preset</Badge>}
                    {r.anticheat.map((a) => <Badge key={a} tone="warn">{a}</Badge>)}
                    {r.inLibrary && <Badge tone="muted">In library</Badge>}
                  </div>
                </motion.button>
              );
            })}
          </div>
        </motion.div>
      )}

      {createPortal(
      <AnimatePresence>
        {selected.size > 0 && results && (
          <motion.div
            initial={{ y: 100, opacity: 0 }}
            animate={{ y: 0, opacity: 1 }}
            exit={{ y: 100, opacity: 0 }}
            transition={{ type: "spring", stiffness: 300, damping: 30 }}
            className="glass fixed bottom-8 left-1/2 z-40 flex -translate-x-1/2 items-center gap-6 rounded-2xl py-3 pl-6 pr-3 shadow-2xl"
            style={{ marginLeft: 116 }}
          >
            <span className="text-[13.5px] text-white/80">{selected.size} selected</span>
            <Button variant="primary" onClick={addSelected}>Add to library</Button>
          </motion.div>
        )}
      </AnimatePresence>,
      document.body,
      )}
    </div>
  );
}
