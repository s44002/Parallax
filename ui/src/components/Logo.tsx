import { motion } from "motion/react";

/** Two translucent planes, one per eye, that drift apart on hover: the whole product in one mark. */
export function Logo({ size = 34 }: { size?: number }) {
  return (
    <motion.div className="relative" style={{ width: size, height: size }} initial="rest" whileHover="hover" animate="rest">
      <motion.div
        className="absolute inset-0 rounded-[30%] mix-blend-screen"
        style={{ background: "linear-gradient(135deg, var(--color-left), color-mix(in oklab, var(--color-left) 30%, transparent))" }}
        variants={{ rest: { x: -2.5, y: 1.5, rotate: -6 }, hover: { x: -6, y: 3, rotate: -12 } }}
        transition={{ type: "spring", stiffness: 300, damping: 18 }}
      />
      <motion.div
        className="absolute inset-0 rounded-[30%] mix-blend-screen"
        style={{ background: "linear-gradient(315deg, var(--color-right), color-mix(in oklab, var(--color-right) 30%, transparent))" }}
        variants={{ rest: { x: 2.5, y: -1.5, rotate: 6 }, hover: { x: 6, y: -3, rotate: 12 } }}
        transition={{ type: "spring", stiffness: 300, damping: 18 }}
      />
      <div className="absolute inset-[30%] rounded-full bg-white/90 shadow-[0_0_18px_rgba(255,255,255,0.8)]" />
    </motion.div>
  );
}
