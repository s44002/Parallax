// Weave test pattern. Saved as SuperDepth3D.fx in the test folder, because Lenovo's GameBridge only weaves
// when a technique called "SuperDepth3D" is active. It outputs the same side-by-side layout SuperDepth3D
// does (left half = left eye, right half = right eye), but with content that makes crosstalk obvious:
//
//   left eye only : cyan circle on the left
//   right eye only: magenta circle on the right
//   both eyes     : white cross at screen depth, yellow square floating in front of the screen
//
// With one eye closed you should see exactly one circle. A faint second circle = crosstalk (light leaking
// into the wrong eye). The wrong circle bright = views reaching the wrong eyes.

uniform float timer < source = "timer"; >;
// Unused here; present so the Parallax panel treats this stand-in as SuperDepth3D (its test hook waits for them).
uniform float Divergence < ui_type = "slider"; ui_min = 0.0; ui_max = 100.0; > = 0.0;
uniform float Zero_Parallax_Distance < ui_type = "slider"; ui_min = 0.0; ui_max = 0.25; > = 0.0;
uniform int RunIndex < ui_type = "slider"; ui_min = 0; ui_max = 9; > = 0; // set per run by weave_test.ps1; shown as dots

void VS(in uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD)
{
	uv = float2(id == 2 ? 2.0 : 0.0, id == 1 ? 2.0 : 0.0);
	pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float box(float2 p, float2 half_size) { return all(abs(p) < half_size) ? 1.0 : 0.0; }

float4 PS(float4 vpos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	const bool right = uv.x >= 0.5;
	const float aspect = float(BUFFER_WIDTH) / float(BUFFER_HEIGHT);
	// Each half is stretched back to full width by the weaver, so work in full-screen proportions.
	const float2 e = float2(frac(uv.x * 2.0), uv.y);
	const float2 p = float2((e.x - 0.5) * aspect, e.y - 0.5);

	float3 col = float3(0.03, 0.03, 0.05);

	// Per-eye circles
	const float2 c = right ? float2(0.42, -0.05) : float2(-0.42, -0.05);
	if (length(p - c) < 0.17)
		col = right ? float3(1.0, 0.25, 0.85) : float3(0.25, 0.9, 1.0);

	// Shared white cross at zero disparity (should look single and sharp)
	if (box(p - float2(0, -0.05), float2(0.004, 0.07)) + box(p - float2(0, -0.05), float2(0.07, 0.004)) > 0)
		col = 1.0;

	// Shared yellow square with crossed disparity (~30 px at 3840 wide): should float in front, as ONE square
	const float disparity = 0.0125;
	if (box(p - float2(right ? -disparity : disparity, 0.30), float2(0.07, 0.07)) > 0)
		col = float3(1.0, 0.82, 0.2);

	// Run number: RunIndex white dots along the top, same for both eyes
	for (int i = 0; i < RunIndex; ++i)
		if (length(p - float2((i - (RunIndex - 1) * 0.5) * 0.09, -0.40)) < 0.025)
			col = 1.0;

	// Fine vertical stripes along the bottom in both eyes: shimmer or colour fringes here hint at a
	// weave phase/resolution mismatch.
	if (p.y > 0.44)
		col = frac(vpos.x / 8.0) < 0.5 ? 0.85 : 0.1;

	return float4(col, 1.0);
}

technique SuperDepth3D
{
	pass
	{
		VertexShader = VS;
		PixelShader = PS;
	}
}
