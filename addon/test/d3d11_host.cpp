// Throwaway D3D11 host for testing the Parallax ReShade add-on without a game.
// Draws a moving colour for ~7 seconds and quits. Run it with PARALLAX_PANEL_TEST=<out.bmp> so the
// add-on opens its panel on its own and saves one frame; no input is sent anywhere.
#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <cmath>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
	return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
	WNDCLASSW wc = {};
	wc.lpfnWndProc = WndProc;
	wc.hInstance = inst;
	wc.lpszClassName = L"ParallaxAddonTest";
	RegisterClassW(&wc);
	HWND hwnd = CreateWindowExW(WS_EX_NOACTIVATE, wc.lpszClassName, L"Parallax add-on test", WS_OVERLAPPEDWINDOW,
		40, 40, 1500, 1350, nullptr, nullptr, inst, nullptr);
	ShowWindow(hwnd, SW_SHOWNOACTIVATE);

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
	ID3D11RenderTargetView *rtv = nullptr; dev->CreateRenderTargetView(bb, nullptr, &rtv); bb->Release();

	const ULONGLONG start = GetTickCount64();
	int step = 0;
	MSG msg = {};
	for (;;)
	{
		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			if (msg.message == WM_QUIT) goto done;
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
		const ULONGLONG t = GetTickCount64() - start;
		// With PARALLAX_PANEL_TEST set, the add-on opens its panel and saves a frame by itself.
		if (step == 0 && t > 7000) { DestroyWindow(hwnd); ++step; }

		const float s = static_cast<float>(t) * 0.001f;
		const float color[4] = { 0.10f + 0.08f * std::sin(s), 0.12f, 0.20f + 0.08f * std::cos(s * 0.7f), 1.0f };
		ctx->OMSetRenderTargets(1, &rtv, nullptr);
		ctx->ClearRenderTargetView(rtv, color);
		sc->Present(1, 0);
	}
done:
	rtv->Release(); sc->Release(); ctx->Release(); dev->Release();
	return 0;
}
