from parallax.library import sanitize_preset


def _preset(tmp_path, body):
    path = tmp_path / "ReShadePreset.ini"
    path.write_text(body, encoding="utf-8")
    fixed = sanitize_preset(path)
    return fixed, path.read_text(encoding="utf-8")


def test_broken_autosave_is_repaired(tmp_path):
    # What DS2's in-game autosave produced: effect off (after Ctrl+O), column interlace, depth view on.
    fixed, text = _preset(tmp_path, (
        "Techniques=\n"
        "TechniqueSorting=SuperDepth3D@SuperDepth3D.fx,Cross_Cursor@SuperDepth3D.fx\n\n"
        "[SuperDepth3D.fx]\nDivergence=35.000000\nDepth_Map_View=1\nEye_Swap=1\nStereoscopic_Mode=3\n"
    ))
    assert set(fixed) == {"Techniques", "Stereoscopic_Mode", "Depth_Map_View", "Eye_Swap"}
    assert "Techniques=SuperDepth3D@SuperDepth3D.fx\n" in text
    assert "Stereoscopic_Mode=0" in text and "Depth_Map_View=0" in text and "Eye_Swap=0" in text
    assert "Divergence=35.000000" in text  # taste settings untouched


def test_other_techniques_are_kept_and_variant_respected(tmp_path):
    fixed, text = _preset(tmp_path, (
        "Techniques=SR@SR.fx\nTechniqueSorting=SuperDepth3DNew@SuperDepth3DNew.fx,SR@SR.fx\n"
    ))
    assert fixed == ["Techniques"]
    assert "Techniques=SuperDepth3DNew@SuperDepth3DNew.fx,SR@SR.fx" in text


def test_byte_order_mark_does_not_hide_first_line(tmp_path):
    fixed, text = _preset(tmp_path, "﻿Techniques=SuperDepth3D@SuperDepth3D.fx\nStereoscopic_Mode=0\n")
    assert fixed == []
    assert text == "Techniques=SuperDepth3D@SuperDepth3D.fx\nStereoscopic_Mode=0\n"


def test_healthy_preset_is_left_alone(tmp_path):
    body = "Techniques=SuperDepth3D@SuperDepth3D.fx\n[SuperDepth3D.fx]\nStereoscopic_Mode=0\nDepth_Map_View=0\n"
    path = tmp_path / "ReShadePreset.ini"
    path.write_text(body, encoding="utf-8")
    assert sanitize_preset(path) == []
    assert path.read_text(encoding="utf-8") == body
