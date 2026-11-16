import * as Menu from "@radix-ui/react-dropdown-menu";
import { AlertTriangle, ArrowLeft, Check, FolderOpen, Link2, MoreHorizontal, Pencil, Play, RotateCcw, SlidersHorizontal, Trash2 } from "lucide-react";
import { motion, useMotionValue, useSpring, useTransform } from "motion/react";
import { useEffect, useRef, useState, type MouseEvent, type ReactNode } from "react";
import { createPortal } from "react-dom";
import { toast } from "sonner";
import { DepthVisualizer } from "../components/DepthVisualizer";
import { FallbackArt, statusBadge } from "../components/GameCard";
import { Slider } from "../components/Slider";
import { Switch } from "../components/Switch";
import { Badge, Button, Kbd, SectionLabel, cn } from "../components/ui";
import { useStore } from "../lib/store";
import type { Game } from "../lib/types";
import { EditGameModal } from "./EditGameModal";

function Card({ children, className }: { children: ReactNode; className?: string }) {
  return <div className={cn("glass rounded-[24px] p-6", className)}>{children}</div>;
}

function Hero({ game }: { game: Game }) {
  const mx = useMotionValue(0);
  const my = useMotionValue(0);
  const x = useSpring(useTransform(mx, [-1, 1], [18, -18]), { stiffness: 60, damping: 20 });
  const y = useSpring(useTransform(my, [-1, 1], [10, -10]), { stiffness: 60, damping: 20 });
  const fx = useSpring(useTransform(mx, [-1, 1], [-8, 8]), { stiffness: 60, damping: 20 });
  const art = game.art.hero ?? game.art.cover;
  const onMove = (e: MouseEvent<HTMLDivElement>) => {
    const r = e.currentTarget.getBoundingClientRect();
    mx.set(((e.clientX - r.left) / r.width) * 2 - 1);
    my.set(((e.clientY - r.top) / r.height) * 2 - 1);
  };
  return (
    <div className="relative h-[440px] overflow-hidden" onMouseMove={onMove}>
      <div className="absolute inset-0" style={{ maskImage: "linear-gradient(to bottom, black 40%, transparent 100%)" }}>
      <motion.div
        className="absolute inset-[-40px]"
        style={{ x, y, maskImage: "linear-gradient(to right, transparent 0%, black 24%)" }}
      >
        {art ? (
          <motion.img
            src={art}
            className="h-full w-full object-cover"
            initial={{ scale: 1.15, opacity: 0 }}
            animate={{ scale: 1, opacity: 1 }}
            transition={{ duration: 1.6, ease: [0.16, 1, 0.3, 1] }}
            draggable={false}
          />
        ) : (
          <FallbackArt name={game.name} className="h-full w-full" />
        )}
        <div className="absolute inset-0 bg-gradient-to-r from-ink-950/80 via-ink-950/25 to-transparent" />
      </motion.div>
      </div>
      <motion.div className="absolute inset-x-0 bottom-0 mx-auto max-w-[1400px] px-10 pb-8" style={{ x: fx }}>
        <motion.div initial={{ opacity: 0, y: 20 }} animate={{ opacity: 1, y: 0 }} transition={{ delay: 0.15, type: "spring", stiffness: 160, damping: 22 }}>
          <div className="mb-4 flex flex-wrap items-center gap-2">
            {statusBadge(game)}
            <Badge tone="muted">{game.source}</Badge>
            <Badge tone="muted">{game.graphicsApi}</Badge>
            {game.template !== "Default" && <Badge tone="muted">Lenovo preset · {game.templateLabel}</Badge>}
          </div>
          {game.art.logo ? (
            <img src={game.art.logo} className="max-h-32 max-w-[460px] object-contain object-left drop-shadow-[0_10px_40px_rgba(0,0,0,0.9)]" draggable={false} />
          ) : (
            <h1 className="max-w-[820px] font-display text-[54px] font-semibold leading-[1] tracking-tight drop-shadow-[0_6px_30px_rgba(0,0,0,0.8)]">{game.name}</h1>
          )}
        </motion.div>
      </motion.div>
    </div>
  );
}

function PlayButton({ game }: { game: Game }) {
  const { play } = useStore();
  if (game.mode === "session" && !game.running)
    return (
      <div className="flex h-14 items-center gap-3 rounded-2xl border border-white/15 bg-white/[0.05] px-6 text-[14px] font-medium text-white/85">
        <span className="h-4 w-4 animate-spin rounded-full border-2 border-white/25 border-t-white" />
        Starting... approve the admin prompt if Windows shows one
      </div>
    );
  if (game.running)
    return (
      <div className="flex h-14 items-center gap-3 rounded-2xl border border-emerald-300/25 bg-emerald-400/10 px-6 text-[14px] font-medium text-emerald-100">
        <span className="relative flex h-2.5 w-2.5">
          <span className="absolute inline-flex h-full w-full animate-ping rounded-full bg-emerald-300 opacity-60" />
          <span className="relative inline-flex h-2.5 w-2.5 rounded-full bg-emerald-300" />
        </span>
        Running in 3D. Settings save when you quit.
      </div>
    );
  return (
    <motion.button
      whileHover={{ scale: 1.03 }}
      whileTap={{ scale: 0.97 }}
      transition={{ type: "spring", stiffness: 400, damping: 24 }}
      disabled={!game.exists}
      onClick={() => play(game)}
      className="group relative h-14 rounded-2xl p-[1.5px] disabled:opacity-40"
    >
      <span className="play-ring absolute inset-0 rounded-2xl opacity-90 blur-[2px]" />
      <span className="play-ring absolute inset-0 rounded-2xl opacity-60 blur-xl transition-opacity group-hover:opacity-100" />
      <span className="relative flex h-full items-center gap-3 rounded-[15px] bg-white px-8 text-[15px] font-semibold text-ink-950">
        <Play size={18} fill="currentColor" /> Play in 3D
      </span>
    </motion.button>
  );
}

function ActionsMenu({ game, onEdit, onReset }: { game: Game; onEdit: () => void; onReset: () => void }) {
  const { api, navigate, removeGameLocal } = useStore();
  const item = "flex h-10 cursor-pointer items-center gap-3 rounded-lg px-3 text-[13px] text-white/80 outline-none data-[highlighted]:bg-white/[0.07] data-[highlighted]:text-white";
  const remove = async () => {
    const r = await api!.remove_game(game.id);
    if (!r.ok) return toast.error(r.error);
    removeGameLocal(game.id);
    navigate({ name: "library" });
    toast(`${game.name} removed from Parallax`, { description: "The game itself was not touched." });
  };
  return (
    <Menu.Root>
      <Menu.Trigger asChild>
        <button className="glass no-drag grid h-14 w-14 place-items-center rounded-2xl text-white/70 transition-colors hover:text-white" aria-label="More actions">
          <MoreHorizontal size={20} />
        </button>
      </Menu.Trigger>
      <Menu.Portal>
        <Menu.Content align="end" sideOffset={10} className="z-[80] min-w-[230px] rounded-2xl border border-white/10 bg-ink-800/95 p-1.5 shadow-2xl backdrop-blur-xl data-[state=open]:animate-in">
          <Menu.Item className={item} onSelect={onEdit}><Pencil size={15} /> Edit game details</Menu.Item>
          <Menu.Item className={item} onSelect={onReset}><RotateCcw size={15} /> Start from another preset</Menu.Item>
          <Menu.Item className={item} onSelect={() => api?.open_folder(game.id, "game")}><FolderOpen size={15} /> Open game folder</Menu.Item>
          <Menu.Item className={item} onSelect={() => api?.open_folder(game.id, "profile")}><SlidersHorizontal size={15} /> Open 3D profile folder</Menu.Item>
          <Menu.Separator className="my-1.5 h-px bg-white/[0.07]" />
          <Menu.Item className={cn(item, "text-rose-300 data-[highlighted]:bg-rose-500/10 data-[highlighted]:text-rose-200")} onSelect={remove}>
            <Trash2 size={15} /> Remove from Parallax
          </Menu.Item>
        </Menu.Content>
      </Menu.Portal>
    </Menu.Root>
  );
}

function Warnings({ game }: { game: Game }) {
  const items: string[] = [];
  if (!game.exists) items.push("The game executable is missing. Edit the game details to point at its new location.");
  if (!game.supported) items.push(`${game.graphicsApi} is not supported by the BOE weaver yet, so 3D will not appear. Vulkan and OpenGL support is planned.`);
  if (game.anticheat.length) items.push(`${game.anticheat.join(", ")} detected. Anti-cheat may block ReShade or flag online play. Your call.`);
  if (!items.length) return null;
  return (
    <motion.div initial={{ opacity: 0, y: 8 }} animate={{ opacity: 1, y: 0 }} className="mb-6 flex gap-3 rounded-2xl border border-amber-300/20 bg-amber-400/[0.07] p-4 text-[13px] text-amber-100/90">
      <AlertTriangle size={18} className="mt-0.5 shrink-0 text-amber-300" />
      <div className="space-y-1">{items.map((t) => <p key={t}>{t}</p>)}</div>
    </motion.div>
  );
}

function Tuning({ game }: { game: Game }) {
  const { api, upsertGame } = useStore();
  const [depth, setDepth] = useState(game.depth ?? 50);
  const [popout, setPopout] = useState(game.popout ?? 10);
  const [saved, setSaved] = useState(false);
  const timer = useRef<number>(undefined);

  useEffect(() => {
    setDepth(game.depth ?? 50);
    setPopout(game.popout ?? 10);
  }, [game.id, game.depth, game.popout]);

  const commit = (d: number, p: number) => {
    window.clearTimeout(timer.current);
    timer.current = window.setTimeout(async () => {
      const r = await api!.set_tuning(game.id, d, p);
      if (!r.ok) return toast.error(r.error);
      upsertGame({ ...game, depth: d, popout: p });
      setSaved(true);
      window.setTimeout(() => setSaved(false), 1600);
    }, 250);
  };

  return (
    <Card>
      <div className="mb-4 flex items-center justify-between">
        <div>
          <SectionLabel>Depth studio</SectionLabel>
          <p className="-mt-1 text-[12.5px] text-white/45">Set the starting depth before you launch. You can fine-tune in game with the hotkeys.</p>
        </div>
        <motion.div animate={{ opacity: saved ? 1 : 0, x: saved ? 0 : 6 }} className="flex items-center gap-1.5 text-[12px] text-emerald-300">
          <Check size={14} /> Saved
        </motion.div>
      </div>
      <DepthVisualizer depth={depth} popout={popout} />
      <div className="mt-6 space-y-6">
        <Slider label="Depth" hint="How far the scene stretches into the screen" value={depth} onChange={setDepth} onCommit={(v) => commit(v, popout)} />
        <Slider
          label="Pop-out"
          hint="How much comes forward, out of the screen"
          value={popout}
          onChange={setPopout}
          onCommit={(v) => commit(depth, v)}
          accent="linear-gradient(90deg, var(--color-violet), var(--color-right))"
        />
      </div>
    </Card>
  );
}

function Controls() {
  const { boot } = useStore();
  return (
    <Card>
      <SectionLabel>While you play</SectionLabel>
      <div className="space-y-2.5">
        <div className="flex items-center justify-between text-[13px]">
          <span className="text-white/90">Parallax 3D panel</span>
          <Kbd>Insert</Kbd>
        </div>
        <div className="flex items-center justify-between text-[13px]">
          <span className="text-white/70">Full ReShade menu</span>
          <span className="flex gap-1"><Kbd>Shift</Kbd><Kbd>Insert</Kbd></span>
        </div>
        {boot?.hotkeys.map((h) => (
          <div key={h.action} className="flex items-center justify-between text-[13px]">
            <span className="text-white/70">{h.action}</span>
            <span className="flex gap-1">{h.keys.map((k) => <Kbd key={k}>{k}</Kbd>)}</span>
          </div>
        ))}
      </div>
    </Card>
  );
}

function HowItWorks({ game }: { game: Game }) {
  const steps =
    game.mode === "permanent"
      ? ["3D files stay in the game folder", "Launch from anywhere: Steam, Epic, shortcuts", "Turn Always 3D off to remove them"]
      : ["Copies the 3D files into the game", "Starts the game and waits", "Saves your tweaks, removes the files"];
  return (
    <Card>
      <SectionLabel>{game.mode === "permanent" ? "Always 3D is on" : "What happens when you press Play"}</SectionLabel>
      <ol className="relative space-y-4 pl-7">
        <span className="absolute bottom-2 left-[9px] top-2 w-px bg-gradient-to-b from-left via-violet to-right opacity-50" />
        {steps.map((s, i) => (
          <li key={s} className="relative text-[13px] text-white/70">
            <span className="absolute -left-7 top-0 grid h-[19px] w-[19px] place-items-center rounded-full border border-white/15 bg-ink-800 text-[10px] font-semibold text-white/70">
              {i + 1}
            </span>
            {s}
          </li>
        ))}
      </ol>
    </Card>
  );
}

function Details({ game, onEdit }: { game: Game; onEdit: () => void }) {
  const row = (k: string, v: string) => (
    <div className="grid grid-cols-[110px_1fr] gap-3 py-2 text-[12.5px]">
      <span className="text-white/40">{k}</span>
      <span className="select-text break-all text-white/75">{v}</span>
    </div>
  );
  return (
    <Card>
      <div className="flex items-center justify-between">
        <SectionLabel>Details</SectionLabel>
        <button onClick={onEdit} className="-mt-3 text-[12px] text-white/45 transition-colors hover:text-white">Edit</button>
      </div>
      <div className="divide-y divide-white/[0.05]">
        {row("Game file", game.gameExe)}
        {row("Launches via", game.launch || "The game file directly")}
        {row("ReShade as", game.proxyDll)}
        {row("Started from", game.templateLabel)}
      </div>
    </Card>
  );
}

function ResetPreset({ game, open, onClose }: { game: Game; open: boolean; onClose: () => void }) {
  const { api, boot, upsertGame } = useStore();
  if (!open) return null;
  const choose = async (preset: string) => {
    const r = await api!.reset_profile(game.id, preset);
    if (!r.ok) return toast.error(r.error);
    if (r.game) upsertGame(r.game);
    toast.success("Profile reset", { description: `Now starting from ${boot?.presets.find((p) => p.id === preset)?.label}.` });
    onClose();
  };
  return createPortal(
    <motion.div initial={{ opacity: 0 }} animate={{ opacity: 1 }} className="fixed inset-0 z-[70] grid place-items-center bg-black/60 backdrop-blur-md" onClick={onClose}>
      <motion.div
        initial={{ scale: 0.95, y: 10 }}
        animate={{ scale: 1, y: 0 }}
        onClick={(e) => e.stopPropagation()}
        className="w-[520px] rounded-[26px] border border-white/10 bg-ink-850/95 p-7 shadow-2xl"
      >
        <h3 className="font-display text-[22px] font-semibold tracking-tight">Start from another preset</h3>
        <p className="mt-1 text-[13px] text-white/45">Lenovo tuned these for specific games. A similar engine or camera style is a good starting point. Your current tweaks for this game will be replaced.</p>
        <div className="scroll-area mt-5 grid max-h-[52vh] grid-cols-2 gap-2 pr-1">
          {boot?.presets.map((p) => (
            <button
              key={p.id}
              onClick={() => choose(p.id)}
              className={cn(
                "rounded-xl border px-3.5 py-3 text-left text-[12.5px] transition-colors",
                p.id === game.template ? "border-violet/50 bg-violet/10 text-white" : "border-white/[0.07] bg-white/[0.03] text-white/70 hover:border-white/20 hover:text-white",
              )}
            >
              {p.label}
            </button>
          ))}
        </div>
      </motion.div>
    </motion.div>,
    document.body,
  );
}

export function GameView({ id }: { id: string }) {
  const { games, api, navigate, upsertGame } = useStore();
  const game = games.find((g) => g.id === id);
  const [busy, setBusy] = useState(false);
  const [editOpen, setEditOpen] = useState(false);
  const [resetOpen, setResetOpen] = useState(false);
  if (!game) return null;

  const togglePermanent = async (enabled: boolean) => {
    setBusy(true);
    const r = await api!.set_permanent(game.id, enabled);
    setBusy(false);
    if (!r.ok) return toast.error(r.error);
    if (r.game) upsertGame(r.game);
    toast.success(enabled ? "Always 3D is on" : "3D files removed", {
      description: enabled ? "Launch it from Steam, Epic or any shortcut and it starts in 3D." : "The game folder is back to how it was.",
    });
  };

  const shortcut = async () => {
    const r = await api!.create_shortcut(game.id);
    if (r.ok) toast.success("Shortcut created on your desktop", { description: `${game.name} (3D) runs a full 3D session in one click.` });
    else toast.error(r.error);
  };

  return (
    <div className="relative pb-16">
      <Hero game={game} />
      <motion.button
        initial={{ opacity: 0, x: -8 }}
        animate={{ opacity: 1, x: 0 }}
        onClick={() => navigate({ name: "library" })}
        className="glass no-drag absolute left-8 top-12 z-30 flex h-10 items-center gap-2 rounded-full pl-3 pr-4 text-[12.5px] text-white/80 transition-colors hover:text-white"
      >
        <ArrowLeft size={15} /> Library
      </motion.button>
      <div className="mx-auto max-w-[1400px] px-10">
        <motion.div initial={{ opacity: 0, y: 14 }} animate={{ opacity: 1, y: 0 }} transition={{ delay: 0.25, type: "spring", stiffness: 160, damping: 22 }} className="mb-8 flex flex-wrap items-center gap-4">
          {game.supported && <PlayButton game={game} />}
          <div className="glass flex h-14 items-center gap-4 rounded-2xl pl-5 pr-4">
            <div>
              <div className="text-[13px] font-medium text-white/90">Always 3D</div>
              <div className="text-[11px] text-white/40">Keep files in the game folder</div>
            </div>
            <Switch checked={game.mode === "permanent"} busy={busy} disabled={game.running} onChange={togglePermanent} />
          </div>
          <Button className="h-14 rounded-2xl px-5" icon={<Link2 size={16} />} onClick={shortcut}>
            Desktop shortcut
          </Button>
          <ActionsMenu game={game} onEdit={() => setEditOpen(true)} onReset={() => setResetOpen(true)} />
        </motion.div>

        <Warnings game={game} />

        <motion.div
          initial="hidden"
          animate="show"
          variants={{ show: { transition: { staggerChildren: 0.07, delayChildren: 0.3 } } }}
          className="grid grid-cols-1 gap-6 lg:grid-cols-[1.35fr_1fr]"
        >
          <motion.div variants={{ hidden: { opacity: 0, y: 18 }, show: { opacity: 1, y: 0 } }}>
            <Tuning game={game} />
          </motion.div>
          <div className="space-y-6">
            {[<Controls key="c" />, <HowItWorks key="h" game={game} />, <Details key="d" game={game} onEdit={() => setEditOpen(true)} />].map((el, i) => (
              <motion.div key={i} variants={{ hidden: { opacity: 0, y: 18 }, show: { opacity: 1, y: 0 } }}>
                {el}
              </motion.div>
            ))}
          </div>
        </motion.div>
      </div>
      <EditGameModal game={game} open={editOpen} onOpenChange={setEditOpen} />
      <ResetPreset game={game} open={resetOpen} onClose={() => setResetOpen(false)} />
    </div>
  );
}
