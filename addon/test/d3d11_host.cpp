// Throwaway D3D11 host for testing the Parallax ReShade add-on without a game.
// Draws three overlapping panels at different depths into a real depth buffer (so ReShade's generic depth
// add-on and SuperDepth3D have something to work with) for ~7 seconds, then quits. Run it with
// PARALLAX_PANEL_TEST=<out.bmp> so the add-on opens its panel on its own and saves one frame; no input is
// sent anywhere.
#include <Windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

// "--fullscreen [seconds]": borderless window covering the primary display at native resolution (like a
// game), closed by a click, Esc or the timeout. Used by weave_test.ps1 with Lenovo's GameBridge.
static bool g_fullscreen = false;

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
	if (g_fullscreen && (m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || (m == WM_KEYDOWN && w == VK_ESCAPE))) { DestroyWindow(h); return 0; }
	return DefWindowProcW(h, m, w, l);
}

static const char SHADER[] = R"(
cbuffer C : register(b0) { float4 rect; float4 color; float depth; float3 pad; };
float4 vs(uint id : SV_VertexID) : SV_Position {
	float2 uv = float2(id & 1, id >> 1);
	float2 xy = lerp(rect.xy, rect.zw, uv);
	return float4(xy, depth, 1);
}
float4 ps(float4 pos : SV_Position) : SV_Target { return color; }
)";

struct Consts { float rect[4]; float color[4]; float depth; float pad[3]; };

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int)
{
	ULONGLONG run_ms = 7000;
	if (cmd && wcsstr(cmd, L"--fullscreen"))
	{
		g_fullscreen = true;
		const wchar_t *num = wcsstr(cmd, L"--fullscreen") + 12;
		const long secs = wcstol(num, nullptr, 10);
		run_ms = (secs > 0 ? secs : 90) * 1000ull;
		SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	}

	WNDCLASSW wc = {};
	wc.lpfnWndProc = WndProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc.lpszClassName = L"ParallaxAddonTest";
	RegisterClassW(&wc);
	HWND hwnd;
	if (g_fullscreen)
	{
		hwnd = CreateWindowExW(0, wc.lpszClassName, L"Parallax weave test", WS_POPUP,
			0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, inst, nullptr);
		ShowWindow(hwnd, SW_SHOW);
		SetForegroundWindow(hwnd);
	}
	else
	{
		hwnd = CreateWindowExW(WS_EX_NOACTIVATE, wc.lpszClassName, L"Parallax add-on test", WS_OVERLAPPEDWINDOW,
			40, 40, 1500, 1350, nullptr, nullptr, inst, nullptr);
		ShowWindow(hwnd, SW_SHOWNOACTIVATE);
	}

	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.BufferCount = 2;
	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.OutputWindow = hwnd;
	sd.SampleDesc.Count = 1;
	sd.Windowed = TRUE;
	sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

	ID3D11Device *dev = nullptr; ID3D11DeviceContext *ctx = nullptr; IDXGISwapChain *sc = nullptr;
	if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx)))
		return 1;
	ID3D11Texture2D *bb = nullptr; sc->GetBuffer(0, IID_PPV_ARGS(&bb));
	D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
	ID3D11RenderTargetView *rtv = nullptr; dev->CreateRenderTargetView(bb, nullptr, &rtv); bb->Release();

	D3D11_TEXTURE2D_DESC dd = bd;
	dd.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; // Decima's format; Lenovo's DS preset filters for it (FilterFormat=6)
	dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	ID3D11Texture2D *depth = nullptr; dev->CreateTexture2D(&dd, nullptr, &depth);
	ID3D11DepthStencilView *dsv = nullptr; dev->CreateDepthStencilView(depth, nullptr, &dsv);

	ID3DBlob *vsb = nullptr, *psb = nullptr;
	D3DCompile(SHADER, sizeof(SHADER) - 1, nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vsb, nullptr);
	D3DCompile(SHADER, sizeof(SHADER) - 1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &psb, nullptr);
	ID3D11VertexShader *vs = nullptr; dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs);
	ID3D11PixelShader *ps = nullptr; dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps);
	D3D11_BUFFER_DESC cbd = { sizeof(Consts), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER };
	ID3D11Buffer *cb = nullptr; dev->CreateBuffer(&cbd, nullptr, &cb);
	D3D11_DEPTH_STENCIL_DESC dsd = {};
	dsd.DepthEnable = TRUE; dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dsd.DepthFunc = D3D11_COMPARISON_LESS;
	ID3D11DepthStencilState *dss = nullptr; dev->CreateDepthStencilState(&dsd, &dss);
	const D3D11_VIEWPORT vp = { 0, 0, float(bd.Width), float(bd.Height), 0, 1 };
	D3D11_RASTERIZER_DESC rd = {};
	rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
	ID3D11RasterizerState *rs = nullptr; dev->CreateRasterizerState(&rd, &rs);

	const Consts panels[] = {
		// Perspective-style depth values (real games put most of the scene above 0.9)
		{ { -0.9f, -0.9f, 0.9f, 0.9f }, { 0.20f, 0.25f, 0.35f, 1 }, 0.9995f }, // far wall
		{ { -0.7f, -0.6f, 0.1f, 0.5f }, { 0.25f, 0.55f, 0.75f, 1 }, 0.995f },  // middle panel
		{ { -0.2f, -0.8f, 0.5f, -0.1f }, { 0.85f, 0.35f, 0.70f, 1 }, 0.95f },  // near panel
	};

	const ULONGLONG start = GetTickCount64();
	bool done = false;
	MSG msg = {};
	while (true)
	{
		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			if (msg.message == WM_QUIT) goto finish;
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
		if (!done && GetTickCount64() - start > run_ms) { done = true; DestroyWindow(hwnd); }

		const float clear[4] = { 0.08f, 0.08f, 0.12f, 1.0f };
		ctx->ClearRenderTargetView(rtv, clear);
		ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
		ctx->OMSetRenderTargets(1, &rtv, dsv);
		ctx->OMSetDepthStencilState(dss, 0);
		ctx->RSSetViewports(1, &vp);
		ctx->RSSetState(rs);
		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
		ctx->VSSetShader(vs, nullptr, 0);
		ctx->PSSetShader(ps, nullptr, 0);
		ctx->VSSetConstantBuffers(0, 1, &cb);
		ctx->PSSetConstantBuffers(0, 1, &cb);
		for (const Consts &c : panels)
		{
			ctx->UpdateSubresource(cb, 0, nullptr, &c, 0, 0);
			ctx->Draw(4, 0);
		}
		sc->Present(1, 0);
	}
finish:
	return 0;
}
