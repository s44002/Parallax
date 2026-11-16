from pathlib import Path

import pytest

from parallax import injector, lenovo, paths, reshade


@pytest.fixture
def official_dir(tmp_path, monkeypatch):
    monkeypatch.setattr(paths, "OFFICIAL_RESHADE_DIR", tmp_path)
    return tmp_path


def _fake_payload() -> lenovo.Payload:
    return lenovo.Payload(reshade_dll=Path("lenovo/ReShade64.dll"), files=[])


def test_newest_cached_version_wins(official_dir):
    for version in ("6.2.0", "6.10.1", "6.8.0"):
        (official_dir / version).mkdir()
        (official_dir / version / "ReShade64.dll").write_bytes(b"x")
    assert reshade.cached_dll() == official_dir / "6.10.1" / "ReShade64.dll"


def test_falls_back_to_lenovo_when_download_fails(official_dir, monkeypatch):
    def offline():
        raise reshade.ReShadeError("offline")

    monkeypatch.setattr(reshade, "ensure_latest", offline)
    assert injector._reshade_dll(_fake_payload()) == Path("lenovo/ReShade64.dll")


def test_unsigned_download_is_rejected(official_dir, monkeypatch):
    class FakeResponse:
        def __enter__(self):
            return self

        def __exit__(self, *exc):
            return False

        def read(self, *args):
            return b""

    monkeypatch.setattr(reshade.urllib.request, "urlopen", lambda *a, **k: FakeResponse())
    monkeypatch.setattr(reshade, "_signer_thumbprint", lambda path: "DEADBEEF")
    with pytest.raises(reshade.ReShadeError, match="not signed"):
        reshade.download("9.9.9", "https://reshade.me/downloads/x.exe")
    assert not (official_dir / "9.9.9").exists()
