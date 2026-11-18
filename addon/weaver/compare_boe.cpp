// Verifies weave.hlsl against BOE's original compiled weaving shader (DXBC extracted from BOE.SOT's bundle).
// Runs both on the same left/right images and eye positions (no window, nothing on screen) and reports the
// largest per-channel difference. Usage: compare_boe.exe <boe_cs.dxbc> <weave.hlsl>
#include <Windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

static std::string read_file(const char *path)
{
	std::string s; FILE *f = nullptr;
	if (fopen_s(&f, path, "rb") == 0 && f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); }
	return s;
}

struct alignas(16) BoeCB   // layout from the bundle: Pixel 0, PlaceHeight 4, Pitch 8, Angle 12, Offset 16, Width 20 (u),
{                           // Height 24 (u), Position 32, NLayoutMode 44 (u), TexLayoutType 48, L/R tex sizes 52..64
	float pixel, placeheight, pitch, angle;
	float offset; UINT width, height, pad0;
	float pos[3]; UINT layout;
	UINT tex_layout, ltw, lth, rtw;
	UINT rth, pad1, pad2, pad3;
};
struct alignas(16) OurCB { float pixel, placeheight, pitch, angle, offset, width, height, reverse, eye[3], band, xsign, ysign, phase, guard; float map[24]; };   // map zeroed = off

int main(int argc, char **argv)
{
	if (argc < 3) { std::printf("usage: compare_boe <boe.dxbc> <weave.hlsl>\n"); return 1; }
	const UINT W = 1024, H = 640;   // small but same aspect as the panel; geometry uses real mm values
	ID3D11Device *dev = nullptr; ID3D11DeviceContext *ctx = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx))) return 2;

	// Left/right test images: smooth gradients plus stripes so every channel varies
	std::vector<UINT> left(W / 2 * H), right(W / 2 * H), sbs(W * H);
	for (UINT y = 0; y < H; ++y) for (UINT x = 0; x < W / 2; ++x)
	{
		const UINT lr = (x * 7 + y * 3) & 255, lg = (x * 2) & 255, lb = ((x / 5 + y / 7) & 1) * 255;
		const UINT rr = 255 - lr, rg = (y * 3) & 255, rb = ((x / 3) & 1) * 200;
		left[y * (W / 2) + x] = 0xFF000000 | (lb << 16) | (lg << 8) | lr;
		right[y * (W / 2) + x] = 0xFF000000 | (rb << 16) | (rg << 8) | rr;
		sbs[y * W + x] = left[y * (W / 2) + x];
		sbs[y * W + W / 2 + x] = right[y * (W / 2) + x];
	}
	auto make_tex = [&](UINT w, UINT h, const void *data, UINT bind, DXGI_FORMAT fmt) {
		D3D11_TEXTURE2D_DESC d = {}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = fmt; d.SampleDesc.Count = 1; d.BindFlags = bind;
		D3D11_SUBRESOURCE_DATA s = { data, w * 4, 0 };
		ID3D11Texture2D *t = nullptr; dev->CreateTexture2D(&d, data ? &s : nullptr, &t); return t;
	};
	ID3D11Texture2D *tl = make_tex(W / 2, H, left.data(), D3D11_BIND_SHADER_RESOURCE, DXGI_FORMAT_R8G8B8A8_UNORM);
	ID3D11Texture2D *tr = make_tex(W / 2, H, right.data(), D3D11_BIND_SHADER_RESOURCE, DXGI_FORMAT_R8G8B8A8_UNORM);
	ID3D11Texture2D *ts = make_tex(W, H, sbs.data(), D3D11_BIND_SHADER_RESOURCE, DXGI_FORMAT_R8G8B8A8_UNORM);
	ID3D11Texture2D *out_boe = make_tex(W, H, nullptr, D3D11_BIND_UNORDERED_ACCESS, DXGI_FORMAT_R32G32B32A32_FLOAT);
	ID3D11Texture2D *out_ours = make_tex(W, H, nullptr, D3D11_BIND_RENDER_TARGET, DXGI_FORMAT_R32G32B32A32_FLOAT);
	ID3D11ShaderResourceView *srv_l, *srv_r, *srv_s; ID3D11UnorderedAccessView *uav; ID3D11RenderTargetView *rtv;
	dev->CreateShaderResourceView(tl, nullptr, &srv_l); dev->CreateShaderResourceView(tr, nullptr, &srv_r); dev->CreateShaderResourceView(ts, nullptr, &srv_s);
	dev->CreateUnorderedAccessView(out_boe, nullptr, &uav); dev->CreateRenderTargetView(out_ours, nullptr, &rtv);

	const std::string boe_code = read_file(argv[1]);
	ID3D11ComputeShader *cs = nullptr;
	if (FAILED(dev->CreateComputeShader(boe_code.data(), boe_code.size(), nullptr, &cs))) { std::printf("BOE shader rejected\n"); return 3; }
	const std::string ours_src = read_file(argv[2]);
	ID3DBlob *ps_blob = nullptr, *err = nullptr;
	if (FAILED(D3DCompile(ours_src.data(), ours_src.size(), "weave.hlsl", nullptr, nullptr, "main", "ps_5_0", 0, 0, &ps_blob, &err))) { std::printf("%s\n", (char *)err->GetBufferPointer()); return 4; }
	ID3D11PixelShader *ps = nullptr; dev->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &ps);
	const char vs_src[] = "float4 main(uint id : SV_VertexID) : SV_Position { float2 uv = float2(id == 1 ? 2.0 : 0.0, id == 2 ? 2.0 : 0.0); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }";
	ID3DBlob *vs_blob = nullptr; D3DCompile(vs_src, sizeof(vs_src) - 1, "vs", nullptr, nullptr, "main", "vs_5_0", 0, 0, &vs_blob, nullptr);
	ID3D11VertexShader *vs = nullptr; dev->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &vs);

	D3D11_BUFFER_DESC bd = { sizeof(BoeCB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER };
	ID3D11Buffer *cb_boe = nullptr; dev->CreateBuffer(&bd, nullptr, &cb_boe);
	bd.ByteWidth = sizeof(OurCB);
	ID3D11Buffer *cb_ours = nullptr; dev->CreateBuffer(&bd, nullptr, &cb_ours);
	ID3D11Texture2D *stage_a = nullptr, *stage_b = nullptr;
	{
		D3D11_TEXTURE2D_DESC d = {}; d.Width = W; d.Height = H; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
		d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		dev->CreateTexture2D(&d, nullptr, &stage_a); dev->CreateTexture2D(&d, nullptr, &stage_b);
	}

	// This panel's refraction parameter set; pixel scaled up so a 1024-wide image spans the real 387.8 mm width
	const float pixel = 0.1010f * 3840.0f / W, placeheight = 1.53f, pitch = 0.1620f, angle = 9.0605f, offset = 0.0125f;
	const float eyes[][3] = { { 0, 80, 550 }, { -60, 50, 480 }, { 45, 120, 620 }, { 12.3f, 81.7f, 571.2f } };
	const D3D11_VIEWPORT vp = { 0, 0, float(W), float(H), 0, 1 };
	double worst = 0; long long total_bad = 0;
	for (UINT layout = 0; layout < 2; ++layout)
		for (const auto &e : eyes)
		{
			const BoeCB b = { pixel, placeheight, pitch, angle, offset, W, H, 0, { e[0], e[1], e[2] }, layout, 2, W / 2, H, W / 2, H, 0, 0, 0 };
			ctx->UpdateSubresource(cb_boe, 0, nullptr, &b, 0, 0);
			ID3D11ShaderResourceView *srvs[2] = { srv_l, srv_r };
			ctx->CSSetShader(cs, nullptr, 0);
			ctx->CSSetConstantBuffers(0, 1, &cb_boe);
			ctx->CSSetShaderResources(0, 2, srvs);
			ctx->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);
			ctx->Dispatch(W / 8, H / 8, 1);
			ID3D11UnorderedAccessView *null_uav = nullptr; ID3D11ShaderResourceView *null_srv[2] = {};
			ctx->CSSetUnorderedAccessViews(0, 1, &null_uav, nullptr);
			ctx->CSSetShaderResources(0, 2, null_srv);

			const OurCB o = { pixel, placeheight, pitch, angle, offset, float(W), float(H), layout ? 1.f : 0.f, { e[0], e[1], e[2] }, 0.05f, 1, 1, 0, 0, {} };
			ctx->UpdateSubresource(cb_ours, 0, nullptr, &o, 0, 0);
			ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			ctx->RSSetViewports(1, &vp);
			ctx->VSSetShader(vs, nullptr, 0);
			ctx->PSSetShader(ps, nullptr, 0);
			ctx->PSSetConstantBuffers(0, 1, &cb_ours);
			ctx->PSSetShaderResources(0, 1, &srv_s);
			ctx->OMSetRenderTargets(1, &rtv, nullptr);
			ctx->Draw(3, 0);
			ctx->OMSetRenderTargets(0, nullptr, nullptr);

			ctx->CopyResource(stage_a, out_boe);
			ctx->CopyResource(stage_b, out_ours);
			D3D11_MAPPED_SUBRESOURCE ma, mb;
			ctx->Map(stage_a, 0, D3D11_MAP_READ, 0, &ma); ctx->Map(stage_b, 0, D3D11_MAP_READ, 0, &mb);
			double case_worst = 0; long long bad = 0, left_px = 0, right_px = 0;
			for (UINT y = 0; y < H; ++y)
			{
				const float *ra = (const float *)((const char *)ma.pData + y * ma.RowPitch);
				const float *rb = (const float *)((const char *)mb.pData + y * mb.RowPitch);
				for (UINT x = 0; x < W * 4; ++x)
				{
					if ((x & 3) == 3) continue;
					const double d = fabs(double(ra[x]) - rb[x]);
					case_worst = fmax(case_worst, d);
					if (d > 3.0 / 255) ++bad;
				}
			}
			if (layout == 0 && e[0] == 0)
			{
				double sa[3] = {}, sb2[3] = {};
				for (UINT y = 0; y < H; ++y)
				{
					const float *ra = (const float *)((const char *)ma.pData + y * ma.RowPitch);
					const float *rb = (const float *)((const char *)mb.pData + y * mb.RowPitch);
					for (UINT x = 0; x < W; ++x) for (int c = 0; c < 3; ++c) { sa[c] += ra[x * 4 + c]; sb2[c] += rb[x * 4 + c]; }
				}
				std::printf("  mean BOE (%.3f %.3f %.3f)  ours (%.3f %.3f %.3f)\n", sa[0] / (W * H), sa[1] / (W * H), sa[2] / (W * H), sb2[0] / (W * H), sb2[1] / (W * H), sb2[2] / (W * H));
				const float *ra = (const float *)((const char *)ma.pData + 320 * ma.RowPitch);
				const float *rb = (const float *)((const char *)mb.pData + 320 * mb.RowPitch);
				for (UINT x = 500; x < 508; ++x)
					std::printf("  x=%u BOE (%.3f %.3f %.3f %.3f) ours (%.3f %.3f %.3f %.3f)\n", x, ra[x * 4], ra[x * 4 + 1], ra[x * 4 + 2], ra[x * 4 + 3], rb[x * 4], rb[x * 4 + 1], rb[x * 4 + 2], rb[x * 4 + 3]);
			}
			ctx->Unmap(stage_a, 0); ctx->Unmap(stage_b, 0);
			std::printf("layout=%u eye=(%6.1f,%6.1f,%6.1f)  max diff %.5f  channels off by >3/255: %lld of %u\n",
				layout, e[0], e[1], e[2], case_worst, bad, W * H * 3);
			worst = fmax(worst, case_worst); total_bad += bad;
			(void)left_px; (void)right_px;
		}
	std::printf("OVERALL max diff %.5f, %lld channels off\n", worst, total_bad);
	return total_bad == 0 ? 0 : 5;
}
