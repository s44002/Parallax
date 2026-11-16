import { Compass, LayoutGrid, Plus, Settings2 } from "lucide-react";
import { motion } from "motion/react";
import { useStore, type View } from "../lib/store";
import { Logo } from "./Logo";
import { cn } from "./ui";

const items: { view: View["name"]; label: string; icon: typeof LayoutGrid }[] = [
  { view: "library", label: "Library", icon: LayoutGrid },
  { view: "discover", label: "Discover", icon: Compass },
  { view: "settings", label: "Settings", icon: Settings2 },
];

export function Sidebar() {
  const { view, navigate, boot, games, setAddOpen } = useStore();
  const active = view.name === "game" ? "library" : view.name;
  const running = games.filter((g) => g.running);
  const ready = boot?.lenovoInstalled && boot?.boeService;

  return (
    <aside className="pywebview-drag-region relative z-20 flex w-[232px] shrink-0 flex-col border-r border-white/[0.04] bg-ink-950/30 px-4 pb-5 pt-7 backdrop-blur-xl">
      <div className="no-drag flex items-center gap-3 px-2 pb-8">
        <Logo />
        <div>
          <div className="stereo-text font-display text-[19px] font-semibold tracking-tight">Parallax</div>
          <div className="text-[11px] text-white/35">depth for every game</div>
        </div>
      </div>

      <nav className="no-drag flex flex-col gap-1">
        {items.map(({ view: v, label, icon: Icon }) => (
          <button
            key={v}
            onClick={() => navigate({ name: v } as View)}
            className={cn(
              "relative flex h-11 items-center gap-3 rounded-xl px-3 text-[13.5px] font-medium transition-colors",
              active === v ? "text-white" : "text-white/45 hover:text-white/80",
            )}
          >
            {active === v && (
              <motion.span
                layoutId="nav-pill"
                className="glass absolute inset-0 rounded-xl"
                transition={{ type: "spring", stiffness: 420, damping: 34 }}
              />
            )}
            <Icon size={17} strokeWidth={1.75} className="relative" />
            <span className="relative">{label}</span>
            {v === "library" && games.length > 0 && (
              <span className="relative ml-auto text-[11px] tabular-nums text-white/30">{games.length}</span>
            )}
          </button>
        ))}
      </nav>

      <button
        onClick={() => setAddOpen(true)}
        className="no-drag group mt-4 flex h-11 items-center gap-3 rounded-xl border border-dashed border-white/10 px-3 text-[13px] text-white/45 transition-all hover:border-white/25 hover:text-white"
      >
        <Plus size={17} strokeWidth={1.75} className="transition-transform group-hover:rotate-90" />
        Add a game
      </button>

      <div className="flex-1" />

      {running.length > 0 && (
        <motion.button
          initial={{ opacity: 0, y: 8 }}
          animate={{ opacity: 1, y: 0 }}
          onClick={() => navigate({ name: "game", id: running[0].id })}
          className="no-drag glass mb-3 overflow-hidden rounded-2xl p-3 text-left"
        >
          <div className="flex items-center gap-2 text-[11px] font-semibold uppercase tracking-[0.16em] text-emerald-300/90">
            <span className="h-1.5 w-1.5 animate-pulse rounded-full bg-emerald-300" /> Now in 3D
          </div>
          <div className="mt-1 truncate text-[13px] font-medium text-white/90">{running[0].name}</div>
        </motion.button>
      )}

      <div className="no-drag flex items-center gap-2.5 rounded-xl px-3 py-2 text-[11.5px] text-white/40">
        <span className={cn("h-2 w-2 rounded-full", ready ? "bg-emerald-400 shadow-[0_0_10px_#34d399]" : "bg-amber-400")} />
        {boot == null ? "Connecting..." : ready ? "3D display ready" : !boot.lenovoInstalled ? "Lenovo 3D Studio missing" : "BOE 3D service stopped"}
      </div>
    </aside>
  );
}
