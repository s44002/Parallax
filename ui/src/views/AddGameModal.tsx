import { AlertTriangle, CheckCircle2, FileSearch, Loader2 } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useEffect, useState } from "react";
import { toast } from "sonner";
import { Field, Modal, inputClass } from "../components/Modal";
import { Badge, Button } from "../components/ui";
import { useStore } from "../lib/store";
import type { Inspection } from "../lib/types";

export function AddGameModal() {
  const { api, boot, addOpen, setAddOpen, upsertGame, navigate } = useStore();
  const [info, setInfo] = useState<Inspection | null>(null);
  const [loading, setLoading] = useState(false);

  useEffect(() => {
    if (!addOpen) setInfo(null);
  }, [addOpen]);

  const pick = async () => {
    const path = await api!.pick_exe();
    if (!path) return;
    setLoading(true);
    const r = await api!.inspect_exe(path);
    setLoading(false);
    if (!r.ok) return toast.error(r.error);
    setInfo(r);
  };

  const add = async () => {
    if (!info) return;
    const r = await api!.add_game(info);
    if (!r.ok || !r.game) return toast.error(r.error ?? "Could not add the game");
    upsertGame(r.game);
    setAddOpen(false);
    navigate({ name: "game", id: r.game.id });
    toast.success(`${r.game.name} added`, { description: "Fetching artwork in the background." });
  };

  return (
    <Modal open={addOpen} onOpenChange={setAddOpen} title="Add a game" description="Any DirectX 11 or 12 game, from any store or folder.">
      <AnimatePresence mode="wait">
        {!info ? (
          <motion.button
            key="pick"
            initial={{ opacity: 0, y: 8 }}
            animate={{ opacity: 1, y: 0 }}
            exit={{ opacity: 0, y: -8 }}
            onClick={pick}
            className="group flex w-full flex-col items-center gap-4 rounded-2xl border border-dashed border-white/15 px-6 py-14 text-center transition-colors hover:border-white/35 hover:bg-white/[0.02]"
          >
            <div className="grid h-16 w-16 place-items-center rounded-2xl bg-[image:var(--stereo)] text-ink-950 shadow-[0_10px_40px_-10px_rgba(139,123,255,0.8)] transition-transform group-hover:scale-105">
              {loading ? <Loader2 className="animate-spin" /> : <FileSearch size={26} />}
            </div>
            <div>
              <div className="text-[15px] font-medium">Choose the game's .exe</div>
              <div className="mt-1 text-[12.5px] text-white/45">Or its launcher. Parallax finds the real game file inside Unreal-style folders.</div>
            </div>
          </motion.button>
        ) : (
          <motion.div key="review" initial={{ opacity: 0, y: 8 }} animate={{ opacity: 1, y: 0 }} exit={{ opacity: 0 }} className="space-y-5">
            <div className="flex flex-wrap gap-2">
              <Badge tone={["DirectX 12", "DirectX 11", "DirectX 11/12"].includes(info.graphicsApi) ? "live" : "warn"}>{info.graphicsApi}</Badge>
              <Badge tone={info.is64 ? "neutral" : "warn"}>{info.is64 ? "64-bit" : "32-bit (unsupported)"}</Badge>
              {info.anticheat.map((a) => <Badge key={a} tone="warn">{a}</Badge>)}
            </div>
            <Field label="Name">
              <input className={inputClass} value={info.name} onChange={(e) => setInfo({ ...info, name: e.target.value })} />
            </Field>
            <Field label="Game file" hint="3D files go next to this file.">
              <div className="truncate rounded-xl border border-white/[0.06] bg-white/[0.02] px-3.5 py-3 font-mono text-[11.5px] text-white/60">{info.gameExe}</div>
            </Field>
            {info.launch && (
              <Field label="Launches via">
                <div className="truncate rounded-xl border border-white/[0.06] bg-white/[0.02] px-3.5 py-3 font-mono text-[11.5px] text-white/60">{info.launch}</div>
              </Field>
            )}
            <Field label="Start from Lenovo preset" hint="Lenovo's tuned depth settings. Pick a similar game if yours isn't listed.">
              <select className={inputClass} value={info.preset} onChange={(e) => setInfo({ ...info, preset: e.target.value })}>
                {boot?.presets.map((p) => <option key={p.id} value={p.id} className="bg-ink-800">{p.label}</option>)}
              </select>
            </Field>
            {info.anticheat.length > 0 && (
              <div className="flex gap-2.5 rounded-xl bg-amber-400/[0.07] p-3 text-[12px] text-amber-100/85">
                <AlertTriangle size={15} className="mt-0.5 shrink-0 text-amber-300" /> Anti-cheat may block ReShade or flag online play.
              </div>
            )}
            <div className="flex items-center justify-between pt-1">
              <Button variant="ghost" onClick={() => setInfo(null)}>Choose another</Button>
              <Button variant="primary" icon={<CheckCircle2 size={16} />} onClick={add}>Add to library</Button>
            </div>
          </motion.div>
        )}
      </AnimatePresence>
    </Modal>
  );
}
