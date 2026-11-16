import { motion } from "motion/react";

/** Slow, drifting light behind everything; tinted by the current game's art when one is open. */
export function Aurora({ image }: { image?: string | null }) {
  return (
    <div className="pointer-events-none fixed inset-0 overflow-hidden">
      <motion.div
        key={image ?? "none"}
        initial={{ opacity: 0 }}
        animate={{ opacity: image ? 0.35 : 0 }}
        transition={{ duration: 1.2 }}
        className="absolute inset-[-10%] bg-cover bg-center blur-[90px] saturate-150"
        style={{ backgroundImage: image ? `url("${image}")` : undefined }}
      />
      <motion.div
        className="absolute -left-[15%] -top-[25%] h-[70vh] w-[70vh] rounded-full opacity-[0.16] blur-[120px]"
        style={{ background: "var(--color-left)" }}
        animate={{ x: [0, 80, -40, 0], y: [0, 60, 20, 0] }}
        transition={{ duration: 28, repeat: Infinity, ease: "easeInOut" }}
      />
      <motion.div
        className="absolute -right-[10%] top-[20%] h-[65vh] w-[65vh] rounded-full opacity-[0.14] blur-[120px]"
        style={{ background: "var(--color-right)" }}
        animate={{ x: [0, -70, 30, 0], y: [0, -40, 50, 0] }}
        transition={{ duration: 32, repeat: Infinity, ease: "easeInOut" }}
      />
      <motion.div
        className="absolute bottom-[-30%] left-[30%] h-[60vh] w-[60vh] rounded-full opacity-[0.12] blur-[120px]"
        style={{ background: "var(--color-violet)" }}
        animate={{ x: [0, 50, -60, 0] }}
        transition={{ duration: 36, repeat: Infinity, ease: "easeInOut" }}
      />
      <div className="absolute inset-0 bg-[radial-gradient(ellipse_at_top,transparent_0%,rgba(5,5,8,0.6)_60%,rgba(5,5,8,0.95)_100%)]" />
      <div className="grain" />
    </div>
  );
}
