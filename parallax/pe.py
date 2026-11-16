import struct
from dataclasses import dataclass, field
from pathlib import Path

API_DX12, API_DX11, API_DXGI, API_DX9 = "DirectX 12", "DirectX 11", "DirectX 11/12", "DirectX 9"
API_VULKAN, API_OPENGL, API_UNKNOWN = "Vulkan", "OpenGL", "Unknown"
SUPPORTED_APIS = {API_DX12, API_DX11, API_DXGI}

_API_BY_IMPORT = (
    ("d3d12.dll", API_DX12),
    ("d3d11.dll", API_DX11),
    ("dxgi.dll", API_DXGI),
    ("vulkan-1.dll", API_VULKAN),
    ("opengl32.dll", API_OPENGL),
    ("d3d9.dll", API_DX9),
)


@dataclass
class PeInfo:
    is_64bit: bool
    imports: list[str] = field(default_factory=list)

    @property
    def graphics_api(self) -> str:
        names = set(self.imports)
        for dll, api in _API_BY_IMPORT:
            if dll in names:
                return api
        return API_UNKNOWN


def _rva_to_offset(sections, rva):
    for va, vsize, raw, rsize in sections:
        if va <= rva < va + max(vsize, rsize):
            return rva - va + raw
    return None


def read_pe(path: str | Path) -> PeInfo | None:
    """Parse just the PE headers and import directory; returns None for non-PE files."""
    try:
        with open(path, "rb") as fh:
            head = fh.read(4096)
            if head[:2] != b"MZ":
                return None
            pe = struct.unpack_from("<I", head, 0x3C)[0]
            fh.seek(pe)
            hdr = fh.read(24 + 240 + 40 * 96)
            if hdr[:4] != b"PE\0\0":
                return None
            machine, nsec = struct.unpack_from("<HH", hdr, 4)
            optsz = struct.unpack_from("<H", hdr, 20)[0]
            magic = struct.unpack_from("<H", hdr, 24)[0]
            is64 = magic == 0x20B
            dd = 24 + (112 if is64 else 96)
            imp_rva = struct.unpack_from("<I", hdr, dd + 8)[0]
            sections = []
            for i in range(nsec):
                s = 24 + optsz + i * 40
                vsize, va, rsize, raw = struct.unpack_from("<IIII", hdr, s + 8)
                sections.append((va, vsize, raw, rsize))

            imports = []
            off = _rva_to_offset(sections, imp_rva) if imp_rva else None
            for _ in range(512):
                if off is None:
                    break
                fh.seek(off)
                desc = fh.read(20)
                if len(desc) < 20:
                    break
                name_rva = struct.unpack_from("<I", desc, 12)[0]
                if name_rva == 0:
                    break
                name_off = _rva_to_offset(sections, name_rva)
                if name_off is not None:
                    fh.seek(name_off)
                    raw = fh.read(64).split(b"\0", 1)[0]
                    imports.append(raw.decode("latin-1").lower())
                off += 20
            return PeInfo(is_64bit=is64 and machine == 0x8664, imports=imports)
    except (OSError, struct.error):
        return None


ANTICHEAT_MARKERS = {
    "EasyAntiCheat": ("easyanticheat", "easyanticheat_eos", "start_protected_game.exe", "eac_launcher"),
    "BattlEye": ("battleye", "beservice", "be_service", "beclient_x64.dll"),
    "Vanguard": ("vgc.exe", "vanguard"),
    "nProtect": ("gameguard",),
    "XIGNCODE": ("xigncode",),
    "Denuvo Anti-Cheat": ("denuvo-anti-cheat", "denuvo_anticheat"),
}


def detect_anticheat(game_dir: Path, max_depth: int = 2) -> list[str]:
    import os

    found = set()
    base_depth = len(Path(game_dir).parts)
    for root, dirs, files in os.walk(game_dir):
        depth = len(Path(root).parts) - base_depth
        if depth >= max_depth:
            dirs[:] = []
        for lname in (n.lower() for n in (*dirs, *files)):
            for name, markers in ANTICHEAT_MARKERS.items():
                if any(m in lname for m in markers):
                    found.add(name)
    return sorted(found)
