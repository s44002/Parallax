"""Extract BOE's weaving shaders from Lenovo 3D Studio's SOT.dll (BOE.SOT Unity SDK).

The shaders ship as a UnityFS asset bundle written into a C# string literal ("85_110_105_..." = the bytes of
"UnityFS..."), which lives in the assembly's user-string heap as UTF-16. This finds those strings without a
decompiler, unpacks the bundle (LZ4/LZMA) and writes every DXBC blob plus readable GLSL strings.

    python -I extract_boe_shaders.py "<...>\\3DStudio_Data\\Managed\\SOT.dll" <out_dir>

Windows bundle DXBC order (as found 2026-11): 0 = dynamicinterweaving_eye_rc DoubleTexture (used on this panel),
2 = _rc SingleTexture, 3 = standard DoubleTexture, 5 = standard SingleTexture; 1 and 4 are tiny stubs.
"""
import lzma
import re
import struct
import sys
from pathlib import Path

PREFIX = '85_110_105_116_121_70_83_'  # "UnityFS"


def lz4_block(src: bytes, size: int) -> bytes:
    out = bytearray()
    i = 0
    while i < len(src):
        token = src[i]; i += 1
        lit = token >> 4
        if lit == 15:
            while True:
                b = src[i]; i += 1; lit += b
                if b != 255:
                    break
        out += src[i:i + lit]; i += lit
        if i >= len(src) or len(out) >= size:
            break
        off = src[i] | (src[i + 1] << 8); i += 2
        ml = token & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1; ml += b
                if b != 255:
                    break
        ml += 4
        start = len(out) - off
        for k in range(ml):
            out.append(out[start + k])
    return bytes(out)


def decompress(data: bytes, kind: int, size: int) -> bytes:
    if kind == 0:
        return data
    if kind == 1:
        props, dict_size = data[0], struct.unpack('<I', data[1:5])[0]
        lc, rem = props % 9, props // 9
        lp, pb = rem % 5, rem // 5
        filt = {'id': lzma.FILTER_LZMA1, 'lc': lc, 'lp': lp, 'pb': pb, 'dict_size': dict_size}
        return lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[filt]).decompress(data[5:], size)
    return lz4_block(data, size)


def read_cstr(b: bytes, p: int):
    e = b.index(b'\0', p)
    return b[p:e].decode('latin1'), e + 1


def unpack_unityfs(raw: bytes) -> bytes:
    p = 0
    sig, p = read_cstr(raw, p)
    assert sig == 'UnityFS', sig
    version = struct.unpack('>I', raw[p:p + 4])[0]; p += 4
    _, p = read_cstr(raw, p)
    _, p = read_cstr(raw, p)
    _size, csize, usize, flags = struct.unpack('>qIII', raw[p:p + 20]); p += 20
    if version >= 7:
        p = (p + 15) & ~15
    if flags & 0x80:
        info_raw = raw[len(raw) - csize:]
    else:
        info_raw = raw[p:p + csize]; p += csize
    info = decompress(info_raw, flags & 0x3F, usize)
    q = 16
    nblocks = struct.unpack('>i', info[q:q + 4])[0]; q += 4
    blocks = []
    for _ in range(nblocks):
        us, cs, bf = struct.unpack('>IIH', info[q:q + 10]); q += 10
        blocks.append((us, cs, bf))
    if flags & 0x200:
        p = (p + 15) & ~15
    out = bytearray()
    for us, cs, bf in blocks:
        out += decompress(raw[p:p + cs], bf & 0x3F, us); p += cs
    return bytes(out)


def find_bundles(dll: bytes) -> list[bytes]:
    text = dll.decode('utf-16-le', errors='ignore')
    found = []
    for m in re.finditer(re.escape(PREFIX) + r'[0-9_]+', text):
        found.append(bytes(int(x) for x in m.group(0).split('_') if x))
    # The heap is UTF-16 at either byte alignment; try the odd one too
    if not found:
        text = dll[1:].decode('utf-16-le', errors='ignore')
        for m in re.finditer(re.escape(PREFIX) + r'[0-9_]+', text):
            found.append(bytes(int(x) for x in m.group(0).split('_') if x))
    return found


def main(dll_path: str, out_dir: str) -> int:
    out = Path(out_dir); out.mkdir(parents=True, exist_ok=True)
    bundles = find_bundles(Path(dll_path).read_bytes())
    print(f'{len(bundles)} shader bundles found')
    for n, raw in enumerate(bundles):
        data = unpack_unityfs(raw)
        has_dxbc = b'DXBC' in data
        kind = 'windows' if has_dxbc else 'android'
        (out / f'bundle_{kind}.bin').write_bytes(data)
        if has_dxbc:
            i, k = 0, 0
            while (i := data.find(b'DXBC', i)) >= 0:
                size = struct.unpack('<I', data[i + 24:i + 28])[0]
                (out / f'boe_dxbc_{k}.bin').write_bytes(data[i:i + size])
                print(f'  windows DXBC {k}: offset {i}, {size} bytes')
                i += max(size, 4); k += 1
        else:
            strings = re.findall(rb'[\x09\x0a\x0d\x20-\x7e]{40,}', data)
            (out / 'android_glsl.txt').write_bytes(b'\n\n=====\n\n'.join(strings))
            print(f'  android GLSL: {len(strings)} strings')
    return 0 if bundles else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1], sys.argv[2]))
