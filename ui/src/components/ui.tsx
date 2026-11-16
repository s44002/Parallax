import { clsx } from "clsx";
import { motion, type HTMLMotionProps } from "motion/react";
import type { ReactNode } from "react";

export const cn = clsx;

type Variant = "primary" | "glass" | "ghost" | "danger";

const variants: Record<Variant, string> = {
  primary: "bg-white text-ink-950 hover:bg-white/90 shadow-[0_10px_40px_-12px_rgba(255,255,255,0.45)]",
  glass: "glass text-white/90 hover:text-white hover:bg-white/[0.08]",
  ghost: "text-white/60 hover:text-white hover:bg-white/[0.06]",
  danger: "text-rose-300/90 hover:text-rose-200 hover:bg-rose-500/10 border border-rose-400/15",
};

export function Button({
  variant = "glass",
  className,
  children,
  icon,
  ...props
}: HTMLMotionProps<"button"> & { variant?: Variant; icon?: ReactNode; children?: ReactNode }) {
  return (
    <motion.button
      whileHover={{ y: -1 }}
      whileTap={{ scale: 0.97 }}
      transition={{ type: "spring", stiffness: 500, damping: 30 }}
      className={cn(
        "no-drag inline-flex h-10 items-center justify-center gap-2 rounded-xl px-4 text-[13px] font-medium tracking-tight transition-colors disabled:pointer-events-none disabled:opacity-40",
        variants[variant],
        className,
      )}
      {...props}
    >
      {icon}
      {children}
    </motion.button>
  );
}

export function Kbd({ children }: { children: ReactNode }) {
  return (
    <kbd className="inline-flex h-6 min-w-6 items-center justify-center rounded-md border border-white/10 border-b-white/5 bg-gradient-to-b from-white/[0.09] to-white/[0.03] px-1.5 font-sans text-[11px] font-semibold text-white/80 shadow-[0_2px_0_rgba(0,0,0,0.5)]">
      {children}
    </kbd>
  );
}

type Tone = "neutral" | "live" | "installed" | "warn" | "muted";

const tones: Record<Tone, string> = {
  neutral: "bg-white/[0.07] text-white/75 border-white/10",
  live: "bg-emerald-400/15 text-emerald-200 border-emerald-300/25",
  installed: "bg-violet/15 text-[#cfc8ff] border-violet/30",
  warn: "bg-amber-400/12 text-amber-200 border-amber-300/25",
  muted: "bg-black/40 text-white/55 border-white/10",
};

export function Badge({ tone = "neutral", children, pulse }: { tone?: Tone; children: ReactNode; pulse?: boolean }) {
  return (
    <span className={cn("inline-flex items-center gap-1.5 rounded-full border px-2.5 py-1 text-[11px] font-medium backdrop-blur-md", tones[tone])}>
      {pulse && (
        <span className="relative flex h-1.5 w-1.5">
          <span className="absolute inline-flex h-full w-full animate-ping rounded-full bg-current opacity-60" />
          <span className="relative inline-flex h-1.5 w-1.5 rounded-full bg-current" />
        </span>
      )}
      {children}
    </span>
  );
}

export function SectionLabel({ children }: { children: ReactNode }) {
  return <div className="mb-3 text-[11px] font-semibold uppercase tracking-[0.18em] text-white/35">{children}</div>;
}
