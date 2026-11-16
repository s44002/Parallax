import { ArrowRight, Compass, Play, Plus, Search, Sparkles } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import { useMemo, useState } from "react";
import { FallbackArt, GameCard } from "../components/GameCard";
import { Logo } from "../components/Logo";
import { Button, cn } from "../components/ui";
import { useStore } from "../lib/store";
import type { Game } from "../lib/types";

const filters = [
  { id: "all", label: "All games", test: () => true },
  { id: "live", label: "In 3D now", test: (g: Game) => g.running },
  { id: "always", label: "Always 3D", test: (g: Game) => g.mode === "permanent" },
  { id: "attention", label: "Needs attention", test: (g: Game) => !g.supported || g.anticheat.length > 0 || !g.exists },
] as const;

function Spotlight({ game }: { game: Game }) {
  const { navigate, play } = useStore();
  const art = game.art.hero ?? game.art.cover;
  return (
    <motion.div
      initial={{ opacity: 0, y: 16 }}
      animate={{ opacity: 1, y: 0 }}
      transition={{ type: "spring", stiffness: 180, damping: 24 }}
      className="group relative mb-10 h-[300px] overflow-hidden rounded-[28px] ring-1 ring-white/[0.07]"
    >
      {art ? (
        <motion.img
          src={art}
          className="absolute inset-0 h-full w-full object-cover"
          initial={{ scale: 1.12 }}
          animate={{ scale: 1.02 }}
          transition={{ duration: 2.4, ease: [0.16, 1, 0.3, 1] }}
          draggable={false}
        />
      ) : (
        <FallbackArt name={game.name} className="absolute inset-0" />
      )}
      <div className="absolute inset-0 bg-gradient-to-r from-ink-950 via-ink-950/70 to-transparent" />
      <div className="absolute inset-0 bg-gradient-to-t from-ink-950/80 via-transparent to-transparent" />
      <div className="relative flex h-full max-w-[540px] flex-col justify-end p-10">
        <div className="mb-3 flex items-center gap-2 text-[11px] font-semibold uppercase tracking-[0.2em] text-white/50">
          <Sparkles size={13} className="text-left" /> {game.running ? "Playing now" : "Jump back in"}
        </div>
        {game.art.logo ? (
          <img src={game.art.logo} className="mb-4 max-h-24 max-w-[380px] object-contain object-left drop-shadow-[0_8px_30px_rgba(0,0,0,0.8)]" draggable={false} />
        ) : (
          <h2 className="mb-3 font-display text-[40px] font-semibold leading-[1.02] tracking-tight">{game.name}</h2>
        )}
        <p className="mb-6 text-[13.5px] text-white/55">
          Depth {game.depth?.toFixed(0) ?? "-"} · Pop-out {game.popout?.toFixed(0) ?? "-"} · Tuned from {game.templateLabel}
        </p>
        <div className="flex gap-3">
          {game.supported && !game.running && (
            <Button variant="primary" className="h-12 px-6 text-[14px]" icon={<Play size={16} fill="currentColor" />} onClick={() => play(game)}>
              Play in 3D
            </Button>
          )}
          <Button className="h-12 px-5" onClick={() => navigate({ name: "game", id: game.id })}>
            Details <ArrowRight size={15} />
          </Button>
        </div>
      </div>
    </motion.div>
  );
}

function EmptyLibrary() {
  const { navigate, setAddOpen } = useStore();
  return (
    <motion.div initial={{ opacity: 0 }} animate={{ opacity: 1 }} className="flex h-full flex-col items-center justify-center pb-24 text-center">
      <motion.div animate={{ y: [0, -10, 0] }} transition={{ duration: 5, repeat: Infinity, ease: "easeInOut" }} className="mb-10 scale-[2.6]">
        <Logo size={40} />
      </motion.div>
      <h1 className="font-display text-[44px] font-semibold leading-tight tracking-tight">
        Every game, <span className="text-stereo">with depth.</span>
      </h1>
      <p className="mt-4 max-w-[460px] text-[15px] leading-relaxed text-white/50">
        Parallax finds the games on this PC and plays them on your glasses-free 3D display, whether or not Lenovo supports them.
      </p>
      <div className="mt-10 flex gap-3">
        <Button variant="primary" className="h-12 px-6 text-[14px]" icon={<Compass size={17} />} onClick={() => navigate({ name: "discover" })}>
          Find my games
        </Button>
        <Button className="h-12 px-6" icon={<Plus size={17} />} onClick={() => setAddOpen(true)}>
          Add one manually
        </Button>
      </div>
    </motion.div>
  );
}

export function LibraryView() {
  const { games, navigate, play, boot } = useStore();
  const [query, setQuery] = useState("");
  const [filter, setFilter] = useState<(typeof filters)[number]["id"]>("all");

  const visible = useMemo(() => {
    const f = filters.find((x) => x.id === filter)!;
    return games.filter((g) => f.test(g) && g.name.toLowerCase().includes(query.toLowerCase()));
  }, [games, filter, query]);

  const spotlight = games.find((g) => g.running) ?? games.find((g) => g.supported && (g.art.hero || g.art.cover)) ?? games[0];

  if (boot && games.length === 0) return <EmptyLibrary />;

  return (
    <div className="mx-auto max-w-[1400px] px-10 pb-16">
      <header className="mb-8 flex items-end justify-between gap-6">
        <div>
          <h1 className="font-display text-[34px] font-semibold tracking-tight">Library</h1>
          <p className="mt-1 text-[13.5px] text-white/45">
            {games.length} {games.length === 1 ? "game" : "games"} ready for glasses-free 3D
          </p>
        </div>
        <label className="glass flex h-11 w-[300px] items-center gap-3 rounded-xl px-4 text-white/40 focus-within:text-white/80 focus-within:ring-1 focus-within:ring-white/20">
          <Search size={16} />
          <input
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Search your games"
            className="w-full bg-transparent text-[13.5px] text-white outline-none placeholder:text-white/35"
          />
        </label>
      </header>

      {spotlight && !query && filter === "all" && <Spotlight game={spotlight} />}

      <div className="mb-6 flex flex-wrap gap-2">
        {filters.map((f) => {
          const count = games.filter(f.test).length;
          if (f.id !== "all" && count === 0) return null;
          return (
            <button
              key={f.id}
              onClick={() => setFilter(f.id)}
              className={cn("relative h-9 shrink-0 whitespace-nowrap rounded-full px-4 text-[12.5px] font-medium transition-colors", filter === f.id ? "text-ink-950" : "text-white/55 hover:text-white")}
            >
              {filter === f.id && (
                <motion.span layoutId="filter-pill" className="absolute inset-0 rounded-full bg-white" transition={{ type: "spring", stiffness: 450, damping: 34 }} />
              )}
              <span className="relative">
                {f.label} <span className="opacity-50">{count}</span>
              </span>
            </button>
          );
        })}
      </div>

      <motion.div layout className="grid grid-cols-[repeat(auto-fill,minmax(188px,1fr))] gap-6">
        <AnimatePresence mode="popLayout">
          {visible.map((g, i) => (
            <GameCard key={g.id} game={g} index={i} onOpen={() => navigate({ name: "game", id: g.id })} onPlay={() => play(g)} />
          ))}
        </AnimatePresence>
      </motion.div>
      {visible.length === 0 && <div className="py-24 text-center text-[14px] text-white/40">Nothing matches that.</div>}
    </div>
  );
}
