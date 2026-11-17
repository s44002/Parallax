// Parallax in-game panel: a ReShade add-on that replaces digging through ReShade's menu.
//
// Insert toggles the panel. It drives SuperDepth3D's uniforms live and leaves Lenovo's GameBridge
// (which owns the panel's 3D mode, the BOE weaver and eye tracking) untouched: the 3D switch here
// presses GameBridge's own hotkey so the display, camera and effect stay in sync.

#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#define IMGUI_DEFINE_MATH_OPERATORS
#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <Windows.h>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

using namespace reshade::api;

extern "C" __declspec(dllexport) const char *NAME = "Parallax";
extern "C" __declspec(dllexport) const char *DESCRIPTION = "Parallax in-game 3D panel (Insert). Live depth, pop-out and comfort presets for SuperDepth3D.";

namespace
{
	constexpr const char *FX = "SuperDepth3D.fx";
	constexpr const char *TECHNIQUE = "SuperDepth3D";
	constexpr uint32_t PANEL_KEY = VK_INSERT;

	// Game Engine's pop-out scale: Zero_Parallax_Distance (0..0.25) shown as 0..100.
	constexpr float POPOUT_SCALE = 400.0f;

	HMODULE g_module = nullptr;

	struct HotKey { uint32_t vk = 'O'; bool ctrl = true, shift = false, alt = false; };

	struct Snapshot
	{
		bool valid = false;
		float divergence = 0, zpd = 0, dm_adjust = 0, offset = 0;
		int depth_map = 0, view_mode = 0, edges = 0, disocclusion = 0, convergence = 0;
		bool swap = false, flip = false, auto_balance = false, depth_view = false;
	};

	struct State
	{
		bool open = false;
		bool advanced = false;
		bool depth_preview = false;
		bool reshade_menu_open = false;
		bool hint_shown = false;
		ULONGLONG hint_until = 0;
		ULONGLONG toast_until = 0;
		ULONGLONG toggle_cooldown_until = 0;
		float last_div = NAN, last_zpd = NAN;
		HotKey three_d;
		Snapshot snapshot;
	} g;

	// Brand palette (matches the Parallax app)
	const ImU32 C_LEFT = IM_COL32(0x4f, 0xe3, 0xff, 0xff);
	const ImU32 C_RIGHT = IM_COL32(0xff, 0x4f, 0xd8, 0xff);
	const ImVec4 V_LEFT = ImVec4(0x4f / 255.f, 0xe3 / 255.f, 1.f, 1.f);
	const ImVec4 V_RIGHT = ImVec4(1.f, 0x4f / 255.f, 0xd8 / 255.f, 1.f);
	const ImVec4 V_INK_900 = ImVec4(0x08 / 255.f, 0x08 / 255.f, 0x0d / 255.f, 0.94f);
	const ImVec4 V_INK_700 = ImVec4(0x19 / 255.f, 0x19 / 255.f, 0x24 / 255.f, 1.f);
	const ImVec4 V_INK_600 = ImVec4(0x25 / 255.f, 0x25 / 255.f, 0x33 / 255.f, 1.f);
	const ImVec4 V_INK_500 = ImVec4(0x33 / 255.f, 0x33 / 255.f, 0x46 / 255.f, 1.f);
	const ImVec4 V_TEXT = ImVec4(0.93f, 0.93f, 0.97f, 1.f);
	const ImVec4 V_MUTED = ImVec4(0.60f, 0.60f, 0.70f, 1.f);

	void log_info(const std::string &msg) { reshade::log::message(reshade::log::level::info, msg.c_str()); }

	// Test hook: PARALLAX_PANEL_TEST=<file.bmp> opens the panel by itself and saves one frame with it drawn.
	std::wstring g_test_shot;
	int g_test_frames = 0;

	std::wstring module_dir()
	{
		wchar_t path[MAX_PATH] = {};
		GetModuleFileNameW(g_module, path, MAX_PATH);
		std::wstring p(path);
		return p.substr(0, p.find_last_of(L"\\/") + 1);
	}

	// Lenovo's Hotkey.ini (copied next to this add-on): "KeyThreeD=79,1,0,0" = vk, ctrl, shift, alt
	HotKey read_three_d_hotkey()
	{
		HotKey key;
		std::ifstream file(module_dir() + L"Hotkey.ini");
		std::string line;
		while (std::getline(file, line))
		{
			if (line.rfind("KeyThreeD=", 0) != 0)
				continue;
			unsigned vk = 0, c = 0, s = 0, a = 0;
			if (std::sscanf(line.c_str() + 10, "%u,%u,%u,%u", &vk, &c, &s, &a) >= 1 && vk != 0)
				key = HotKey { vk, c != 0, s != 0, a != 0 };
		}
		return key;
	}

	void press_hotkey(const HotKey &key)
	{
		INPUT inputs[8] = {};
		UINT n = 0;
		auto add = [&](WORD vk, bool up) {
			inputs[n].type = INPUT_KEYBOARD;
			inputs[n].ki.wVk = vk;
			inputs[n].ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
			++n;
		};
		if (key.ctrl) add(VK_CONTROL, false);
		if (key.shift) add(VK_SHIFT, false);
		if (key.alt) add(VK_MENU, false);
		add(static_cast<WORD>(key.vk), false);
		add(static_cast<WORD>(key.vk), true);
		if (key.alt) add(VK_MENU, true);
		if (key.shift) add(VK_SHIFT, true);
		if (key.ctrl) add(VK_CONTROL, true);
		SendInput(n, inputs, sizeof(INPUT));
	}

	// ---- SuperDepth3D uniform access (handles are re-queried every frame; they die on effect reload) ----

	bool has(effect_runtime *rt, const char *name) { return rt->find_uniform_variable(FX, name) != 0; }

	float get_f(effect_runtime *rt, const char *name, float fallback = 0)
	{
		const auto v = rt->find_uniform_variable(FX, name);
		if (v == 0) return fallback;
		float f = fallback;
		rt->get_uniform_value_float(v, &f, 1);
		return f;
	}
	void set_f(effect_runtime *rt, const char *name, float value)
	{
		if (const auto v = rt->find_uniform_variable(FX, name); v != 0)
			rt->set_uniform_value_float(v, &value, 1);
	}
	int get_i(effect_runtime *rt, const char *name, int fallback = 0)
	{
		const auto v = rt->find_uniform_variable(FX, name);
		if (v == 0) return fallback;
		int32_t i = fallback;
		rt->get_uniform_value_int(v, &i, 1);
		return i;
	}
	void set_i(effect_runtime *rt, const char *name, int value)
	{
		if (const auto v = rt->find_uniform_variable(FX, name); v != 0)
		{
			const int32_t i = value;
			rt->set_uniform_value_int(v, &i, 1);
		}
	}
	bool get_b(effect_runtime *rt, const char *name, bool fallback = false)
	{
		const auto v = rt->find_uniform_variable(FX, name);
		if (v == 0) return fallback;
		bool b = fallback;
		rt->get_uniform_value_bool(v, &b, 1);
		return b;
	}
	void set_b(effect_runtime *rt, const char *name, bool value)
	{
		if (const auto v = rt->find_uniform_variable(FX, name); v != 0)
			rt->set_uniform_value_bool(v, &value, 1);
	}

	bool effect_loaded(effect_runtime *rt) { return has(rt, "Divergence") && has(rt, "Zero_Parallax_Distance"); }

	bool three_d_on(effect_runtime *rt)
	{
		const auto tech = rt->find_technique(FX, TECHNIQUE);
		return tech != 0 && rt->get_technique_state(tech);
	}

	Snapshot take_snapshot(effect_runtime *rt)
	{
		Snapshot s;
		s.valid = true;
		s.divergence = get_f(rt, "Divergence");
		s.zpd = get_f(rt, "Zero_Parallax_Distance");
		s.dm_adjust = get_f(rt, "Depth_Map_Adjust", 7.5f);
		s.offset = get_f(rt, "Offset");
		s.depth_map = get_i(rt, "Depth_Map");
		s.view_mode = get_i(rt, "View_Mode");
		s.edges = get_i(rt, "Custom_Sidebars", 1);
		s.disocclusion = get_i(rt, "Disocclusion_Selection");
		s.convergence = get_i(rt, "Convergence_Mode");
		s.swap = get_b(rt, "Eye_Swap");
		s.flip = get_b(rt, "Depth_Map_Flip");
		s.auto_balance = get_b(rt, "Auto_Balance");
		s.depth_view = get_b(rt, "Depth_Map_View");
		return s;
	}

	void restore_snapshot(effect_runtime *rt, const Snapshot &s)
	{
		if (!s.valid) return;
		set_f(rt, "Divergence", s.divergence);
		set_f(rt, "Zero_Parallax_Distance", s.zpd);
		set_f(rt, "Depth_Map_Adjust", s.dm_adjust);
		set_f(rt, "Offset", s.offset);
		set_i(rt, "Depth_Map", s.depth_map);
		set_i(rt, "View_Mode", s.view_mode);
		set_i(rt, "Custom_Sidebars", s.edges);
		set_i(rt, "Disocclusion_Selection", s.disocclusion);
		set_i(rt, "Convergence_Mode", s.convergence);
		set_b(rt, "Eye_Swap", s.swap);
		set_b(rt, "Depth_Map_Flip", s.flip);
		set_b(rt, "Auto_Balance", s.auto_balance);
		set_b(rt, "Depth_Map_View", s.depth_view);
	}

	// ---- Custom widgets ----

	void draw_logo(ImDrawList *dl, ImVec2 p, float s)
	{
		const float r = s * 0.18f;
		dl->AddRectFilled(p, p + ImVec2(s * 0.72f, s * 0.72f), IM_COL32(0x4f, 0xe3, 0xff, 0xb4), r);
		dl->AddRectFilled(p + ImVec2(s * 0.28f, s * 0.28f), p + ImVec2(s, s), IM_COL32(0xff, 0x4f, 0xd8, 0xb4), r);
	}

	bool toggle(const char *id, bool *v, ImU32 on_col)
	{
		const float h = ImGui::GetFrameHeight() * 0.78f, w = h * 1.85f;
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, h));
		if (clicked) *v = !*v;
		ImDrawList *dl = ImGui::GetWindowDrawList();
		const bool hovered = ImGui::IsItemHovered();
		dl->AddRectFilled(p, p + ImVec2(w, h), *v ? on_col : ImGui::GetColorU32(hovered ? V_INK_500 : V_INK_600), h * 0.5f);
		const float knob = h * 0.5f - h * 0.12f;
		const float cx = *v ? p.x + w - h * 0.5f : p.x + h * 0.5f;
		dl->AddCircleFilled(ImVec2(cx, p.y + h * 0.5f), knob, IM_COL32(255, 255, 255, 245));
		return clicked;
	}

	// Label on the left, value on the right, full-width slider underneath.
	bool labeled_slider(const char *id, const char *label, const char *hint, float *v, float lo, float hi, const char *value_fmt, float display_scale, ImGuiSliderFlags flags = 0)
	{
		const float x0 = ImGui::GetCursorPosX();
		const float avail = ImGui::GetContentRegionAvail().x;
		ImGui::TextUnformatted(label);
		char value[32];
		std::snprintf(value, sizeof(value), value_fmt, *v * display_scale);
		const float vw = ImGui::CalcTextSize(value).x;
		ImGui::SameLine();
		ImGui::SetCursorPosX(x0 + avail - vw);
		ImGui::TextColored(V_TEXT, "%s", value);
		ImGui::SetNextItemWidth(-FLT_MIN);
		const bool changed = ImGui::SliderFloat(id, v, lo, hi, "", flags | ImGuiSliderFlags_AlwaysClamp);
		if (hint != nullptr && ImGui::IsItemHovered())
			ImGui::SetTooltip("%s", hint);
		return changed;
	}

	bool pill_button(const char *label, bool active, float width)
	{
		const float em = ImGui::GetFontSize();
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(em * 0.2f, em * 0.4f));
		ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(V_LEFT.x, V_LEFT.y, V_LEFT.z, 0.28f) : V_INK_700);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(V_LEFT.x, V_LEFT.y, V_LEFT.z, 0.38f) : V_INK_600);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(V_LEFT.x, V_LEFT.y, V_LEFT.z, 0.45f));
		ImGui::PushStyleColor(ImGuiCol_Text, active ? V_LEFT : V_TEXT);
		const bool clicked = ImGui::Button(label, ImVec2(width, 0));
		ImGui::PopStyleColor(4);
		ImGui::PopStyleVar();
		return clicked;
	}

	void push_style()
	{
		const float em = ImGui::GetFontSize();
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, em * 0.9f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.1f, em * 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, em * 0.45f);
		ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, em * 0.45f);
		ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, em * 0.5f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(em * 0.6f, em * 0.32f));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em * 0.5f, em * 0.45f));
		ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, em * 0.45f);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, V_INK_900);
		ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(V_INK_700.x, V_INK_700.y, V_INK_700.z, 0.98f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 0.08f));
		ImGui::PushStyleColor(ImGuiCol_Text, V_TEXT);
		ImGui::PushStyleColor(ImGuiCol_TextDisabled, V_MUTED);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, V_INK_700);
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, V_INK_600);
		ImGui::PushStyleColor(ImGuiCol_FrameBgActive, V_INK_600);
		ImGui::PushStyleColor(ImGuiCol_SliderGrab, V_LEFT);
		ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, V_RIGHT);
		ImGui::PushStyleColor(ImGuiCol_CheckMark, V_LEFT);
		ImGui::PushStyleColor(ImGuiCol_Header, V_INK_700);
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, V_INK_600);
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, V_INK_600);
		ImGui::PushStyleColor(ImGuiCol_Button, V_INK_700);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V_INK_600);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, V_INK_500);
		ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(1, 1, 1, 0.07f));
	}
	void pop_style()
	{
		ImGui::PopStyleColor(18);
		ImGui::PopStyleVar(9);
	}

	// Depth map shown inside the panel. The overlay is drawn after GameBridge weaves the frame, so both eyes
	// see this flat image identically (SuperDepth3D's full-screen depth view gets split per eye instead).
	void draw_depth_preview(effect_runtime *rt, float width)
	{
		const float em = ImGui::GetFontSize();
		const float rounding = em * 0.45f;
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		const float height = width * (display.x > 0 ? display.y / display.x : 0.625f);
		ImDrawList *dl = ImGui::GetWindowDrawList();
		const ImVec2 p = ImGui::GetCursorScreenPos();

		resource_view srv = { 0 }, srv_srgb = { 0 };
		if (const auto tex = rt->find_texture_variable(FX, "texDM"); tex != 0)
			rt->get_texture_binding(tex, &srv, &srv_srgb);

		dl->AddRectFilled(p, p + ImVec2(width, height), ImGui::GetColorU32(V_INK_700), rounding);
		if (srv.handle != 0 && three_d_on(rt))
		{
			// texDM holds depth in red and green, so it reads as amber: dark = near, bright = far.
			dl->AddImageRounded(ImTextureRef(static_cast<ImTextureID>(srv.handle)), p, p + ImVec2(width, height), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, rounding);
		}
		else
		{
			const char *msg = "Turn 3D on to see the depth map";
			const ImVec2 ts = ImGui::CalcTextSize(msg);
			dl->AddText(p + ImVec2((width - ts.x) * 0.5f, (height - ts.y) * 0.5f), ImGui::GetColorU32(V_MUTED), msg);
		}
		dl->AddRect(p, p + ImVec2(width, height), IM_COL32(255, 255, 255, 24), rounding);
		ImGui::Dummy(ImVec2(width, height));

		// Legend: near -> far
		const float bar_w = width * 0.36f, bar_h = em * 0.32f;
		ImGui::TextDisabled("Near");
		ImGui::SameLine();
		const ImVec2 b = ImGui::GetCursorScreenPos() + ImVec2(0, (ImGui::GetTextLineHeight() - bar_h) * 0.5f);
		dl->AddRectFilledMultiColor(b, b + ImVec2(bar_w, bar_h), IM_COL32(0, 0, 0, 255), IM_COL32(255, 255, 0, 255), IM_COL32(255, 255, 0, 255), IM_COL32(0, 0, 0, 255));
		ImGui::Dummy(ImVec2(bar_w, bar_h));
		ImGui::SameLine();
		ImGui::TextDisabled("Far");
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextDisabled("Good depth shows clear shapes, with nearer things darker. A blank, flat or noisy map means the depth buffer needs changing in Advanced.");
		ImGui::PopTextWrapPos();
	}

	struct Preset { const char *name; const char *hint; float divergence; float zpd; };
	constexpr Preset PRESETS[] = {
		{ "Gentle", "Low strain, little pop-out. Good for long sessions.", 30.0f, 0.050f },
		{ "Lenovo", "Lenovo's typical tuning (Death Stranding: 58.5 / 32).", 58.5f, 0.080f },
		{ "Deep", "Deep scene and strong pop-out.", 75.0f, 0.120f },
		{ "Pop!", "Maximum pop-out. Expect some ghosting.", 100.0f, 0.200f },
	};

	// ---- Panel ----

	void draw_panel(effect_runtime *rt)
	{
		const float em = ImGui::GetFontSize();
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		// Re-anchored every time it opens (never saved), so a resolution change can't strand it off-screen.
		ImGui::SetNextWindowPos(ImVec2(display.x - em * 1.5f, em * 1.5f), ImGuiCond_Appearing, ImVec2(1, 0));
		ImGui::SetNextWindowSize(ImVec2(em * 25.0f, 0), ImGuiCond_Always);

		push_style();
		bool keep_open = true;
		if (ImGui::Begin("Parallax###parallax_panel", &keep_open,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings))
		{
			ImDrawList *dl = ImGui::GetWindowDrawList();
			const float width = ImGui::GetContentRegionAvail().x;

			// Header: logo, wordmark, 3D switch, close
			const ImVec2 head = ImGui::GetCursorScreenPos();
			draw_logo(dl, head + ImVec2(0, em * 0.1f), em * 1.3f);
			ImGui::SetCursorScreenPos(head + ImVec2(em * 1.75f, 0));
			ImGui::PushFont(nullptr, em * 1.15f);
			ImGui::TextUnformatted("PARALLAX");
			ImGui::PopFont();
			ImGui::SetCursorScreenPos(head + ImVec2(em * 1.75f, em * 1.2f));
			ImGui::TextDisabled("3D controls");

			const bool loaded = effect_loaded(rt);
			bool on = loaded && three_d_on(rt);
			const ImVec2 sw = head + ImVec2(width - em * 4.6f, em * 0.25f);
			ImGui::SetCursorScreenPos(sw);
			ImGui::TextColored(on ? V_LEFT : V_MUTED, on ? "3D" : "2D");
			ImGui::SetCursorScreenPos(sw + ImVec2(em * 1.35f, em * 0.08f));
			bool want = on;
			if (toggle("##three_d", &want, C_LEFT) && GetTickCount64() > g.toggle_cooldown_until)
			{
				press_hotkey(g.three_d);
				g.toggle_cooldown_until = GetTickCount64() + 600;
			}
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Switch the screen between 3D and 2D (same as Lenovo's hotkey)");

			ImGui::SetCursorScreenPos(head + ImVec2(width - em * 1.1f, em * 0.15f));
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
			if (ImGui::Button("x##close", ImVec2(em * 1.1f, em * 1.1f)))
				g.open = false;
			ImGui::PopStyleColor();

			// Stereo gradient rule
			ImGui::SetCursorScreenPos(head + ImVec2(0, em * 2.6f));
			const ImVec2 rule = ImGui::GetCursorScreenPos();
			dl->AddRectFilledMultiColor(rule, rule + ImVec2(width, 2.0f), C_LEFT, C_RIGHT, C_RIGHT, C_LEFT);
			ImGui::Dummy(ImVec2(width, em * 0.45f));

			if (!loaded)
			{
				ImGui::TextWrapped("SuperDepth3D isn't loaded yet. It appears once the game finishes loading its effects.");
			}
			else
			{
				bool save = false;

				float divergence = get_f(rt, "Divergence");
				if (labeled_slider("##depth", "Depth", "How far the world extends into the screen.\nHigher = deeper, but more doubling if it is too high.\nHotkeys: Ctrl+I / Ctrl+K", &divergence, 0.0f, 100.0f, "%.0f", 1.0f))
					set_f(rt, "Divergence", divergence);
				save |= ImGui::IsItemDeactivatedAfterEdit();

				float zpd = get_f(rt, "Zero_Parallax_Distance");
				if (labeled_slider("##popout", "Pop-out", "How much of the scene comes out of the screen toward you.\nHotkeys: Ctrl+U / Ctrl+J", &zpd, 0.0f, 0.25f, "%.0f", POPOUT_SCALE))
					set_f(rt, "Zero_Parallax_Distance", zpd);
				save |= ImGui::IsItemDeactivatedAfterEdit();

				// Presets
				ImGui::Dummy(ImVec2(0, em * 0.15f));
				ImGui::TextDisabled("Presets");
				const float spacing = ImGui::GetStyle().ItemSpacing.x;
				const float bw = (width - spacing * 3) / 4.0f;
				for (int i = 0; i < 4; ++i)
				{
					const Preset &p = PRESETS[i];
					const bool active = std::fabs(divergence - p.divergence) < 0.5f && std::fabs(zpd - p.zpd) < 0.002f;
					if (i) ImGui::SameLine();
					if (pill_button(p.name, active, bw))
					{
						set_f(rt, "Divergence", p.divergence);
						set_f(rt, "Zero_Parallax_Distance", p.zpd);
						save = true;
					}
					if (ImGui::IsItemHovered())
						ImGui::SetTooltip("%s\nDepth %.0f, pop-out %.0f", p.hint, p.divergence, p.zpd * POPOUT_SCALE);
				}

				// Quick switches
				ImGui::Dummy(ImVec2(0, em * 0.2f));
				toggle("##depthpreview", &g.depth_preview, C_LEFT);
				ImGui::SameLine(); ImGui::TextUnformatted("Depth preview");
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Shows the game's depth map inside this panel while the screen stays in 3D.");
				if (g.depth_preview)
				{
					ImGui::Dummy(ImVec2(0, em * 0.1f));
					draw_depth_preview(rt, width);
				}

				// Advanced
				ImGui::Dummy(ImVec2(0, em * 0.2f));
				ImGui::SetNextItemOpen(g.advanced, ImGuiCond_Always);
				g.advanced = ImGui::CollapsingHeader("Advanced");
				if (g.advanced)
				{
					const float label_w = width * 0.42f;
					auto row = [&](const char *label, const char *tip) {
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted(label);
						if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
						ImGui::SameLine(label_w);
						ImGui::SetNextItemWidth(-FLT_MIN);
					};

					int depth_map = get_i(rt, "Depth_Map");
					row("Depth buffer", "Which way the game stores depth. If the depth check looks inverted or flat, try another.");
					if (ImGui::Combo("##dm", &depth_map, "Normal\0Reversed\0Alt-reversed\0")) { set_i(rt, "Depth_Map", depth_map); save = true; }

					float dm_adjust = get_f(rt, "Depth_Map_Adjust", 7.5f);
					row("Precision", "Spreads depth across the scene. Raise until distant things separate; keep it as low as works.");
					if (ImGui::SliderFloat("##dma", &dm_adjust, 1.0f, 250.0f, "%.1f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp)) set_f(rt, "Depth_Map_Adjust", dm_adjust);
					save |= ImGui::IsItemDeactivatedAfterEdit();

					float offset = get_f(rt, "Offset");
					row("Offset", "Rarely needed. Shifts the depth map for games with unusual depth buffers.");
					if (ImGui::SliderFloat("##off", &offset, 0.0f, 1.0f, "%.4f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp)) set_f(rt, "Offset", offset);
					save |= ImGui::IsItemDeactivatedAfterEdit();

					int view_mode = get_i(rt, "View_Mode");
					row("Edge quality", "How the shader fills the gaps beside objects. Alpha is usually cleanest.");
					if (ImGui::Combo("##vm", &view_mode, "Normal\0Alpha\0Beta\0")) { set_i(rt, "View_Mode", view_mode); save = true; }

					int disocclusion = get_i(rt, "Disocclusion_Selection");
					row("Halo fix", "Blurs depth edges to reduce the shadow/halo beside objects.");
					if (ImGui::Combo("##dis", &disocclusion, "Off\0Normal\0Radial\0Radial & normal\0Normal (depth based)\0Radial (depth based)\0Radial & normal (depth based)\0")) { set_i(rt, "Disocclusion_Selection", disocclusion); save = true; }

					int edges = get_i(rt, "Custom_Sidebars", 1);
					row("Screen edges", "What appears at the left and right borders.");
					if (ImGui::Combo("##edge", &edges, "Mirrored\0Black\0Stretched\0")) { set_i(rt, "Custom_Sidebars", edges); save = true; }

					bool auto_balance = get_b(rt, "Auto_Balance");
					row("Auto balance", "Lets the shader rebalance pop-out vs depth per scene.");
					if (ImGui::Checkbox("##ab", &auto_balance)) { set_b(rt, "Auto_Balance", auto_balance); save = true; }

					bool flip = get_b(rt, "Depth_Map_Flip");
					row("Flip depth", "Only if the depth check shows the scene upside down.");
					if (ImGui::Checkbox("##flip", &flip)) { set_b(rt, "Depth_Map_Flip", flip); save = true; }
				}

				// Footer actions
				ImGui::Dummy(ImVec2(0, em * 0.2f));
				const float half = (width - spacing) * 0.5f;
				if (ImGui::Button("Revert", ImVec2(half, 0)))
				{
					restore_snapshot(rt, g.snapshot);
					save = true;
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Undo everything changed since you opened this panel");
				ImGui::SameLine();
				if (ImGui::Button("Full ReShade menu", ImVec2(half, 0)))
				{
					g.open = false;
					rt->open_overlay(true, input_source::mouse);
				}

				if (save)
					rt->save_current_preset();
			}

			ImGui::Dummy(ImVec2(0, em * 0.1f));
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextDisabled("Insert: close    Shift+Insert: ReShade");
			ImGui::TextDisabled("Saved to this game's Parallax profile when you quit.");
			ImGui::PopTextWrapPos();
		}
		ImGui::End();
		pop_style();

		if (!keep_open)
			g.open = false;
	}

	void draw_toast(const char *text, ULONGLONG until, ULONGLONG now)
	{
		const float em = ImGui::GetFontSize();
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		const float fade = std::fmin(1.0f, (until - now) / 400.0f);
		ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, em * 1.6f), ImGuiCond_Always, ImVec2(0.5f, 0));
		ImGui::SetNextWindowBgAlpha(0.82f * fade);
		push_style();
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 0.9f, em * 0.5f));
		if (ImGui::Begin("##parallax_toast", nullptr,
			ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking))
		{
			const ImVec2 p = ImGui::GetCursorScreenPos();
			draw_logo(ImGui::GetWindowDrawList(), p + ImVec2(0, em * 0.12f), em * 0.8f);
			ImGui::Dummy(ImVec2(em * 0.95f, em * 0.8f));
			ImGui::SameLine();
			ImGui::TextUnformatted(text);
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		pop_style();
	}

	// ---- Events ----

	void on_overlay(effect_runtime *rt)
	{
		const ULONGLONG now = GetTickCount64();

		if (rt->is_key_pressed(PANEL_KEY) && !rt->is_key_down(VK_SHIFT) && !rt->is_key_down(VK_CONTROL) && !rt->is_key_down(VK_MENU))
		{
			g.open = !g.open;
			if (g.open)
			{
				g.three_d = read_three_d_hotkey();
				g.snapshot = take_snapshot(rt);
				g.hint_until = 0;
			}
		}
		if (g.open && rt->is_key_pressed(VK_ESCAPE))
			g.open = false;

		const bool loaded = effect_loaded(rt);

		// Values changed while the panel is closed (Lenovo's Ctrl+I/K/U/J): show a short readout.
		if (loaded)
		{
			// Eye order is fixed: the BOE weaver assigns the left/right views to your tracked eyes,
			// so swapping them only inverts depth. Every Lenovo preset keeps Eye_Swap off.
			if (get_b(rt, "Eye_Swap"))
			{
				set_b(rt, "Eye_Swap", false);
				rt->save_current_preset();
				log_info("Swap eyes was on; turned it off (inverts depth on this display)");
			}

			const float div = get_f(rt, "Divergence"), zpd = get_f(rt, "Zero_Parallax_Distance");
			if (!std::isnan(g.last_div) && (std::fabs(div - g.last_div) > 1e-4f || std::fabs(zpd - g.last_zpd) > 1e-6f) && !g.open)
				g.toast_until = now + 1800;
			g.last_div = div;
			g.last_zpd = zpd;

			if (!g.hint_shown)
			{
				g.hint_shown = true;
				g.hint_until = now + 7000;
			}
		}

		if (g.reshade_menu_open)
			return; // ReShade's own menu is up; stay out of its way

		if (g.open)
		{
			rt->block_input_next_frame();
			ImGui::GetIO().MouseDrawCursor = true;
			draw_panel(rt);
		}
		else if (now < g.toast_until)
		{
			char text[96];
			std::snprintf(text, sizeof(text), "Depth %.0f    Pop-out %.0f", g.last_div, g.last_zpd * POPOUT_SCALE);
			draw_toast(text, g.toast_until, now);
		}
		else if (now < g.hint_until)
		{
			draw_toast("Parallax ready. Press Insert for 3D controls.", g.hint_until, now);
		}
	}

	void write_bmp(const std::wstring &path, const uint8_t *rgba, uint32_t w, uint32_t h, bool bgra)
	{
		std::ofstream f(path, std::ios::binary);
		BITMAPFILEHEADER fh = {};
		BITMAPINFOHEADER ih = {};
		ih.biSize = sizeof(ih); ih.biWidth = static_cast<LONG>(w); ih.biHeight = -static_cast<LONG>(h);
		ih.biPlanes = 1; ih.biBitCount = 32; ih.biCompression = BI_RGB;
		fh.bfType = 0x4D42; fh.bfOffBits = sizeof(fh) + sizeof(ih); fh.bfSize = fh.bfOffBits + w * h * 4;
		f.write(reinterpret_cast<const char *>(&fh), sizeof(fh));
		f.write(reinterpret_cast<const char *>(&ih), sizeof(ih));
		std::string row(w * 4, '\0');
		for (uint32_t y = 0; y < h; ++y)
		{
			const uint8_t *src = rgba + size_t(y) * w * 4;
			for (uint32_t x = 0; x < w; ++x)
			{
				row[x * 4 + 0] = static_cast<char>(src[x * 4 + (bgra ? 0 : 2)]);
				row[x * 4 + 1] = static_cast<char>(src[x * 4 + 1]);
				row[x * 4 + 2] = static_cast<char>(src[x * 4 + (bgra ? 2 : 0)]);
				row[x * 4 + 3] = static_cast<char>(255);
			}
			f.write(row.data(), row.size());
		}
	}

	void on_present(effect_runtime *rt)
	{
		if (g_test_shot.empty() || !effect_loaded(rt))
			return;
		if (g_test_frames == 0)
		{
			g.open = true;
			g.advanced = true;
			g.depth_preview = true;
			g.snapshot = take_snapshot(rt);
		}
		if (++g_test_frames != 90)
			return;
		uint32_t w = 0, h = 0;
		rt->get_screenshot_width_and_height(&w, &h);
		const format fmt = rt->get_device()->get_resource_desc(rt->get_current_back_buffer()).texture.format;
		const bool bgra = fmt == format::b8g8r8a8_unorm || fmt == format::b8g8r8a8_unorm_srgb || fmt == format::b8g8r8a8_typeless;
		std::string pixels(size_t(w) * h * 4, '\0');
		if (w && h && rt->capture_screenshot(pixels.data()))
		{
			write_bmp(g_test_shot, reinterpret_cast<const uint8_t *>(pixels.data()), w, h, bgra);
			log_info("test screenshot written");
		}
		g_test_shot.clear();
	}

	bool on_open_overlay(effect_runtime *, bool open, input_source)
	{
		g.reshade_menu_open = open;
		if (open)
			g.open = false;
		return false;
	}

	void on_reloaded_effects(effect_runtime *rt)
	{
		g.last_div = NAN;
		g.last_zpd = NAN;
		if (g.open)
			g.snapshot = take_snapshot(rt);
	}
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
	switch (reason)
	{
	case DLL_PROCESS_ATTACH:
		g_module = module;
		if (!reshade::register_addon(module))
			return FALSE;
		reshade::register_event<reshade::addon_event::reshade_overlay>(on_overlay);
		reshade::register_event<reshade::addon_event::reshade_open_overlay>(on_open_overlay);
		reshade::register_event<reshade::addon_event::reshade_reloaded_effects>(on_reloaded_effects);
		g.three_d = read_three_d_hotkey();
		if (wchar_t shot[MAX_PATH]; GetEnvironmentVariableW(L"PARALLAX_PANEL_TEST", shot, MAX_PATH) > 0)
		{
			g_test_shot = shot;
			reshade::register_event<reshade::addon_event::reshade_present>(on_present);
		}
		log_info("panel ready (Insert)");
		break;
	case DLL_PROCESS_DETACH:
		reshade::unregister_addon(module);
		break;
	}
	return TRUE;
}
