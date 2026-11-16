import { Play } from "lucide-react";
import { motion, useMotionTemplate, useMotionValue, useSpring, useTransform } from "motion/react";
import { useState, type MouseEvent } from "react";
import type { Game } from "../lib/types";
import { Badge } from "./ui";

function hue(text: string) {
  let h = 0;
  for (const c of text) h = (h * 31 + c.charCodeAt(0)) % 360;
  return h;
}

export function FallbackArt({ name, className = "" }: { name: string; className?: string }) {
  const h = hue(name);
  const initials = name.replace(/[^A-Za-z0-9 ]/g, "").split(" ").filter(Boolean).slice(0, 2).map((w) => w[0]).join("");
  return (
    <div
      className={`relative grid place-items-center overflow-hidden ${className}`}
      style={{ background: `radial-gradient(120% 80% at 20% 10%, hsl(${h} 70% 45% / .55), transparent 60%), radial-gradient(100% 70% at 90% 100%, hsl(${(h + 120) % 360} 70% 50% / .45), transparent 60%), #0e0e16` }}
    >
      <span className="stereo-text font-display text-6xl font-bold tracking-tighter text-white/85">{initials}</span>
    </div>
  );
}

export function statusBadge(g: Game) {
  if (g.running) return <Badge tone="live" pulse>In 3D now</Badge>;
  if (g.mode === "session") return <Badge tone="neutral" pulse>Starting</Badge>;
  if (!g.supported) return <Badge tone="warn">{g.graphicsApi}</Badge>;
  if (g.mode === "permanent") return <Badge tone="installed">Always 3D</Badge>;
  return null;
}

export function GameCard({ game, onOpen, onPlay, index }: { game: Game; onOpen: () => void; onPlay: () => void; index: number }) {
  const mx = useMotionValue(0.5);
  const my = useMotionValue(0.5);
  const rx = useSpring(useTransform(my, [0, 1], [9, -9]), { stiffness: 250, damping: 22 });
  const ry = useSpring(useTransform(mx, [0, 1], [-11, 11]), { stiffness: 250, damping: 22 });
  const artX = useSpring(useTransform(mx, [0, 1], [10, -10]), { stiffness: 200, damping: 24 });
  const artY = useSpring(useTransform(my, [0, 1], [8, -8]), { stiffness: 200, damping: 24 });
  const textX = useSpring(useTransform(mx, [0, 1], [-6, 6]), { stiffness: 200, damping: 24 });
  const glareX = useTransform(mx, [0, 1], [0, 100]);
  const glareY = useTransform(my, [0, 1], [0, 100]);
  const glare = useMotionTemplate`radial-gradient(circle at ${glareX}% ${glareY}%, rgba(255,255,255,0.22), transparent 55%)`;
  const [hover, setHover] = useState(false);
  const [loaded, setLoaded] = useState(false);

  const onMove = (e: MouseEvent<HTMLDivElement>) => {
    const r = e.currentTarget.getBoundingClientRect();
    mx.set((e.clientX - r.left) / r.width);
    my.set((e.clientY - r.top) / r.height);
  };
  const reset = () => {
    mx.set(0.5);
    my.set(0.5);
    setHover(false);
  };

  return (
    <motion.div
      layout
      initial={{ opacity: 0, y: 24, scale: 0.96 }}
      animate={{ opacity: 1, y: 0, scale: 1 }}
      exit={{ opacity: 0, scale: 0.9 }}
      transition={{ delay: Math.min(index * 0.045, 0.5), type: "spring", stiffness: 260, damping: 26 }}
      style={{ perspective: 900 }}
    >
      <motion.div
        onMouseMove={onMove}
        onMouseEnter={() => setHover(true)}
        onMouseLeave={reset}
        onClick={onOpen}
        style={{ rotateX: rx, rotateY: ry }}
        whileHover={{ scale: 1.035, y: -6 }}
        whileTap={{ scale: 0.985 }}
        transition={{ type: "spring", stiffness: 300, damping: 24 }}
        className="group relative aspect-[2/3] cursor-pointer overflow-hidden rounded-[22px] bg-ink-800 shadow-[0_30px_60px_-30px_rgba(0,0,0,0.9)] ring-1 ring-white/[0.07]"
      >
        <motion.div className="absolute inset-[-14px]" style={{ x: artX, y: artY }}>
          {game.art.cover ? (
            <>
              {!loaded && <div className="shimmer absolute inset-0" />}
              <img
                src={game.art.cover}
                onLoad={() => setLoaded(true)}
                className={`h-full w-full object-cover transition-[opacity,filter] duration-700 ${loaded ? "opacity-100" : "opacity-0"} ${game.supported ? "" : "grayscale-[60%]"}`}
                draggable={false}
              />
            </>
          ) : (
            <FallbackArt name={game.name} className="h-full w-full" />
          )}
        </motion.div>

        <div className="absolute inset-0 bg-gradient-to-t from-black/90 via-black/10 to-transparent opacity-80 transition-opacity duration-500 group-hover:opacity-100" />
        <motion.div className="pointer-events-none absolute inset-0 mix-blend-overlay" style={{ background: glare, opacity: hover ? 1 : 0 }} />
        {game.running && <div className="absolute inset-0 rounded-[22px] ring-2 ring-emerald-300/60 ring-inset" />}

        <div className="absolute left-3 top-3">{statusBadge(game)}</div>

        <motion.div className="absolute inset-x-0 bottom-0 p-4" style={{ x: textX }}>
          <div className="line-clamp-2 font-display text-[17px] font-semibold leading-tight tracking-tight text-white drop-shadow-[0_2px_12px_rgba(0,0,0,0.9)]">
            {game.name}
          </div>
          <div className="mt-1 text-[11.5px] text-white/50">
            {game.source} · {game.graphicsApi}
          </div>
        </motion.div>

        {game.supported && !game.running && game.mode !== "session" && (
          <motion.button
            onClick={(e) => {
              e.stopPropagation();
              onPlay();
            }}
            initial={false}
            animate={{ opacity: hover ? 1 : 0, scale: hover ? 1 : 0.6 }}
            whileHover={{ scale: 1.1 }}
            whileTap={{ scale: 0.92 }}
            transition={{ type: "spring", stiffness: 400, damping: 22 }}
            className="absolute right-3 top-3 grid h-11 w-11 place-items-center rounded-full bg-white text-ink-950 shadow-[0_8px_30px_rgba(255,255,255,0.35)]"
            aria-label={`Play ${game.name} in 3D`}
          >
            <Play size={18} fill="currentColor" className="translate-x-[1px]" />
          </motion.button>
        )}
      </motion.div>
    </motion.div>
  );
}
