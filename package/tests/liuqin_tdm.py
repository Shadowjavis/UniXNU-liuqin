"""Decode the control-only XNU packets against the liuqin legacy TDM ABI."""
import ctypes as C
from pathlib import Path
import struct
import subprocess
import tempfile

pkg = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    lib = Path(tmp) / "ar.so"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-fPIC", "-shared",
                    str(pkg / "ShengAudioReach.c"), str(pkg / "ShengGpr.c"), "-o", str(lib)], check=True)
    ar = C.CDLL(str(lib))
    def packet(name, opcode, *extra):
        fn = getattr(ar, name)
        fn.argtypes = [C.POINTER(C.c_ubyte)] + [C.c_uint32] * (3 + len(extra))
        fn.restype = C.c_uint32
        buf = (C.c_ubyte * 512)()
        n = fn(buf, 512, 0x2001, 123, *extra)
        assert 40 <= n <= 512
        p = bytes(buf[:n])
        assert struct.unpack_from("<10I", p) == (n << 8 | 0x60, 0x302, 0x2001, 1, 123, opcode, 0, 0, 0, n - 40)
        for cap in range(n + 1):
            C.memset(buf, 0xa5, 512)
            assert fn(buf, cap, 0x2001, 123, *extra) == (n if cap == n else 0)
            assert bytes(buf[cap:]) == b"\xa5" * (512 - cap)
        out = []
        offset = 40
        while offset < n:
            iid, param, size, err = struct.unpack_from("<4I", p, offset)
            start = offset + 16
            end = start + size
            offset = (end + 7) & ~7
            assert offset <= n and err == 0 and not any(p[end:offset])
            out.append((iid, param, p[start:end]))
        assert offset == n
        return out

    graph = packet("ar_open_liuqin_tdm", 0x01001000)
    assert [row[:2] for row in graph] == [(1, p) for p in (0x08001001, 0x08001000, 0x08001002, 0x08001003, 0x08001004)]
    words = lambda b: struct.unpack("<" + "I" * (len(b) // 4), b)
    assert words(graph[0][2]) == (1, 0x4002, 3, 0x0800100e, 4, 2, 0x0800100f, 4, 1, 0x08001010, 4, 1)
    assert words(graph[1][2])[:3] == (1, 0x4002, 4)
    assert words(graph[2][2]) == (1, 0x4002, 0x4002, 1, 0x0700100e, 0x6021)
    assert words(graph[3][2]) == (1, 0x6021, 1, 0x08001015, 8, 1, 0, 0)
    assert words(graph[4][2]) == (0, 0)
    cfg = packet("ar_config_liuqin_tdm", 0x01001006)
    ref = [(0x0800101b, "IIHHIHHHHHH", (0, 2, 1, 1, 15, 4, 32, 0, 0, 1, 0)),
           (0x08001017, "IHHI", (48000, 24, 4, 1)),
           (0x08001018, "I", (1,)), (0x0800106a, "HH", (2, 0)),
           (0x0800113c, "IIII", (0, 0, 4, 0))]
    assert cfg == [(0x6021, param, struct.pack("<" + fmt, *v)) for param, fmt, v in ref]
    close = packet("ar_graph_command", 0x01001004, 0x01001004, 0x4002)
    assert close == [(1, 0x08001005, struct.pack("<II", 1, 0x4002))]
print("OPEN topology, 200-byte SET_CFG, CLOSE and all undersized capacities passed.")
