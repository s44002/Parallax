# Own weaver: research notes

Goal: Parallax interleaves the left/right images itself instead of BOE's game weaver (ETDX via Lenovo's
GameBridge), so we control eye-position smoothing, boundary handling and calibration.

## Why

`addon/test/weave_test.ps1` (known left/right pattern through Lenovo's GameBridge + ETDX weaver):

- With one eye closed, the other eye's circle stays visible (dimmer) and **flickers**, more with head motion.
- Same with Lenovo's ReShade 6.2 build, and **the same in Lenovo's 3D Media Player** (ETSP path, own weaving),
  so the leak is the panel + BOE's weaving approach, not Parallax.
- Eye-prediction delay (`EyePreDelay.ini`, 0–65) barely changes it; GameBridge only reads two digits of it.
- Static crosstalk cancellation (`parallax/payload/ParallaxDeghost.fx`) shifts the ghost's colour instead of
  removing it, because the leak varies frame to frame with tracking jitter.

## BOE's SDK (from Lenovo 3D Studio's `SOT.dll`, namespace `BOE.SOT`)

Eye tracking + panel access: `Runtime_BOE_18NBSDK_ETSP.dll` (ships in 3D Studio / Model Viewer / Media Player),
cdecl, talks to `BOE3DService` over `\\.\pipe\boe3dservicepipe`:

```c
int  BOE_ET_initET(const char *logpath, int posPredictDelay, int loglevel);   // 1 = ok
void BOE_ET_openET(bool debug);   void BOE_ET_closeET();   void BOE_ET_releaseET();
int  BOE_ET_getEyePoints(float out[9]);      // L xyz, R xyz, middle xyz (camera space, mm)
int  BOE_SP_getDeviceParam(float out[6]);    // pitch, pixel, placeheight, offset, angle(deg), zadd
int  BOE_SP_getWholeMat(float out[6]);       // calibration rot (deg xyz), pos (mm)
int  BOE_SP_getSixthParam(double out[8]);    // refraction-corrected set; [6] == 10000 -> use *_RC shader
void BOE_SP_set3DMode(bool open);  int BOE_SP_get3DMode();   // lens on/off
int  BOE_ET_getPupillaryDistance(float *out); void BOE_ET_setPupillaryDistance(float mm);
int  BOE_ET_get3DMonitorInfo(int *index, int *left, int *right, int *top, int *bottom);
void BOE_ET_setCallback(void (*cb)(int type, int status, float *points, const char *msg));
```

Eye middle used for weaving = `M * (x, y, z, 1)` with `M` from WholeMat (ZYX Euler, see FPCAHelper.GetMat),
then `z += zadd`.

This unit (`addon/weaver/etsp_probe.cpp`, 2026-11-18): pitch 0.161989, pixel 0.100980, placeheight 0.755,
offset 0.000586, angle 9.066197°, zadd 0.36; WholeMat all zero (identity); SixthParam all zero (standard shader).
One lens = 0.162 / 0.101 = 1.60 px = 4.8 subpixels, i.e. ~2.4 subpixels per eye: a very tight 2-view design.
Tracked eyes ~540–590 mm away, eye spacing ~64 mm (matches the IPD calibration).

## Weaving shader

Stored in `StandaloneWindows64ShadersCSharp.cs` / `AndroidShadersCSharp.cs` as a UnityFS bundle written as
`"85_110_..."`. Extract with the scratch `unityfs_extract.py` (LZ4/LZMA UnityFS parser) and disassemble the
Windows DXBC with `dxbc_disasm.py` (`D3DDisassemble`).

Android GLSL (simplified model) per subpixel (R,G,B at x*pixel - {5/6, 1/2, 1/6}*pixel):

```
ex   = Position.x + Position.y / tan(90° - angle)          // eye x moved along the slant
H    = placeheight + Position.z
P    = H * pitch / Position.z                               // lens pitch projected from the eye
ex2  = ex + (offset - ex) * H / Position.z
s    = tan(angle) * pixel * (y - Height/2) + Width*pixel/2 + ex2 - P/2
f    = frac((subpixel_x + P - P * frac(s / P)) / P)
view = f < 0.5 ? first : second                              // hard switch, no blending
```

Windows `dynamicinterweaving_eye.compute` (cs_5_0, ~800 instructions) is more complete: per-pixel ray from the
eye with **refraction through the cover glass** (`0.659718` = 1/1.516, `0.758` thickness-like constant),
3x3 box-filtered texture sampling (`0.111111` weights), separate Left/Right textures and NLayoutMode
(Normal/Reverse; BOE.SOT defaults to Reverse). To be translated back to HLSL before reuse.

## Results so far (2026-11-18, `own_weave_test.cpp`, judged by the user on the panel)

- `weave.hlsl` matches BOE's original RC shader (max diff 0.0095, `compare_boe.cpp`).
- This unit needs the refraction set (SixthParam[6] = 10000) and a 0.36 zadd; WholeMat camera pos
  (-9.7, 130.8, 1.1) mm, rot (-0.64, -0.11, -0.16) deg (read after a short wait).
- Orientation: pixel x as-is, pixel y flipped (`YSign = -1`); combos 3 and 7 (eye order) looked best.
- At BOE-exact settings the leak looks like Lenovo's (dim but visible other-eye image, flicker); eye
  smoothing alone made no visible difference.
- User-tuned: distance correction **1.06** (scale eye position along the camera ray), alignment
  (phase) **+0.04**, guard strength (band) **0.25**. Result: haze darker than Lenovo's and without the
  "cloud", but **only mildly better**; residual haze tinted red on the right, blue on the left (per-subpixel
  phase still varies across x).
- A grey "cloud" that moved between screen halves as phase changed was the tell for the distance error.

### Phase map, first run (2026-11-19, click-the-darkest-bar, 3x3 groups x 8 bars, 2 rounds)

Settings: dist 1.00, global phase 0, smoothing 2, combo 3. Eye at about (-24, 122, 577) mm.
Best phase per group (rows top to bottom, columns left to right; fine-round bar step 0.031):

```
-0.047  +0.047  +0.078
-0.078  +0.047  +0.078
+0.016  -0.016  +0.016
```

- The user judged it **darker with the map applied** (M toggle) and the calibrated weave **darker than
  Lenovo's** in the circle A/B. This is the first clear win over BOE's weaving.
- Shape: about +0.15 phase per screen width (left to right) in the top two rows, which is the signature of an
  eye-distance (or pitch) error. Bottom row is flat near 0. Mean +0.016, vertical trend small (-0.02).
  The residuals of a plane fit are about +/-0.04, roughly one fine bar, so the noise level is similar.
- Group 3 (top right) landed on the edge of its fine range in round 2 (bar 0), so that value may be clipped.
- Geometry fit of this map (`own_weave_test.exe fit -23.8 121.9 576.9 <9 values>`): **distance scale k = 1.056**,
  slant change ~0, c = +0.023, rms 0.032 (offset-only rms 0.051). That matches the user's independent
  by-eye best of 1.06, so the eye tracker probably underestimates distance by ~5-6% (an IPD/face-size
  assumption would do this). A lens-pitch scale (s = 0.999938) fits equally well at one distance; the
  "check while moving" step (settings 3 vs 4) tells them apart. The bottom row fits worst.
- **Second run (same day)**: map `-0.078 +0.047 +0.109 | -0.078 +0.016 +0.078 | +0.016 -0.016 +0.016`,
  within one fine bar of run 1 everywhere, so the clicking is repeatable. Fit k = 1.072, rms 0.027.
  Both runs averaged: **k = 1.061**, c = +0.021, slant change ~0. Saved to
  `%LOCALAPPDATA%\Parallax\weaver_calibration.ini` (distance_scale, phase, per-area detail, map).
- User verdict while moving: the fitted settings (distance and lens spacing) beat both OFF and the static
  click map. Distance and spacing looked the same, but at one head angle the distance fit made the ghost
  circle completely black. So the distance model is the one to keep.
- Systematic misfit in both runs: the bottom row is flat (the model expects a left-to-right slope), so bottom
  left reads about +0.06 against the model. The "FIT + DETAIL" setting adds the leftover per area as a
  fixed screen-space touch-up on top of the head-tracked fit.
- Settings 3 (fit) and 4 (fit + detail) looked the same while moving. The user's description: "based on angle
  everything changes"; with the head to the left, haze comes from a top corner on the left side; to the right it
  is even. So the remaining error is **head-position dependent**, not a fixed screen pattern.
- **Third run, laptop off its stand, centred, farther away** (eye ~(15, 113, 620) mm vs ~(0, 115, 550) on the
  stand). Map `+0.047 +0.047 +0.141 | -0.047 +0.047 +0.172 | -0.016 -0.016 +0.047`. Fit **k = 1.064**,
  dAngle +0.005, **c = +0.068**, rms 0.031. The distance scale is the same as on the stand (1.056 / 1.072 / 1.064)
  at a different distance, so k is solid. But the overall phase **c moved from about +0.02 to +0.07**: this is
  the head-dependent part.
- The leftover per-area detail only partly repeats between sessions (middle-left about -0.04, bottom-left
  +0.04 to +0.06, bottom-right about -0.035 in both), so it is part panel and part noise.
- Saved calibration is now the off-stand run; the on-stand one is in `weaver_calibration.on-stand.ini`.
  Run logs are in `.build/own-weave/run-*.log`.
- **Next:** calibrate at several head positions (centre, about a head-width left, right; the user stopped
  before the left run) and fit how c varies with the eye position. Candidates: lateral bias or scale of the
  tracked eye x, camera yaw in WholeMat, or eye-to-lens timing (latency while moving). Then put the result
  into the game add-on.
- Open: is it repeatable (run again), and can a geometry fit (distance factor + phase offset, perhaps
  slant) replace the per-position map so the correction holds when the head moves?

## Plan

1. Translate the Windows compute shader to readable HLSL; reproduce BOE's output exactly in the test host
   (A/B by eye against 3D Media Player: should look identical, leak included).
2. Add what BOE lacks: eye smoothing (One-Euro filter), guard band at view boundaries, live offset fine-tune.
3. Re-run the weave test pattern with the user.
4. If clearly better: weave inside Parallax's ReShade add-on instead of GameBridge (needs `set3DMode` +
   eye tracking from ETSP, no Game Engine beacon).
