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
	int g_step = 0;            // guided walkthrough: 0 intro, 1 align, 2 distance, 3 height, 4 darken edges, 5 compare
	bool g_text_dirty = true;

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
		case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: SetForegroundWindow(h); SetFocus(h); return 0;   // click = focus; only Esc quits
		case WM_KEYDOWN:
			switch (w)
			{
			case VK_ESCAPE: g_quit = true; break;
			case VK_RETURN:
				if (g_step < 5) ++g_step;
				if (g_step >= 1 && g_step <= 3) { g_set.pattern = 1; g_set.boe_exact = false; }
				if (g_step == 4) { g_set.pattern = 0; g_set.guard = true; }
				if (g_step == 5) { g_set.pattern = 0; }
				wlog("step %d", g_step); log_settings("step"); break;
			case 'C': g_set.combo = (g_set.combo + 1) % 8; log_settings("combo"); break;
			case 'E': g_set.combo ^= 4; log_settings("eye_order"); break;
			case 'P': g_set.pattern = (g_set.pattern + 1) % 3; log_settings("pattern"); break;
			case 'S': g_set.smoothing = (g_set.smoothing + 1) % 3; log_settings("smoothing"); break;
			case 'B': g_set.boe_exact = !g_set.boe_exact; log_settings("boe_exact"); break;
			case 'G': g_set.guard = !g_set.guard; log_settings("guard"); break;
			case VK_LEFT: g_set.phase -= 0.02f; log_settings("phase"); break;
			case VK_RIGHT: g_set.phase += 0.02f; log_settings("phase"); break;
			case VK_UP:
				if (g_step == 2) { g_set.dist += 0.02f; log_settings("dist"); }
				else if (g_step == 3) { g_set.yoff += 5.0f; log_settings("yoff"); }
				else { g_set.guard = true; g_set.band = fminf(0.25f, g_set.band + 0.01f); log_settings("band"); }
				break;
			case VK_DOWN:
				if (g_step == 2) { g_set.dist -= 0.02f; log_settings("dist"); }
				else if (g_step == 3) { g_set.yoff -= 5.0f; log_settings("yoff"); }
				else { g_set.band = fmaxf(0.01f, g_set.band - 0.01f); log_settings("band"); }
				break;
			}
			g_text_dirty = true;
			return 0;
		}
		return DefWindowProcW(h, m, w, l);
	}

	// Side-by-side test pattern + HUD (identical in both eyes)
	const char PATTERN_HLSL[] = R"(
cbuffer Hud : register(b0) { float Combo, Smoothing, BoeExact, Phase, Band, Guard, Aspect, Pattern; float TextFrac, h1, h2, h3; };
Texture2D Text : register(t0);
SamplerState Linear : register(s0);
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
	if (Pattern > 0.5) col = (Pattern < 1.5) == right ? 1.0 : 0.0;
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

	struct alignas(16) WeaveCB { float pixel, placeheight, pitch, angle, offset, width, height, reverse, eye[3], band, xsign, ysign, phase, guard; };
	struct alignas(16) HudCB { float combo, smoothing, boe_exact, phase, band, guard, aspect, pattern, text_frac, h1, h2, h3; };

	std::wstring step_text()
	{
		wchar_t b[1024];
		switch (g_step)
		{
		case 0: swprintf_s(b, L"PARALLAX 3D WEAVING TEST\nSit the way you normally play.\nPress ENTER to start.     (ESC quits at any time)"); break;
		case 1: swprintf_s(b, L"STEP 1 of 5  —  ALIGN THE LENS\nClose your RIGHT eye and keep it closed. The screen should look black; grey haze is the leak.\nTap ← or → slowly and stop where the haze is DARKEST overall.\nAlignment: %+.2f          Press ENTER when done.", g_set.phase); break;
		case 2: swprintf_s(b, L"STEP 2 of 5  —  BALANCE LEFT AND RIGHT (distance)\nRight eye still closed. If one half of the screen is brighter than the other,\ntap ↑ or ↓ until both halves look equally dark. ← → still re-align if needed.\nDistance: %.2f   Alignment: %+.2f          Press ENTER when done.", g_set.dist, g_set.phase); break;
		case 3: swprintf_s(b, L"STEP 3 of 5  —  BALANCE TOP AND BOTTOM (eye height)\nRight eye still closed. If the top is hazier than the bottom (or the other way),\ntap ↑ or ↓ until top and bottom look equally dark. ← → still re-align if needed.\nEye height: %+.0f mm   Alignment: %+.2f          Press ENTER when done.", g_set.yoff, g_set.phase); break;
		case 4: swprintf_s(b, L"STEP 4 of 5  —  DARKEN THE LEAKING EDGES\nKeep your RIGHT eye closed: you should see the CYAN circle. A faint MAGENTA circle is the leak.\nTap ↑ to darken the leaking pixels, ↓ to back off.\nMake magenta as faint as you can while cyan stays bright.\nStrength: %.2f          Press ENTER when done.", g_set.band); break;
		default: swprintf_s(b, L"STEP 5 of 5  —  COMPARE WITH LENOVO\nTap B to switch.   Now showing:  %s\nCheck with one eye closed, then the other: which shows the faint second circle less?\nPress ESC to finish.", g_set.boe_exact ? L"LENOVO’s weaving" : L"PARALLAX, tuned"); break;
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
	fopen_s(&g_log, (dir + "own_weave_test.log").c_str(), "w");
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

	WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"ParallaxOwnWeave";
	RegisterClassW(&wc);
	const int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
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
		if (!g_set.boe_exact)
		{
			// Distance correction: scale along the line from the camera (panel-space origin of the tracker) to the eye
			for (int i = 0; i < 3; ++i)
				eye[i] = lens.pos[i] + g_set.dist * (eye[i] - lens.pos[i]);
			eye[1] += g_set.yoff;
		}
		sum_raw += raw_last[0]; sum2_raw += raw_last[0] * raw_last[0]; sum_f += eye[0]; sum2_f += eye[0] * eye[0]; ++n_stat;
		if (GetTickCount64() - last_stat > 2000 && n_stat > 1)
		{
			const double m_r = sum_raw / n_stat, m_f = sum_f / n_stat;
			wlog("eye x raw mean %.2f sd %.3f | used sd %.3f | eye=(%.1f, %.1f, %.1f) mm", m_r, sqrt(fmax(0, sum2_raw / n_stat - m_r * m_r)), sqrt(fmax(0, sum2_f / n_stat - m_f * m_f)), eye[0], eye[1], eye[2]);
			sum_raw = sum2_raw = sum_f = sum2_f = 0; n_stat = 0; last_stat = GetTickCount64();
		}

		const HudCB hud = { float(g_set.combo + 1), float(g_set.boe_exact ? 0 : g_set.smoothing), g_set.boe_exact ? 1.f : 0.f,
			g_set.boe_exact ? 0.f : g_set.phase, g_set.boe_exact ? 0.05f : g_set.band, (!g_set.boe_exact && g_set.guard) ? 1.f : 0.f, float(W) / H, float(g_set.pattern), float(TH) / H, 0, 0, 0 };
		if (g_text_dirty)
		{
			render_text(step_text(), TW, TH, text_pixels);
			ctx->UpdateSubresource(text_tex, 0, nullptr, text_pixels.data(), TW * 4, 0);
			g_text_dirty = false;
		}
		const WeaveCB wcb = { lens.pixel, lens.placeheight, lens.pitch, lens.angle, lens.offset, float(W), float(H), (g_set.combo & 4) ? 0.f : 1.f,
			{ eye[0], eye[1], eye[2] }, hud.band, (g_set.combo & 1) ? -1.f : 1.f, (g_set.combo & 2) ? -1.f : 1.f, hud.phase, hud.guard };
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
