// Parallax weaver: HLSL translation of BOE's refraction-corrected weaving compute shader
// (BOE.SOT "dynamicinterweaving_eye_rc.compute", cs_5_0, used when SixthParam[6] == 10000 as on this panel),
// as a full-screen pixel shader, plus Parallax's additions (eye smoothing happens on the CPU):
//   PhaseShift  fine-tunes the lens phase (fraction of one lens)
//   BandHalf    half-width of the left/right cross-fade band in BOE's w units (BOE: 0.05)
//   Guard       darkens subpixels inside the band instead of only cross-fading (0 = BOE behaviour)
//
// Input: one side-by-side texture (left half = left eye, right half = right eye), same size as the output.

cbuffer WeaveParams : register(b0)
{
	float Pixel;        // pixel size, mm
	float PlaceHeight;  // lens height above the pixels inside the cover glass, mm
	float Pitch;        // lens pitch, mm
	float Angle;        // lens slant, degrees
	float Offset;       // lens phase offset, mm
	float Width;
	float Height;
	float Reverse;      // BOE NLayoutMode: 0 Normal, 1 Reverse (BOE.SOT's default)
	float3 Eye;         // middle eye in panel space, mm (after WholeMat + zadd)
	float BandHalf;
	float XSign;        // orientation of pixel columns/rows relative to BOE's panel axes (resolved by test)
	float YSign;
	float PhaseShift;
	float Guard;
	// Phase map (Parallax calibration). Off = BOE behaviour.
	float4 MapGrid;      // x mode: 0 off, 1 bars (each bar a different phase), 2 correction; y cols, z rows, w bars per group
	float4 MapRect;      // grid area in screen uv: x0, y0, x1, y1
	float4 MapSpan;      // x phase range covered by one group's bars
	float4 MapValues[3]; // per group (row-major, 9 used): centre phase for bars, measured best phase for correction
};

Texture2D<float4> Sbs : register(t0);

// BOE samples a 3x3 neighbourhood and always divides by 9 (edges get slightly darker)
float3 box3(int2 c, int x0, int x1, int h)
{
	float3 acc = 0;
	[unroll] for (int dy = -1; dy <= 1; ++dy)
		[unroll] for (int dx = -1; dx <= 1; ++dx)
		{
			const int2 p = c + int2(dx, dy);
			if (p.x >= x0 && p.x < x1 && p.y >= 0 && p.y < h)
				acc += Sbs.Load(int3(p, 0)).rgb;
		}
	return acc * 0.111111;
}

float map_value(int i) { return MapValues[i >> 2][i & 3]; }

// Extra phase from the calibration map at this pixel
float map_phase(int2 pix)
{
	if (MapGrid.x < 0.5) return 0.0;
	const float2 uv = (float2(pix) + 0.5) / float2(Width, Height);
	const float2 q = (uv - MapRect.xy) / (MapRect.zw - MapRect.xy);
	const int cols = (int)MapGrid.y, rows = (int)MapGrid.z;
	if (MapGrid.x < 1.5)
	{
		if (any(q < 0.0) || any(q >= 1.0)) return 0.0;
		const int col = (int)(q.x * cols), row = (int)(q.y * rows);
		const int bar = (int)(frac(q.x * cols) * MapGrid.w);
		return map_value(row * cols + col) + (bar - (MapGrid.w - 1.0) * 0.5) * MapSpan.x / MapGrid.w;
	}
	// Correction: bilinear between group centres, held constant beyond the outer centres
	const float2 g = clamp(q * float2(cols, rows) - 0.5, 0.0, float2(cols - 1, rows - 1));
	const int2 g0 = (int2)floor(g);
	const int2 g1 = min(g0 + 1, int2(cols - 1, rows - 1));
	const float2 f = g - g0;
	const float top = lerp(map_value(g0.y * cols + g0.x), map_value(g0.y * cols + g1.x), f.x);
	const float bottom = lerp(map_value(g1.y * cols + g0.x), map_value(g1.y * cols + g1.x), f.x);
	return lerp(top, bottom, f.y);
}

// Phase of one subpixel under its lens, seen from the eye through the cover glass (0..1)
float lens_phase(float subpixel, int2 pix)
{
	const float px = XSign * (pix.x + subpixel - Width * 0.5) * Pixel;
	const float py = YSign * (pix.y + 0.5 - Height * 0.5) * Pixel;
	const float dx = Eye.x - px, dy = Eye.y - py;
	const float d = max(sqrt(dx * dx + dy * dy), 1e-4);
	const float dist = sqrt(Eye.z * Eye.z + d * d);
	const float s_glass = d / dist * 0.659718;                       // Snell: sin / 1.5158
	const float shift = 0.758 * PlaceHeight * s_glass / sqrt(1.0 - s_glass * s_glass);
	const float rx = px + (px < Eye.x ? 1.0 : -1.0) * abs(dx) * shift / d;
	const float ry = py + (py < Eye.y ? 1.0 : -1.0) * abs(dy) * shift / d;
	const float v = rx - (Offset - ry * tan(radians(Angle)));
	return frac(v / Pitch + PhaseShift + map_phase(pix));
}

// BOE: "first" image where |w| < 0.45, "second" where |w| > 0.55, cosine cross-fade in linear light between
float weave_channel(float phase, float left, float right)
{
	const float first = Reverse > 0.5 ? right : left;
	const float second = Reverse > 0.5 ? left : right;
	float w = 2.0 * phase - 0.5;           // [-0.5, 1.5)
	if (w >= 1.0) w -= 2.0;                // boundary at phase 0/1 folds onto |w| = 0.5
	const float aw = abs(w);
	const float lo = 0.5 - BandHalf, hi = 0.5 + BandHalf;
	if (aw <= lo) return first;
	if (aw >= hi) return second;
	const float t = 0.5 * (1.0 + cos((aw - lo) * 3.14159265 / (2.0 * BandHalf)));
	const float mixed = pow(lerp(pow(abs(second), 2.2), pow(abs(first), 2.2), t), 1.0 / 2.2);
	const float edge = 1.0 - abs(2.0 * t - 1.0);   // 1 at the boundary, 0 at the band edges
	return mixed * (1.0 - Guard * edge);
}

float4 main(float4 pos : SV_Position) : SV_Target
{
	const int2 pix = int2(pos.xy);
	const int w = (int)Width, h = (int)Height, half_w = w / 2;
	const float3 l = box3(int2(pix.x / 2, pix.y), 0, half_w, h);
	const float3 r = box3(int2(half_w + pix.x / 2, pix.y), half_w, w, h);
	return float4(
		weave_channel(lens_phase(1.0 / 6.0, pix), l.r, r.r),
		weave_channel(lens_phase(0.5, pix), l.g, r.g),
		weave_channel(lens_phase(5.0 / 6.0, pix), l.b, r.b),
		1.0);
}
