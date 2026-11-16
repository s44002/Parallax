import * as RS from "@radix-ui/react-slider";
import { motion } from "motion/react";

export function Slider({
  label,
  hint,
  value,
  onChange,
  onCommit,
  accent = "var(--stereo)",
}: {
  label: string;
  hint: string;
  value: number;
  onChange: (v: number) => void;
  onCommit?: (v: number) => void;
  accent?: string;
}) {
  return (
    <div className="no-drag">
      <div className="mb-3 flex items-baseline justify-between">
        <div>
          <div className="text-[13.5px] font-medium text-white/90">{label}</div>
          <div className="text-[11.5px] text-white/40">{hint}</div>
        </div>
        <motion.div key={Math.round(value)} initial={{ y: -4, opacity: 0.4 }} animate={{ y: 0, opacity: 1 }} className="font-display text-[26px] font-semibold tabular-nums tracking-tight">
          {Math.round(value)}
        </motion.div>
      </div>
      <RS.Root
        className="relative flex h-6 w-full touch-none select-none items-center"
        min={0}
        max={100}
        step={0.5}
        value={[value]}
        onValueChange={([v]) => onChange(v)}
        onValueCommit={([v]) => onCommit?.(v)}
      >
        <RS.Track className="relative h-[6px] grow overflow-hidden rounded-full bg-white/[0.08]">
          <RS.Range className="absolute h-full rounded-full" style={{ background: accent }} />
        </RS.Track>
        <RS.Thumb className="block h-5 w-5 rounded-full border-2 border-white bg-ink-900 shadow-[0_0_0_6px_rgba(255,255,255,0.06),0_4px_18px_rgba(139,123,255,0.6)] outline-none transition-transform hover:scale-110 focus-visible:ring-4 focus-visible:ring-violet/40 active:scale-95" />
      </RS.Root>
    </div>
  );
}
