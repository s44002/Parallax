import { Check, FolderOpen, RotateCw } from "lucide-react";
import { AnimatePresence, motion, useSpring, useTransform } from "motion/react";
import { useEffect, useRef, useState } from "react";
import { useStore, type BootStage } from "../lib/store";
import { Logo } from "./Logo";
import { Button, cn } from "./ui";

const STAGES: Record<BootStage, { label: string; floor: number; ceil: number }> = {
  bridge: { label: "Connecting to the 3D engine", floor: 18, ceil: 58 },
  library: { label: "Loading your library", floor: 64, ceil: 94 },
  ready: { label: "Ready", floor: 100, ceil: 100 },
};

const STEPS: { id: string; label: string; doneAt: BootStage[] }[] = [
  { id: "ui", label: "Interface", doneAt: ["bridge", "library", "ready"] },
  { id: "bridge", label: "Engine bridge", doneAt: ["library", "ready"] },
  { id: "library", label: "Game library", doneAt: ["ready"] },
];

const SLOW_AFTER_MS = 9000;

/** Real milestones drive the bar; within a stage it creeps toward a ceiling so it never looks frozen. */
function useProgress(stage: BootStage) {
  const value = useSpring(4, { stiffness: 60, damping: 20 });
  const current = useRef(4);
  useEffect(() => {
    const { floor, ceil } = STAGES[stage];
    current.current = Math.max(current.current, floor);
    value.set(current.current);
    if (stage === "ready") return;
    const id = setInterval(() => {
      current.current += (ceil - current.current) * 0.04;
      value.set(current.current);
    }, 120);
    return () => clearInterval(id);
  }, [stage, value]);
  return value;
}

export function Splash({ onDone }: { onDone: () => void }) {
  const { bootStage, bootError, retryBoot, games } = useStore();
  const progress = useProgress(bootStage);
  const width = useTransform(progress, (v) => `${v}%`);
  const percent = useTransform(progress, (v) => `${Math.round(v)}%`);
  const [slow, setSlow] = useState(false);

  useEffect(() => {
    setSlow(false);
    if (bootStage === "ready") {
      const t = setTimeout(onDone, 650);
      return () => clearTimeout(t);
    }
    const t = setTimeout(() => setSlow(true), SLOW_AFTER_MS);
    return () => clearTimeout(t);
  }, [bootStage, onDone]);

  const status = bootError
    ? "Something went wrong while starting"
    : bootStage === "ready"
      ? `${games.length} ${games.length === 1 ? "game" : "games"} ready`
      : STAGES[bootStage].label;

  return (
    <motion.div
      className="drag fixed inset-0 z-[100] grid place-items-center overflow-hidden bg-ink-950"
      exit={{ opacity: 0, transition: { duration: 0.6, ease: [0.16, 1, 0.3, 1] } }}
    >
      <div className="pointer-events-none absolute left-1/2 top-1/2 h-[520px] w-[520px] -translate-x-1/2 -translate-y-1/2 rounded-full bg-[radial-gradient(circle,rgba(139,123,255,0.16),transparent_65%)] blur-2xl" />

      <motion.div
        className="relative flex w-[340px] flex-col items-center"
        exit={{ scale: 1.04, transition: { duration: 0.6 } }}
      >
        <motion.div initial={{ scale: 0.6, opacity: 0 }} animate={{ scale: 1.8, opacity: 1 }} transition={{ type: "spring", stiffness: 120, damping: 14 }}>
          <Logo size={40} />
        </motion.div>

        <motion.div
          initial={{ opacity: 0, y: 8 }}
          animate={{ opacity: 1, y: 0 }}
          transition={{ delay: 0.15, duration: 0.5 }}
          className="mt-12 font-display text-[22px] font-semibold tracking-tight text-white"
        >
          Parallax
        </motion.div>

        <motion.div initial={{ opacity: 0 }} animate={{ opacity: 1 }} transition={{ delay: 0.25 }} className="mt-8 w-full">
          <div className="mb-2.5 flex items-baseline justify-between text-[12px]">
            <AnimatePresence mode="wait">
              <motion.span
                key={status}
                initial={{ opacity: 0, y: 4 }}
                animate={{ opacity: 1, y: 0 }}
                exit={{ opacity: 0, y: -4 }}
                transition={{ duration: 0.2 }}
                className={cn("font-medium", bootError ? "text-rose-300" : "text-white/70")}
              >
                {status}
              </motion.span>
            </AnimatePresence>
            {!bootError && <motion.span className="tabular-nums text-white/35">{percent}</motion.span>}
          </div>

          <div className="relative h-[3px] w-full overflow-hidden rounded-full bg-white/[0.07]">
            <motion.div
              className={cn("absolute inset-y-0 left-0 rounded-full", bootError ? "bg-rose-400/70" : "bg-gradient-to-r from-left via-violet to-right")}
              style={{ width }}
            />
            {!bootError && bootStage !== "ready" && (
              <motion.div
                className="absolute inset-y-0 w-24 bg-gradient-to-r from-transparent via-white/40 to-transparent"
                animate={{ x: ["-100%", "360%"] }}
                transition={{ duration: 1.6, repeat: Infinity, ease: "easeInOut" }}
              />
            )}
          </div>

          <div className="mt-6 flex justify-between">
            {STEPS.map((s) => {
              const done = s.doneAt.includes(bootStage);
              const active = !done && !bootError && STEPS.find((x) => !x.doneAt.includes(bootStage))?.id === s.id;
              return (
                <div key={s.id} className="flex items-center gap-1.5 text-[11px]">
                  <span
                    className={cn(
                      "grid h-4 w-4 place-items-center rounded-full border transition-colors duration-300",
                      done ? "border-emerald-300/40 bg-emerald-400/15 text-emerald-200" : active ? "border-white/25" : "border-white/10",
                    )}
                  >
                    {done ? (
                      <Check size={10} strokeWidth={3} />
                    ) : active ? (
                      <motion.span className="h-1.5 w-1.5 rounded-full bg-white/70" animate={{ opacity: [0.3, 1, 0.3] }} transition={{ duration: 1.2, repeat: Infinity }} />
                    ) : null}
                  </span>
                  <span className={cn("transition-colors duration-300", done ? "text-white/60" : active ? "text-white/80" : "text-white/30")}>{s.label}</span>
                </div>
              );
            })}
          </div>

          <AnimatePresence>
            {(slow || bootError) && (
              <motion.div
                initial={{ opacity: 0, height: 0 }}
                animate={{ opacity: 1, height: "auto" }}
                exit={{ opacity: 0, height: 0 }}
                className="overflow-hidden"
              >
                <div className="mt-6 rounded-xl border border-white/[0.07] bg-white/[0.03] p-3.5 text-center text-[12px] leading-relaxed text-white/50">
                  {bootError ? (
                    <span className="break-words text-rose-200/80">{bootError}</span>
                  ) : (
                    "This is taking longer than usual. The 3D engine may still be starting."
                  )}
                  <div className="no-drag mt-3 flex justify-center gap-2">
                    <Button variant="glass" className="h-8 px-3 text-[12px]" icon={<RotateCw size={13} />} onClick={retryBoot}>
                      Retry
                    </Button>
                    <Button
                      variant="ghost"
                      className="h-8 px-3 text-[12px]"
                      icon={<FolderOpen size={13} />}
                      onClick={() => window.pywebview?.api?.open_logs?.()}
                    >
                      Open logs
                    </Button>
                  </div>
                </div>
              </motion.div>
            )}
          </AnimatePresence>
        </motion.div>
      </motion.div>
    </motion.div>
  );
}
