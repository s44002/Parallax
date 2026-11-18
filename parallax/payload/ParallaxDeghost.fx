// Parallax crosstalk cancellation for the BOE lenticular panel.
//
// The panel leaks part of each eye's image into the other eye at the same screen position (measured with
// Parallax's weave test, and visible in Lenovo's own 3D Media Player too). This runs after SuperDepth3D on its
// side-by-side output (left half = left eye, right half = right eye) and before Lenovo's GameBridge weaves it,
// pre-subtracting the expected leak so each eye ends up seeing mostly its own image.
//
// Model, in linear light, with leak fraction c:
//   seen_left  = (1 - c) * L' + c * R'
//   seen_right = c * L' + (1 - c) * R'
// Solving for the images to send:
//   L' = ((1 - c) * L - c * R) / (1 - 2c)
// That can go below black, so both eyes are first lifted onto [k, 1] with k = c / (1 - c): the price of a
// ghost-free image is slightly raised blacks.

uniform float Crosstalk <
	ui_type = "slider";
	ui_min = 0.0; ui_max = 0.30; ui_step = 0.01;
	ui_label = "Ghost reduction";
	ui_tooltip = "Fraction of each eye's image the panel leaks into the other eye. Raise until the faint double\n"
	             "image disappears; higher values lift blacks.";
> = 0.0;

uniform float BlackLift <
	ui_type = "slider";
	ui_min = 0.0; ui_max = 1.0; ui_step = 0.05;
	ui_label = "Black lift";
	ui_tooltip = "How much blacks may be raised to make room for cancellation. 1 = full cancellation even on black\n"
	             "backgrounds (greyer blacks); lower keeps deeper blacks but leaves some ghosting in dark areas.";
> = 1.0;

texture BackBufferTex : COLOR;
sampler BackBuffer { Texture = BackBufferTex; };

void VS(in uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD)
{
	uv = float2(id == 2 ? 2.0 : 0.0, id == 1 ? 2.0 : 0.0);
	pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float3 to_linear(float3 c) { return pow(max(c, 0.0), 2.2); }
float3 to_gamma(float3 c) { return pow(saturate(c), 1.0 / 2.2); }

float4 PS(float4 vpos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	const float3 own = tex2D(BackBuffer, uv).rgb;
	const float c = Crosstalk;
	if (c <= 0.0)
		return float4(own, 1.0);

	// Same screen position in the other eye's half
	const float2 other_uv = float2(uv.x < 0.5 ? uv.x + 0.5 : uv.x - 0.5, uv.y);
	const float3 other = tex2D(BackBuffer, other_uv).rgb;

	const float k = BlackLift * c / (1.0 - c);
	const float3 a = k + (1.0 - k) * to_linear(own);
	const float3 b = k + (1.0 - k) * to_linear(other);
	const float3 sent = ((1.0 - c) * a - c * b) / (1.0 - 2.0 * c);
	return float4(to_gamma(sent), 1.0);
}

technique ParallaxDeghost <
	ui_label = "Parallax ghost reduction";
	ui_tooltip = "Cancels the light the 3D panel leaks between eyes. Runs after SuperDepth3D.";
>
{
	pass
	{
		VertexShader = VS;
		PixelShader = PS;
	}
}
