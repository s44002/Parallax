from parallax import paths
from parallax.library import OVERLAY_KEY, patch_reshade_ini


def _ini(tmp_path, body):
    path = tmp_path / "ReShade.ini"
    path.write_text(body, encoding="utf-8")
    patch_reshade_ini(path)
    return path.read_text(encoding="utf-8")


def test_lenovo_home_key_moves_to_insert(tmp_path):
    text = _ini(tmp_path, "[GENERAL]\nEffectSearchPaths=C:\\x\n[INPUT]\nKeyOverlay=36,0,0,0\nKeyScreenshot=44,0,0,0\n")
    assert f"KeyOverlay={OVERLAY_KEY}" in text
    assert "KeyScreenshot=44,0,0,0" in text
    assert "EffectSearchPaths=.\\" in text
    assert f"IntermediateCachePath={paths.RESHADE_CACHE_DIR}" in text


def test_plain_insert_from_older_parallax_moves_to_shift_insert(tmp_path):
    # Plain Insert now belongs to the Parallax panel add-on.
    text = _ini(tmp_path, "[GENERAL]\n[INPUT]\nKeyOverlay=45,0,0,0\n")
    assert OVERLAY_KEY == "45,0,1,0"
    assert f"KeyOverlay={OVERLAY_KEY}" in text


def test_user_chosen_overlay_key_is_kept(tmp_path):
    text = _ini(tmp_path, "[GENERAL]\n[INPUT]\nKeyOverlay=113,0,0,0\n")
    assert "KeyOverlay=113,0,0,0" in text


def test_missing_input_section_is_added(tmp_path):
    text = _ini(tmp_path, "[GENERAL]\nPresetPath=x\n")
    lines = text.splitlines()
    assert lines[lines.index("[INPUT]") + 1] == f"KeyOverlay={OVERLAY_KEY}"
    assert "PresetPath=.\\ReShadePreset.ini" in text
