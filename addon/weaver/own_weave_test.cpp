// Parallax own-weaver test: weaves a known left/right pattern with weave.hlsl, using BOE's eye tracking and
// panel calibration directly (Runtime_BOE_18NBSDK_ETSP.dll), no ReShade or GameBridge involved.
//
// Pattern (same as the GameBridge weave test): left eye = cyan circle (left), right eye = magenta circle (right),
// both eyes = white cross and a yellow square floating in front. HUD rows at the top (both eyes):
//   white dots   = orientation combo 1..8 (x direction, y direction, eye order)
//   green dots   = eye smoothing 0 (off), 1 (light), 2 (strong)
//   red square   = BOE-exact mode (smoothing off, no phase shift, BOE band, no guard)
//   cyan marker  = phase shift on a bar (centre = 0)
//   yellow bar   = cross-fade band width; magenta when the guard (darkening) is on
//
// Keys: P pattern (circles / leak: left black + right white / leak: left white + right black)
//       E eye order   C next orientation combo (default 3: x normal, y flipped, as found on this panel)
//       S smoothing   B BOE-exact on/off   Left/Right phase shift
//       Up/Down band width   G guard on/off   Esc: quit (a click only focuses the window)
// Every change and periodic eye statistics go to own_weave_test.log next to the exe.
#include <Windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <share.h>
#include <string>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "gdi32.lib")
#include <vector>

namespace
{
	FILE *g_log = nullptr;
	void wlog(const char *fmt, ...)
	{
		if (!g_log) return;
		va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
		fputc('\n', g_log); fflush(g_log);
	}

	// ---- BOE ETSP (signatures from BOE.SOT EyeTrackingManager) ----
	struct Etsp
	{
		HMODULE dll = nullptr;
		int (__cdecl *initET)(const char *, int, int) = nullptr;
		void (__cdecl *openET)(bool) = nullptr;
		void (__cdecl *closeET)() = nullptr;
		void (__cdecl *releaseET)() = nullptr;
		int (__cdecl *getEyePoints)(float *) = nullptr;
		int (__cdecl *getDeviceParam)(float *) = nullptr;
		int (__cdecl *getWholeMat)(float *) = nullptr;
		int (__cdecl *getSixthParam)(double *) = nullptr;
		void (__cdecl *set3DMode)(bool) = nullptr;

		bool load(const char *dir)
		{
			SetDllDirectoryA(dir);
			std::string p = std::string(dir) + "\\Runtime_BOE_18NBSDK_ETSP.dll";
			dll = LoadLibraryA(p.c_str());
			if (!dll) return false;
			initET = (decltype(initET))GetProcAddress(dll, "BOE_ET_initET");
			openET = (decltype(openET))GetProcAddress(dll, "BOE_ET_openET");
			closeET = (decltype(closeET))GetProcAddress(dll, "BOE_ET_closeET");
			releaseET = (decltype(releaseET))GetProcAddress(dll, "BOE_ET_releaseET");
			getEyePoints = (decltype(getEyePoints))GetProcAddress(dll, "BOE_ET_getEyePoints");
			getDeviceParam = (decltype(getDeviceParam))GetProcAddress(dll, "BOE_SP_getDeviceParam");
			getWholeMat = (decltype(getWholeMat))GetProcAddress(dll, "BOE_SP_getWholeMat");
			getSixthParam = (decltype(getSixthParam))GetProcAddress(dll, "BOE_SP_getSixthParam");
			set3DMode = (decltype(set3DMode))GetProcAddress(dll, "BOE_SP_set3DMode");
			return initET && openET && getEyePoints && getDeviceParam && getWholeMat && getSixthParam && set3DMode;
		}
	};

	struct Lens { float pitch, pixel, placeheight, offset, angle, zadd; float rot[3], pos[3]; };

	// BOE.SOT FPCAHelper.GetMat: rotation (deg, x/y/z) + translation, applied to the camera-space middle eye
	void calib_eye(const Lens &c, const float in[3], float out[3])
	{
		const double a = c.rot[0] * 3.14159265358979 / 180, b = c.rot[1] * 3.14159265358979 / 180, g = c.rot[2] * 3.14159265358979 / 180;
		const double cg = cos(g), sg = sin(g), cb = cos(b), sb = sin(b), ca = cos(a), sa = sin(a);
		const double m[3][3] = {
			{ cg * cb, cg * sb * sa - sg * ca, cg * sb * ca + sg * sa },
			{ sg * cb, sg * sb * sa + cg * ca, sg * sb * ca - cg * sa },
			{ -sb, cb * sa, cb * ca } };
		for (int i = 0; i < 3; ++i)
			out[i] = float(m[i][0] * in[0] + m[i][1] * in[1] + m[i][2] * in[2] + c.pos[i]);
		out[2] += c.zadd;
	}

	// One Euro filter (Casiez et al.): smooths jitter at rest, follows quickly when moving
	struct OneEuro
	{
		double min_cutoff = 1, beta = 0, d_cutoff = 1, x = 0, dx = 0; bool init = false;
		static double alpha(double cutoff, double dt) { const double tau = 1.0 / (2 * 3.14159265358979 * cutoff); return 1.0 / (1.0 + tau / dt); }
		double filter(double v, double dt)
		{
			if (!init) { init = true; x = v; dx = 0; return v; }
			const double raw_dx = (v - x) / dt;
			dx += alpha(d_cutoff, dt) * (raw_dx - dx);
			const double cutoff = min_cutoff + beta * fabs(dx);
			x += alpha(cutoff, dt) * (v - x);
			return x;
		}
	};

	// phase -0.02 and guard 0.25 were the user's best values on 2026-11-18
	struct Settings { int combo = 2; int pattern = 0; int smoothing = 1; bool boe_exact = false; float phase = -0.02f; float band = 0.05f; bool guard = false;
		float dist = 1.0f;   // scales the eye position along the line to the camera (distance estimate correction)
		float yoff = 0.0f;   // eye height correction, mm
	};

	bool g_quit = false;
	Settings g_set;
	int g_step = 0;            // guided walkthrough: 0 intro, 1 coarse map, 2 fine map, 3 check correction, 4 compare
	bool g_text_dirty = true;
	bool g_need_all = false;   // user pressed Enter before picking every group
	int g_W = 0, g_H = 0;

	// Phase-map calibration: 3x3 groups of 8 bars across the screen; with the right eye closed the user clicks
	// the darkest bar in each group, giving the best lens phase at 9 places (coarse round, then fine).
	constexpr int MAP_COLS = 3, MAP_ROWS = 3, MAP_BARS = 8, MAP_GROUPS = MAP_COLS * MAP_ROWS;
	constexpr float MAP_RECT[4] = { 0.03f, 0.31f, 0.97f, 0.98f };
	struct MapState
	{
		int round = 0;                   // 0 none, 1 coarse, 2 fine
		float span = 1.0f;               // phase range covered by one group's bars
		float center[MAP_GROUPS] = {};   // phase at the middle of each group
		int pick[MAP_GROUPS];            // chosen bar per group, -1 = none
		int order[64] = {}, prev[64] = {}; int n_order = 0;   // pick history for undo (group, previous bar)
		float result[MAP_GROUPS] = {}; bool have_result = false;
		float pick_eye[MAP_GROUPS][3] = {};   // eye position (panel space, before corrections) when each group was picked
		MapState() { reset_picks(); }
		void reset_picks() { for (int &p : pick) p = -1; n_order = 0; }
		int picked() const { int n = 0; for (int p : pick) n += p >= 0; return n; }
		float bar_phase(int g, int b) const { return center[g] + (b - (MAP_BARS - 1) * 0.5f) * span / MAP_BARS; }
	} g_map;

	float wrap_half(float x) { return x - floorf(x + 0.5f); }   // to [-0.5, 0.5)
	double wrap_half(double x) { return x - floor(x + 0.5); }

	// Correction applied after the map is measured (cycled with M, or keys 1-4)
	// (A lens-spacing fit is still computed and logged, but on 2026-11-19 it looked identical to the distance fit
	// while moving, so setting 4 is now the distance fit plus the leftover per-area detail.)
	enum Corr { CORR_OFF, CORR_MAP, CORR_FIT_DIST, CORR_FIT_DETAIL, CORR_N };
	const wchar_t *const CORR_NAME[CORR_N] = { L"1  OFF (no correction)", L"2  CLICK MAP (your clicks, as measured)",
		L"3  FIT: DISTANCE (follows your head)", L"4  FIT + DETAIL (distance fit plus a fixed touch-up per area)" };
	float g_resid[9] = {};   // measured map minus the distance fit, per group (CORR_FIT_DETAIL)
	int g_corr = CORR_OFF;

	// Geometry fitted to the clicked map: eye distance scale k (or lens pitch scale s), slant change dA (deg),
	// phase offset c. Unlike the map, these move with the head because the weaver recomputes the rays per frame.
	struct Fit { double k = 1, s = 1, dA = 0, c = 0, rms = 0; };
	Fit g_fit[2];   // 0: distance model, 1: lens-spacing model
	const Lens *g_lens = nullptr;
	float g_eye_base[3] = { 0, 0, 550 };   // smoothed eye, before any correction

	void log_map(const char *what, const float *v);

	// CPU copy of weave.hlsl lens_phase (green subpixel), unwrapped: lens cycles at screen uv (u, v)
	double lens_cycles(double u, double v, const float eye_in[3], double k, double s, double dA)
	{
		const Lens &L = *g_lens;
		const double xs = (g_set.combo & 1) ? -1 : 1, ys = (g_set.combo & 2) ? -1 : 1;
		double e[3];
		for (int i = 0; i < 3; ++i) e[i] = L.pos[i] + k * (eye_in[i] - L.pos[i]);
		const double px = xs * (u - 0.5) * g_W * L.pixel, py = ys * (v - 0.5) * g_H * L.pixel;
		const double dx = e[0] - px, dy = e[1] - py;
		const double d = fmax(sqrt(dx * dx + dy * dy), 1e-4);
		const double dist = sqrt(e[2] * e[2] + d * d);
		const double sg = d / dist * 0.659718;
		const double shift = 0.758 * L.placeheight * sg / sqrt(1.0 - sg * sg);
		const double rx = px + (px < e[0] ? 1.0 : -1.0) * fabs(dx) * shift / d;
		const double ry = py + (py < e[1] ? 1.0 : -1.0) * fabs(dy) * shift / d;
		const double vv = rx - (L.offset - ry * tan((L.angle + dA) * 3.14159265358979 / 180));
		return vv / (L.pitch * s);
	}

	void fit_models()
	{
		double u[MAP_GROUPS], v[MAP_GROUPS], base[MAP_GROUPS];
		for (int g = 0; g < MAP_GROUPS; ++g)
		{
			const int row = g / MAP_COLS, col = g % MAP_COLS;
			u[g] = MAP_RECT[0] + (col + (g_map.pick[g] + 0.5) / MAP_BARS) / MAP_COLS * (MAP_RECT[2] - MAP_RECT[0]);   // picked bar's centre
			v[g] = MAP_RECT[1] + (row + 0.42) / MAP_ROWS * (MAP_RECT[3] - MAP_RECT[1]);
			base[g] = lens_cycles(u[g], v[g], g_map.pick_eye[g], 1, 1, 0);
		}
		// rms of the residual for (k, s, dA), with the best phase offset c in closed form
		auto eval = [&](double k, double s, double dA, double &c) {
			double d[MAP_GROUPS];
			for (int g = 0; g < MAP_GROUPS; ++g) d[g] = g_map.result[g] - (lens_cycles(u[g], v[g], g_map.pick_eye[g], k, s, dA) - base[g]);
			double sum = 0; for (double x : d) sum += wrap_half(x - d[4]);
			c = d[4] + sum / MAP_GROUPS;
			double e2 = 0; for (double x : d) { const double r = wrap_half(x - c); e2 += r * r; }
			return sqrt(e2 / MAP_GROUPS);
		};
		double c0; const double rms0 = eval(1, 1, 0, c0);
		wlog("[fit] offset only: c=%+.3f rms=%.3f", c0, rms0);
		for (int m = 0; m < 2; ++m)
		{
			Fit best; best.rms = 1e9;
			for (int i = 0; i <= 350; ++i)
				for (int j = -50; j <= 50; ++j)
				{
					Fit f; f.dA = j * 0.001;
					if (m == 0) f.k = 0.85 + i * 0.001; else f.s = 0.99965 + i * 0.000002;
					f.rms = eval(f.k, f.s, f.dA, f.c);
					if (f.rms < best.rms) best = f;
				}
			g_fit[m] = best;
			wlog("[fit] %s: k=%.3f s=%.6f dAngle=%+.3f deg c=%+.3f rms=%.3f", m == 0 ? "distance" : "lens spacing", best.k, best.s, best.dA, best.c, best.rms);
			for (int g = 0; g < MAP_GROUPS; ++g)
			{
				const double model = best.c + lens_cycles(u[g], v[g], g_map.pick_eye[g], best.k, best.s, best.dA) - base[g];
				if (m == 0) g_resid[g] = float(wrap_half(g_map.result[g] - model));
				wlog("[fit]   group %d at (%.2f, %.2f) eye (%.0f, %.0f, %.0f): measured %+.3f model %+.3f", g + 1, u[g], v[g],
					g_map.pick_eye[g][0], g_map.pick_eye[g][1], g_map.pick_eye[g][2], g_map.result[g], model);
			}
		}
		log_map("detail", g_resid);
	}

	// Saved calibration (%LOCALAPPDATA%\Parallax\weaver_calibration.ini), so the clicking is needed only once
	std::string calib_path()
	{
		char *base = nullptr; size_t n = 0;
		if (_dupenv_s(&base, &n, "LOCALAPPDATA") != 0 || !base) return {};
		std::string p = std::string(base) + "\\Parallax";
		free(base);
		CreateDirectoryA(p.c_str(), nullptr);
		return p + "\\weaver_calibration.ini";
	}

	void save_calibration()
	{
		FILE *f = nullptr;
		if (fopen_s(&f, calib_path().c_str(), "w") != 0 || !f) { wlog("[calib] save failed"); return; }
		const Fit &d = g_fit[0];
		fprintf(f, "; Parallax weaver calibration (own_weave_test click map + geometry fit)\nversion=1\ncombo=%d\n", g_set.combo);
		fprintf(f, "distance_scale=%.4f\nslant_delta_deg=%.4f\nphase=%.4f\nrms=%.4f\n", d.k, d.dA, d.c, d.rms);
		fprintf(f, "detail="); for (float x : g_resid) fprintf(f, "%.4f ", x); fprintf(f, "\n");
		fprintf(f, "map="); for (float x : g_map.result) fprintf(f, "%.4f ", x); fprintf(f, "\n");
		fclose(f);
		wlog("[calib] saved %s", calib_path().c_str());
	}

	bool load_calibration()
	{
		FILE *f = nullptr;
		if (fopen_s(&f, calib_path().c_str(), "r") != 0 || !f) return false;
		char line[512]; int got = 0;
		while (fgets(line, sizeof line, f))
		{
			Fit &d = g_fit[0]; int combo;
			if (sscanf_s(line, "combo=%d", &combo) == 1) { g_set.combo = combo; got |= 1; }
			else if (sscanf_s(line, "distance_scale=%lf", &d.k) == 1) got |= 2;
			else if (sscanf_s(line, "slant_delta_deg=%lf", &d.dA) == 1) got |= 4;
			else if (sscanf_s(line, "phase=%lf", &d.c) == 1) got |= 8;
			else if (sscanf_s(line, "rms=%lf", &d.rms) == 1) {}
			else
			{
				float *dst = strncmp(line, "detail=", 7) == 0 ? g_resid : strncmp(line, "map=", 4) == 0 ? g_map.result : nullptr;
				if (!dst) continue;
				const char *s = strchr(line, '=') + 1; char *end = nullptr; int k = 0;
				for (; k < 9; ++k) { dst[k] = strtof(s, &end); if (end == s) break; s = end; }
				if (k == 9) got |= dst == g_resid ? 16 : 32;
			}
		}
		fclose(f);
		return got == 63;
	}

	void log_map(const char *what, const float *v)
	{
		wlog("[%s] %+.3f %+.3f %+.3f | %+.3f %+.3f %+.3f | %+.3f %+.3f %+.3f", what, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
	}

	void log_settings(const char *why)
	{
		wlog("[%s] dist=%.2f yoff=%.0f pattern=%d combo=%d (xs=%d ys=%d reverse=%d) smoothing=%d boe_exact=%d phase=%.3f band=%.3f guard=%d", why,
			g_set.dist, g_set.yoff, g_set.pattern, g_set.combo + 1, (g_set.combo & 1) ? -1 : 1, (g_set.combo & 2) ? -1 : 1, (g_set.combo & 4) ? 0 : 1,
			g_set.smoothing, g_set.boe_exact, g_set.phase, g_set.band, g_set.guard);
	}

	LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
	{
		switch (m)
		{
		case WM_DESTROY: PostQuitMessage(0); return 0;
		case WM_LBUTTONDOWN:
			SetForegroundWindow(h); SetFocus(h);
			if (g_map.round > 0 && g_W > 0)
			{
				const float u = float(short(LOWORD(l)) + 0.5f) / g_W, v = float(short(HIWORD(l)) + 0.5f) / g_H;
				const float qx = (u - MAP_RECT[0]) / (MAP_RECT[2] - MAP_RECT[0]), qy = (v - MAP_RECT[1]) / (MAP_RECT[3] - MAP_RECT[1]);
				if (qx >= 0 && qx < 1 && qy >= 0 && qy < 1)
				{
					const int g = int(qy * MAP_ROWS) * MAP_COLS + int(qx * MAP_COLS);
					const int bar = int((qx * MAP_COLS - floorf(qx * MAP_COLS)) * MAP_BARS);
					if (g_map.n_order < 64) { g_map.order[g_map.n_order] = g; g_map.prev[g_map.n_order] = g_map.pick[g]; ++g_map.n_order; }
					g_map.pick[g] = bar;
					for (int i = 0; i < 3; ++i) g_map.pick_eye[g][i] = g_eye_base[i];
					wlog("[pick] round %d group %d bar %d phase %+.3f eye (%.1f, %.1f, %.1f)", g_map.round, g + 1, bar, g_map.bar_phase(g, bar),
						g_eye_base[0], g_eye_base[1], g_eye_base[2]);
					g_need_all = false; g_text_dirty = true;
				}
			}
			return 0;
		case WM_RBUTTONDOWN:   // undo the last pick
			if (g_map.round > 0 && g_map.n_order > 0)
			{
				--g_map.n_order;
				const int g = g_map.order[g_map.n_order];
				g_map.pick[g] = g_map.prev[g_map.n_order];
				wlog("[undo] group %d -> bar %d", g + 1, g_map.pick[g]); g_text_dirty = true;
			}
			return 0;
		case WM_KEYDOWN:
			// During the guided calibration only the keys it names do anything (no stray tuning keys)
			if (g_step < 4 && w != VK_ESCAPE && w != VK_RETURN && !(g_step == 3 && (w == 'M' || (w >= '1' && w <= '4'))) && !(g_step == 0 && w == 'L'))
				return 0;
			if (g_step == 0 && w == 'L')
			{   // reuse the saved calibration: straight to the moving check
				g_set = Settings(); g_set.phase = 0; g_set.smoothing = 2;
				g_map = MapState();
				if (!load_calibration()) { wlog("[calib] load failed"); g_text_dirty = true; return 0; }
				g_map.have_result = true; g_corr = CORR_FIT_DIST; g_set.pattern = 1; g_step = 3;
				wlog("[calib] loaded k=%.3f dA=%+.3f c=%+.3f", g_fit[0].k, g_fit[0].dA, g_fit[0].c);
				log_map("map", g_map.result); log_map("detail", g_resid); log_settings("step");
				g_text_dirty = true; return 0;
			}
			switch (w)
			{
			case VK_ESCAPE: g_quit = true; break;
			case VK_RETURN:
				if ((g_step == 1 || g_step == 2) && g_map.picked() < MAP_GROUPS) { g_need_all = true; break; }
				if (g_step == 0)
				{   // coarse round: plain BOE geometry, each group's 8 bars span a whole lens
					g_set = Settings(); g_set.phase = 0; g_set.smoothing = 2;
					g_map = MapState(); g_map.round = 1; g_map.span = 1.0f;
					g_set.pattern = 3;
				}
				else if (g_step == 1)
				{   // fine round: a quarter lens around each coarse pick
					for (int g = 0; g < MAP_GROUPS; ++g) g_map.center[g] = g_map.bar_phase(g, g_map.pick[g]);
					log_map("coarse", g_map.center);
					g_map.reset_picks(); g_map.round = 2; g_map.span = 0.25f;
				}
				else if (g_step == 2)
				{   // result, unwrapped around the centre group so the bilinear map has no 0/1 jumps
					float r[MAP_GROUPS];
					for (int g = 0; g < MAP_GROUPS; ++g) r[g] = wrap_half(g_map.bar_phase(g, g_map.pick[g]));
					for (int g = 0; g < MAP_GROUPS; ++g) g_map.result[g] = r[4] + wrap_half(r[g] - r[4]);
					log_map("map", g_map.result);
					g_map.have_result = true; g_map.round = 0;
					fit_models();
					save_calibration();
					g_corr = CORR_OFF;
					g_set.pattern = 1;
				}
				else if (g_step == 3) { g_set.pattern = 0; g_set.guard = true; g_set.band = 0.25f; }
				if (g_step < 4) ++g_step;
				wlog("step %d", g_step); log_settings("step"); break;
			case 'M': if (g_map.have_result) { g_corr = (g_corr + 1) % CORR_N; wlog("[corr] %d", g_corr + 1); } break;
			case '1': case '2': case '3': case '4':
				if (g_map.have_result) { g_corr = int(w - '1'); wlog("[corr] %d", g_corr + 1); } break;
			case 'C': g_set.combo = (g_set.combo + 1) % 8; log_settings("combo"); break;
			case 'E': g_set.combo ^= 4; log_settings("eye_order"); break;
			case 'P': g_set.pattern = (g_set.pattern + 1) % 3; log_settings("pattern"); break;
			case 'S': g_set.smoothing = (g_set.smoothing + 1) % 3; log_settings("smoothing"); break;
			case 'B': g_set.boe_exact = !g_set.boe_exact; log_settings("boe_exact"); break;
			case 'G': g_set.guard = !g_set.guard; log_settings("guard"); break;
			case VK_LEFT: g_set.phase -= 0.02f; log_settings("phase"); break;
			case VK_RIGHT: g_set.phase += 0.02f; log_settings("phase"); break;
			case VK_UP: g_set.guard = true; g_set.band = fminf(0.25f, g_set.band + 0.01f); log_settings("band"); break;
			case VK_DOWN: g_set.band = fmaxf(0.01f, g_set.band - 0.01f); log_settings("band"); break;
			}
			g_text_dirty = true;
			return 0;
		}
		return DefWindowProcW(h, m, w, l);
	}

	// Side-by-side test pattern + HUD (identical in both eyes)
	const char PATTERN_HLSL[] = R"(
cbuffer Hud : register(b0) { float Combo, Smoothing, BoeExact, Phase, Band, Guard, Aspect, Pattern; float TextFrac, h1, h2, h3; float4 Grid; float4 Rect; float4 Picks[3]; };
Texture2D Text : register(t0);
SamplerState Linear : register(s0);
float pick_of(int i) { return Picks[i >> 2][i & 3]; }
float box(float2 p, float2 h) { return all(abs(p) < h) ? 1.0 : 0.0; }
float4 main(float4 vpos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	const bool right = uv.x >= 0.5;
	const float2 e = float2(frac(uv.x * 2.0), uv.y);
	const float2 p = float2((e.x - 0.5) * Aspect, e.y - 0.5);
	float3 col = float3(0.03, 0.03, 0.05);
	const float2 c = right ? float2(0.42, -0.05) : float2(-0.42, -0.05);
	if (length(p - c) < 0.17) col = right ? float3(1.0, 0.25, 0.85) : float3(0.25, 0.9, 1.0);
	if (box(p - float2(0, -0.05), float2(0.004, 0.07)) + box(p - float2(0, -0.05), float2(0.07, 0.004)) > 0) col = 1.0;
	const float disparity = 0.0125;
	if (box(p - float2(right ? -disparity : disparity, 0.30), float2(0.07, 0.07)) > 0) col = float3(1.0, 0.82, 0.2);
	// Leak screens: one eye pure black, the other pure white; the haze seen in the black eye is the leak
	if (Pattern > 0.5 && Pattern < 2.5) col = (Pattern < 1.5) == right ? 1.0 : 0.0;
	// Mapping bars: right eye sees white bars on black, left eye sees black; the glow seen with the left eye is
	// the leak, and the weaver gives every bar a different lens phase. Pick markers and group separators: both eyes.
	if (Pattern > 2.5)
	{
		col = 0.0;
		const float2 q = (e - Rect.xy) / (Rect.zw - Rect.xy);
		if (all(q >= 0.0) && all(q < 1.0))
		{
			const int cols = (int)Grid.y, rows = (int)Grid.z;
			const float2 cell = frac(q * float2(cols, rows));
			const int g = (int)(q.y * rows) * cols + (int)(q.x * cols);
			const float bx = cell.x * Grid.w;
			const int bar = (int)bx;
			const float in_bar = frac(bx);
			if (right && in_bar > 0.14 && in_bar < 0.86 && cell.y > 0.06 && cell.y < 0.78) col = 1.0;
			if (pick_of(g) == bar && in_bar > 0.30 && in_bar < 0.70 && cell.y > 0.82 && cell.y < 0.90) col = 1.0;
			if (cell.y > 0.95 && cell.y < 0.962 && cell.x > 0.02 && cell.x < 0.98) col = 0.35;
		}
	}
	// Instructions (same in both eyes): white text on a dark band at the top
	if (e.y < TextFrac)
	{
		const float m = Text.Sample(Linear, float2(e.x, e.y / TextFrac)).g;
		col = lerp(col * 0.10, float3(1.0, 1.0, 1.0), m);
	}
	return float4(col, 1.0);
}
)";

	const char FULLSCREEN_VS[] = R"(
void main(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD)
{
	uv = float2(id == 1 ? 2.0 : 0.0, id == 2 ? 2.0 : 0.0);
	pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}
)";

	ID3DBlob *compile(const char *src, size_t len, const char *profile, const char *name)
	{
		ID3DBlob *code = nullptr, *err = nullptr;
		if (FAILED(D3DCompile(src, len, name, nullptr, nullptr, "main", profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err)))
		{
			wlog("compile %s failed: %s", name, err ? (const char *)err->GetBufferPointer() : "?");
			return nullptr;
		}
		return code;
	}

	std::string read_file(const std::string &path)
	{
		std::string s; FILE *f = nullptr;
		if (fopen_s(&f, path.c_str(), "rb") == 0 && f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); }
		return s;
	}

	struct alignas(16) WeaveCB { float pixel, placeheight, pitch, angle, offset, width, height, reverse, eye[3], band, xsign, ysign, phase, guard;
		float map_grid[4], map_rect[4], map_span[4], map_values[12]; };
	struct alignas(16) HudCB { float combo, smoothing, boe_exact, phase, band, guard, aspect, pattern, text_frac, h1, h2, h3; float grid[4], rect[4], picks[12]; };

	std::wstring step_text()
	{
		wchar_t b[1024];
		switch (g_step)
		{
		case 0: swprintf_s(b, L"PARALLAX 3D CALIBRATION\nSit the way you normally play and keep roughly still.\nENTER: calibrate (close your RIGHT eye, click the darkest bar in each of 9 groups, twice)\n%s     (ESC quits at any time)",
			GetFileAttributesA(calib_path().c_str()) != INVALID_FILE_ATTRIBUTES ? L"L: use your SAVED calibration (skips the clicking)" : L""); break;
		case 1: case 2:
			swprintf_s(b, L"ROUND %d of 2  —  CLICK THE DARKEST BAR IN EACH GROUP\nClose your RIGHT eye. You see 9 groups of 8 faintly glowing bars (the glow is the leak).\nIn every group, click the bar that is closest to BLACK. A dot marks your choice; click again to change it.\nRight-click undoes.   Groups done: %d of 9.   %s",
				g_step, g_map.picked(), g_need_all ? L"Pick all 9 groups, then press ENTER." : (g_map.picked() == MAP_GROUPS ? L"All done — press ENTER." : L""));
			break;
		case 3: swprintf_s(b, L"CHECK WHILE MOVING  —  Right eye closed. Black screen; any grey haze is the leak.\nNow showing:   %s\nPress M for the next setting (4 in total). For each one: sit normally, lean closer, lean back, move your head left and right.\nWhich number stays DARKEST while you move?  Remember it, then press ENTER.", CORR_NAME[g_corr]); break;
		default:
			if (g_set.boe_exact) swprintf_s(b, L"LAST STEP  —  COMPARE WITH LENOVO\nThe circles are back.  Tap B to switch.   Now showing:  LENOVO’s weaving\nCheck with one eye closed, then the other: which shows the faint second circle less?\nPress ESC to finish.");
			else swprintf_s(b, L"LAST STEP  —  COMPARE WITH LENOVO\nThe circles are back.  Tap B to switch.   Now showing:  PARALLAX, setting %s\nCheck with one eye closed, then the other: which shows the faint second circle less?   (M / 1-4 change the setting)\nPress ESC to finish.", CORR_NAME[g_corr]);
			break;
		}
		return b;
	}

	// Renders the step text with GDI into a BGRA buffer (white on black, centred)
	void render_text(const std::wstring &text, int w, int h, std::vector<unsigned char> &out)
	{
		BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
		bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
		void *bits = nullptr;
		HDC dc = CreateCompatibleDC(nullptr);
		HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		HGDIOBJ old_bmp = SelectObject(dc, bmp);
		HFONT font = CreateFontW(-(h / 9), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
		HGDIOBJ old_font = SelectObject(dc, font);
		RECT rc = { w / 20, h / 14, w - w / 20, h };
		RECT all = { 0, 0, w, h };
		FillRect(dc, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
		SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
		DrawTextW(dc, text.c_str(), -1, &rc, DT_CENTER | DT_WORDBREAK);
		GdiFlush();
		out.assign((unsigned char *)bits, (unsigned char *)bits + size_t(w) * h * 4);
		SelectObject(dc, old_font); DeleteObject(font);
		SelectObject(dc, old_bmp); DeleteObject(bmp); DeleteDC(dc);
	}
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int)
{
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string dir(exe); dir = dir.substr(0, dir.find_last_of('\\') + 1);
	g_log = _fsopen((dir + "own_weave_test.log").c_str(), "w", _SH_DENYNO);  // shared: readable while running
	const long run_s = (cmd && *cmd) ? wcstol(cmd, nullptr, 10) : 0;   // optional auto-quit (smoke tests)

	Etsp et;
	if (!et.load("C:\\Program Files\\Lenovo\\Lenovo 3D Studio\\3D Studio\\3DStudio_Data\\Plugins\\x86_64")) { wlog("ETSP load failed (%lu)", GetLastError()); return 1; }
	char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp);
	wlog("initET=%d", et.initET(tmp, 60, 0));
	et.openET(false);

	// Panel calibration (arrives over the serial link a moment after init)
	float dev[6] = {}, whole[6] = {}; double sixth[8] = {};
	for (int i = 0; i < 60; ++i)
	{
		et.getDeviceParam(dev); et.getWholeMat(whole); et.getSixthParam(sixth);
		const bool whole_ok = whole[0] != 0 || whole[1] != 0 || whole[2] != 0 || whole[3] != 0 || whole[4] != 0 || whole[5] != 0;
		if (dev[0] != 0 && whole_ok && sixth[6] != 0) break;
		Sleep(100);
	}
	Lens lens = { dev[0], dev[1], dev[2], dev[3], dev[4], dev[5], { whole[0], whole[1], whole[2] }, { whole[3], whole[4], whole[5] } };
	const bool rc = sixth[6] == 10000.0;
	if (rc) { lens.pitch = float(sixth[0]); lens.pixel = float(sixth[1]); lens.placeheight = float(sixth[2]); lens.angle = float(sixth[3]); lens.offset = float(sixth[4]); }
	wlog("lens%s: pitch=%.6f pixel=%.6f placeheight=%.4f offset=%.6f angle=%.5f zadd=%.3f rot=(%.4f,%.4f,%.4f) pos=(%.3f,%.3f,%.3f)",
		rc ? " (refraction set)" : "", lens.pitch, lens.pixel, lens.placeheight, lens.offset, lens.angle, lens.zadd,
		lens.rot[0], lens.rot[1], lens.rot[2], lens.pos[0], lens.pos[1], lens.pos[2]);
	if (lens.pitch == 0) { wlog("no lens calibration; aborting"); return 2; }
	g_lens = &lens;
	// Offline check: own_weave_test.exe fit eye_x eye_y eye_z v1..v9  (fits a logged map, no window)
	if (cmd && wcsncmp(cmd, L"fit", 3) == 0)
	{
		const wchar_t *s = cmd + 3; wchar_t *end = nullptr;
		float e[3]; for (float &x : e) { x = wcstof(s, &end); s = end; }
		g_W = GetSystemMetrics(SM_CXSCREEN); g_H = GetSystemMetrics(SM_CYSCREEN);
		for (int g = 0; g < MAP_GROUPS; ++g) { g_map.result[g] = wcstof(s, &end); s = end; g_map.pick[g] = MAP_BARS / 2; for (int i = 0; i < 3; ++i) g_map.pick_eye[g][i] = e[i]; }
		fit_models();
		if (wcsstr(cmd, L"save")) save_calibration();   // "fit ... save" also writes the calibration file
		if (g_log) fclose(g_log);
		return 0;
	}

	WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"ParallaxOwnWeave";
	RegisterClassW(&wc);
	const int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
	g_W = W; g_H = H;
	HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Parallax own weaver test", WS_POPUP, 0, 0, W, H, nullptr, nullptr, inst, nullptr);
	ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd);

	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.BufferCount = 2; sd.BufferDesc.Width = W; sd.BufferDesc.Height = H; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	ID3D11Device *dev3d = nullptr; ID3D11DeviceContext *ctx = nullptr; IDXGISwapChain *swap = nullptr;
	if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &swap, &dev3d, nullptr, &ctx))) { wlog("D3D init failed"); return 3; }
	ID3D11Texture2D *bb = nullptr; swap->GetBuffer(0, IID_PPV_ARGS(&bb));
	ID3D11RenderTargetView *bb_rtv = nullptr; dev3d->CreateRenderTargetView(bb, nullptr, &bb_rtv); bb->Release();

	D3D11_TEXTURE2D_DESC td = {}; td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	ID3D11Texture2D *sbs = nullptr; dev3d->CreateTexture2D(&td, nullptr, &sbs);
	ID3D11RenderTargetView *sbs_rtv = nullptr; dev3d->CreateRenderTargetView(sbs, nullptr, &sbs_rtv);
	ID3D11ShaderResourceView *sbs_srv = nullptr; dev3d->CreateShaderResourceView(sbs, nullptr, &sbs_srv);

	const std::string weave_src = read_file(dir + "weave.hlsl");
	ID3DBlob *vsb = compile(FULLSCREEN_VS, sizeof(FULLSCREEN_VS) - 1, "vs_5_0", "vs");
	ID3DBlob *pab = compile(PATTERN_HLSL, sizeof(PATTERN_HLSL) - 1, "ps_5_0", "pattern");
	ID3DBlob *wvb = compile(weave_src.data(), weave_src.size(), "ps_5_0", "weave.hlsl");
	if (!vsb || !pab || !wvb) return 4;
	ID3D11VertexShader *vs = nullptr; dev3d->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs);
	ID3D11PixelShader *pattern_ps = nullptr; dev3d->CreatePixelShader(pab->GetBufferPointer(), pab->GetBufferSize(), nullptr, &pattern_ps);
	ID3D11PixelShader *weave_ps = nullptr; dev3d->CreatePixelShader(wvb->GetBufferPointer(), wvb->GetBufferSize(), nullptr, &weave_ps);
	D3D11_BUFFER_DESC cbd = { sizeof(WeaveCB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER };
	ID3D11Buffer *weave_cb = nullptr; dev3d->CreateBuffer(&cbd, nullptr, &weave_cb);
	cbd.ByteWidth = sizeof(HudCB);
	ID3D11Buffer *hud_cb = nullptr; dev3d->CreateBuffer(&cbd, nullptr, &hud_cb);
	const D3D11_VIEWPORT vp = { 0, 0, float(W), float(H), 0, 1 };

	// On-screen instructions: GDI text in a BGRA texture shown at the top of both eyes' images
	const int TW = W, TH = int(H * 0.27f);
	D3D11_TEXTURE2D_DESC xd = {}; xd.Width = TW; xd.Height = TH; xd.MipLevels = 1; xd.ArraySize = 1; xd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	xd.SampleDesc.Count = 1; xd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	ID3D11Texture2D *text_tex = nullptr; dev3d->CreateTexture2D(&xd, nullptr, &text_tex);
	ID3D11ShaderResourceView *text_srv = nullptr; dev3d->CreateShaderResourceView(text_tex, nullptr, &text_srv);
	D3D11_SAMPLER_DESC smp = {}; smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; smp.MaxLOD = D3D11_FLOAT32_MAX;
	ID3D11SamplerState *linear = nullptr; dev3d->CreateSamplerState(&smp, &linear);
	std::vector<unsigned char> text_pixels;

	et.set3DMode(true);
	wlog("3D mode on, %dx%d", W, H);
	log_settings("start");

	OneEuro filt[3];
	float eye[3] = { 0, 0, 550 }, raw_last[3] = { 0, 0, 550 };
	LARGE_INTEGER freq, prev, now; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&prev);
	const ULONGLONG start = GetTickCount64(); ULONGLONG last_stat = start;
	double sum_raw = 0, sum2_raw = 0, sum_f = 0, sum2_f = 0; int n_stat = 0;

	MSG msg = {};
	while (!g_quit)
	{
		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { if (msg.message == WM_QUIT) g_quit = true; TranslateMessage(&msg); DispatchMessageW(&msg); }
		if (run_s > 0 && GetTickCount64() - start > ULONGLONG(run_s) * 1000) g_quit = true;
		QueryPerformanceCounter(&now);
		const double dt = fmax(1e-4, double(now.QuadPart - prev.QuadPart) / freq.QuadPart); prev = now;

		float p[9] = {};
		if (et.getEyePoints(p) == 1 && p[8] != 0)
			calib_eye(lens, p + 6, raw_last);
		const int mode = g_set.boe_exact ? 0 : g_set.smoothing;
		const double cut[3] = { 0, 1.5, 0.5 }, beta[3] = { 0, 0.02, 0.008 };
		for (int i = 0; i < 3; ++i)
		{
			filt[i].min_cutoff = mode ? cut[mode] : 1e6; filt[i].beta = beta[mode];
			eye[i] = mode ? float(filt[i].filter(raw_last[i], dt)) : raw_last[i];
		}
		for (int i = 0; i < 3; ++i) g_eye_base[i] = eye[i];
		// Active correction (after the map is measured)
		const bool corr_on = !g_set.boe_exact && g_map.have_result && g_map.round == 0;
		const Fit *fit = corr_on && (g_corr == CORR_FIT_DIST || g_corr == CORR_FIT_DETAIL) ? &g_fit[0] : nullptr;
		if (!g_set.boe_exact)
		{
			// Distance correction: scale along the line from the camera (panel-space origin of the tracker) to the eye
			const double k = g_set.dist * (fit ? fit->k : 1.0);
			for (int i = 0; i < 3; ++i)
				eye[i] = float(lens.pos[i] + k * (eye[i] - lens.pos[i]));
			eye[1] += g_set.yoff;
		}
		sum_raw += raw_last[0]; sum2_raw += raw_last[0] * raw_last[0]; sum_f += eye[0]; sum2_f += eye[0] * eye[0]; ++n_stat;
		if (GetTickCount64() - last_stat > 2000 && n_stat > 1)
		{
			const double m_r = sum_raw / n_stat, m_f = sum_f / n_stat;
			wlog("eye x raw mean %.2f sd %.3f | used sd %.3f | eye=(%.1f, %.1f, %.1f) mm", m_r, sqrt(fmax(0, sum2_raw / n_stat - m_r * m_r)), sqrt(fmax(0, sum2_f / n_stat - m_f * m_f)), eye[0], eye[1], eye[2]);
			sum_raw = sum2_raw = sum_f = sum2_f = 0; n_stat = 0; last_stat = GetTickCount64();
		}

		HudCB hud = { float(g_set.combo + 1), float(g_set.boe_exact ? 0 : g_set.smoothing), g_set.boe_exact ? 1.f : 0.f,
			g_set.boe_exact ? 0.f : g_set.phase, g_set.boe_exact ? 0.05f : g_set.band, (!g_set.boe_exact && g_set.guard) ? 1.f : 0.f, float(W) / H, float(g_set.pattern), float(TH) / H, 0, 0, 0,
			{ g_map.round > 0 ? 1.f : 0.f, float(MAP_COLS), float(MAP_ROWS), float(MAP_BARS) }, { MAP_RECT[0], MAP_RECT[1], MAP_RECT[2], MAP_RECT[3] }, {} };
		for (int g = 0; g < 12; ++g) hud.picks[g] = g < MAP_GROUPS ? float(g_map.pick[g]) : -1.f;
		if (g_text_dirty)
		{
			render_text(step_text(), TW, TH, text_pixels);
			ctx->UpdateSubresource(text_tex, 0, nullptr, text_pixels.data(), TW * 4, 0);
			g_text_dirty = false;
		}
		const float map_mode = g_set.boe_exact ? 0.f : (g_map.round > 0 ? 1.f : (corr_on && (g_corr == CORR_MAP || g_corr == CORR_FIT_DETAIL) ? 2.f : 0.f));
		WeaveCB wcb = { lens.pixel, lens.placeheight, float(lens.pitch * (fit ? fit->s : 1.0)), float(lens.angle + (fit ? fit->dA : 0.0)), lens.offset,
			float(W), float(H), (g_set.combo & 4) ? 0.f : 1.f,
			{ eye[0], eye[1], eye[2] }, hud.band, (g_set.combo & 1) ? -1.f : 1.f, (g_set.combo & 2) ? -1.f : 1.f, float(hud.phase + (fit ? fit->c : 0.0)), hud.guard,
			{ map_mode, float(MAP_COLS), float(MAP_ROWS), float(MAP_BARS) }, { MAP_RECT[0], MAP_RECT[1], MAP_RECT[2], MAP_RECT[3] }, { g_map.span, 0, 0, 0 }, {} };
		for (int g = 0; g < MAP_GROUPS; ++g) wcb.map_values[g] = g_map.round > 0 ? g_map.center[g] : g_corr == CORR_FIT_DETAIL ? g_resid[g] : g_map.result[g];
		ctx->UpdateSubresource(hud_cb, 0, nullptr, &hud, 0, 0);
		ctx->UpdateSubresource(weave_cb, 0, nullptr, &wcb, 0, 0);

		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		ctx->RSSetViewports(1, &vp);
		ctx->VSSetShader(vs, nullptr, 0);

		ID3D11ShaderResourceView *null_srv = nullptr;
		ctx->PSSetShaderResources(0, 1, &null_srv);
		ctx->OMSetRenderTargets(1, &sbs_rtv, nullptr);
		ctx->PSSetShader(pattern_ps, nullptr, 0);
		ctx->PSSetConstantBuffers(0, 1, &hud_cb);
		ctx->PSSetShaderResources(0, 1, &text_srv);
		ctx->PSSetSamplers(0, 1, &linear);
		ctx->Draw(3, 0);
		ctx->PSSetShaderResources(0, 1, &null_srv);

		ctx->OMSetRenderTargets(1, &bb_rtv, nullptr);
		ctx->PSSetShader(weave_ps, nullptr, 0);
		ctx->PSSetConstantBuffers(0, 1, &weave_cb);
		ctx->PSSetShaderResources(0, 1, &sbs_srv);
		ctx->Draw(3, 0);
		swap->Present(1, 0);
	}

	log_settings("end");
	et.set3DMode(false);
	if (et.closeET) et.closeET();
	if (et.releaseET) et.releaseET();
	DestroyWindow(hwnd);
	if (g_log) fclose(g_log);
	return 0;
}
