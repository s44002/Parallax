import { FolderSearch } from "lucide-react";
import { useEffect, useState } from "react";
import { toast } from "sonner";
import { Field, Modal, inputClass } from "../components/Modal";
import { Button, cn } from "../components/ui";
import { useStore } from "../lib/store";
import type { Game } from "../lib/types";

export function EditGameModal({ game, open, onOpenChange }: { game: Game; open: boolean; onOpenChange: (v: boolean) => void }) {
  const { api, boot, upsertGame } = useStore();
  const [form, setForm] = useState(game);
  useEffect(() => setForm(game), [game, open]);
  const set = <K extends keyof Game>(k: K, v: Game[K]) => setForm((f) => ({ ...f, [k]: v }));

  const save = async () => {
    const r = await api!.update_game(game.id, {
      name: form.name, gameExe: form.gameExe, launch: form.launch, launchArgs: form.launchArgs,
      proxyDll: form.proxyDll, startTimeout: Number(form.startTimeout), restartGrace: Number(form.restartGrace),
    });
    if (!r.ok) return toast.error(r.error);
    if (r.game) upsertGame(r.game);
    toast.success("Saved");
    onOpenChange(false);
  };

  const browse = async (key: "gameExe" | "launch") => {
    const p = await api!.pick_exe();
    if (p) set(key, p);
  };

  return (
    <Modal open={open} onOpenChange={onOpenChange} title="Edit game" description="Most games never need these. They help with unusual launchers and folder layouts.">
      <div className="space-y-5">
        <Field label="Name">
          <input className={inputClass} value={form.name} onChange={(e) => set("name", e.target.value)} />
        </Field>
        <Field label="Game file" hint="The real game .exe. 3D files are placed next to it.">
          <div className="flex gap-2">
            <input className={inputClass} value={form.gameExe} onChange={(e) => set("gameExe", e.target.value)} />
            <Button className="h-11 shrink-0" icon={<FolderSearch size={15} />} onClick={() => browse("gameExe")} />
          </div>
        </Field>
        <Field label="Launch via" hint="Leave empty to start the game file. Use a launcher .exe or a steam:// / uplay:// link when the game needs one.">
          <div className="flex gap-2">
            <input className={inputClass} value={form.launch} placeholder="The game file" onChange={(e) => set("launch", e.target.value)} />
            <Button className="h-11 shrink-0" icon={<FolderSearch size={15} />} onClick={() => browse("launch")} />
          </div>
        </Field>
        <Field label="Launch arguments">
          <input className={inputClass} value={form.launchArgs} placeholder="e.g. -dx12" onChange={(e) => set("launchArgs", e.target.value)} />
        </Field>
        <Field label="Load ReShade as" hint="Switch to d3d11.dll if the game already uses a dxgi.dll mod.">
          <div className="flex gap-2">
            {boot?.proxyChoices.map((p) => (
              <button
                key={p}
                onClick={() => set("proxyDll", p)}
                className={cn(
                  "h-10 rounded-xl border px-4 font-mono text-[12px] transition-colors",
                  form.proxyDll === p ? "border-white/30 bg-white/10 text-white" : "border-white/[0.07] text-white/50 hover:text-white",
                )}
              >
                {p}
              </button>
            ))}
          </div>
        </Field>
        <div className="grid grid-cols-2 gap-4">
          <Field label="Wait for start (s)" hint="How long a launcher may take">
            <input type="number" className={inputClass} value={form.startTimeout} onChange={(e) => set("startTimeout", Number(e.target.value))} />
          </Field>
          <Field label="Restart grace (s)" hint="For launchers that restart the game">
            <input type="number" className={inputClass} value={form.restartGrace} onChange={(e) => set("restartGrace", Number(e.target.value))} />
          </Field>
        </div>
        <div className="flex justify-end gap-2 pt-2">
          <Button variant="ghost" onClick={() => onOpenChange(false)}>Cancel</Button>
          <Button variant="primary" onClick={save}>Save changes</Button>
        </div>
      </div>
    </Modal>
  );
}
