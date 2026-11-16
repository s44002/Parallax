import { motion } from "motion/react";

const LAYERS = [
  { w: 78, h: 54, label: "far" },
  { w: 66, h: 46 },
  { w: 54, h: 38 },
  { w: 42, h: 30 },
  { w: 30, h: 22, label: "near" },
];

/**
 * An isometric stack of scene layers. Depth spreads them apart; pop-out slides the
 * screen plane back so the nearest layers float in front of it (tinted for the right eye).
 */
export function DepthVisualizer({ depth, popout }: { depth: number; popout: number }) {
  const spread = 4 + depth * 0.38;
  const screenIndex = 4 - (popout / 100) * 4;

  return (
    <div className="relative h-[230px] overflow-hidden rounded-2xl bg-[radial-gradient(ellipse_at_center,rgba(139,123,255,0.12),transparent_70%)]" style={{ perspective: 900 }}>
      <div className="absolute inset-x-[12%] inset-y-[8%] grid place-items-center" style={{ transformStyle: "preserve-3d", transform: "rotateX(56deg) rotateZ(-32deg) translateY(-6px)" }}>
        {LAYERS.map((l, i) => {
          const z = (i - 2) * spread;
          const inFront = i > screenIndex + 0.001;
          const color = inFront ? "var(--color-right)" : "var(--color-left)";
          return (
            <motion.div
              key={i}
              className="absolute rounded-[10px] border"
              animate={{ z, borderColor: color }}
              transition={{ type: "spring", stiffness: 140, damping: 18 }}
              style={{
                width: `${l.w}%`,
                height: `${l.h}%`,
                background: `linear-gradient(135deg, color-mix(in oklab, ${color} 28%, transparent), color-mix(in oklab, ${color} 6%, transparent))`,
                boxShadow: `0 0 30px -8px ${color}`,
                transformStyle: "preserve-3d",
              }}
            />
          );
        })}
        <motion.div
          className="absolute rounded-[12px] border border-dashed border-white/70"
          animate={{ z: (screenIndex - 2) * spread + spread / 2 }}
          transition={{ type: "spring", stiffness: 140, damping: 18 }}
          style={{ width: "88%", height: "62%", background: "rgba(255,255,255,0.035)" }}
        />
      </div>
      <div className="absolute bottom-3 left-4 flex items-center gap-4 text-[11px] text-white/45">
        <span className="flex items-center gap-1.5"><span className="h-2 w-2 rounded-sm bg-left" /> behind the screen</span>
        <span className="flex items-center gap-1.5"><span className="h-2 w-2 rounded-sm bg-right" /> pops out</span>
        <span className="flex items-center gap-1.5"><span className="h-2 w-3 rounded-sm border border-dashed border-white/70" /> screen</span>
      </div>
    </div>
  );
}
