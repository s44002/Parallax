import { motion } from "motion/react";
import { cn } from "./ui";

export function Switch({ checked, onChange, disabled, busy }: { checked: boolean; onChange: (v: boolean) => void; disabled?: boolean; busy?: boolean }) {
  return (
    <button
      role="switch"
      aria-checked={checked}
      disabled={disabled || busy}
      onClick={() => onChange(!checked)}
      className={cn(
        "no-drag relative h-7 w-12 shrink-0 rounded-full p-1 transition-colors duration-300 disabled:opacity-50",
        checked ? "bg-[image:var(--stereo)]" : "bg-white/[0.1]",
      )}
    >
      <motion.span
        layout
        transition={{ type: "spring", stiffness: 600, damping: 32 }}
        className={cn("block h-5 w-5 rounded-full bg-white shadow-md", checked && "ml-auto", busy && "animate-pulse")}
      />
    </button>
  );
}
