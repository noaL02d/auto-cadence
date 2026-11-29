"""Minimal PE scanner: headers, sections, imports, and string families.

Read-only. Used to inventory what a Cadence executable advertises about
itself (SKILL entry points, product names, module names).
"""

import json
import re
import struct
import sys
from collections import Counter
from pathlib import Path


def read_pe(path: Path) -> dict:
    data = path.read_bytes()
    out = {"file": str(path), "size": len(data)}
    if data[:2] != b"MZ":
        out["error"] = "not MZ"
        return out
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    if data[e_lfanew:e_lfanew + 4] != b"PE\0\0":
        out["error"] = "no PE signature"
        return out
    machine, nsect, tstamp, _, _, opt_size, chars = struct.unpack_from(
        "<HHIIIHH", data, e_lfanew + 4)
    out.update({
        "machine": hex(machine),
        "sections": nsect,
        "timestamp": tstamp,
        "characteristics": hex(chars),
    })
    opt_off = e_lfanew + 24
    magic = struct.unpack_from("<H", data, opt_off)[0]
    out["opt_magic"] = hex(magic)
    if magic == 0x20B:
        image_base = struct.unpack_from("<Q", data, opt_off + 24)[0]
        out["image_base"] = hex(image_base)
        out["subsystem"] = struct.unpack_from("<H", data, opt_off + 68)[0]
        ndd = struct.unpack_from("<I", data, opt_off + 108)[0]
        dd_off = opt_off + 112
    else:
        image_base = struct.unpack_from("<I", data, opt_off + 28)[0]
        out["image_base"] = hex(image_base)
        out["subsystem"] = struct.unpack_from("<H", data, opt_off + 68)[0]
        ndd = struct.unpack_from("<I", data, opt_off + 92)[0]
        dd_off = opt_off + 96

    sect_off = opt_off + opt_size
    sections = []
    for i in range(nsect):
        name, vsize, vaddr, rsize, raddr = struct.unpack_from(
            "<8sIIII", data, sect_off + i * 40)
        sections.append({
            "name": name.rstrip(b"\0").decode("latin1"),
            "vsize": vsize,
            "vaddr": vaddr,
            "rawsize": rsize,
            "rawaddr": raddr,
        })
    out["section_list"] = sections

    # Import directory is data directory entry 1.
    imports = {}
    if ndd > 1:
        imp_rva, imp_size = struct.unpack_from("<II", data, dd_off + 8)
        out["import_dir"] = {"rva": imp_rva, "size": imp_size}
        imports = parse_imports(data, imp_rva, sections)
    out["import_dlls"] = sorted(imports)
    out["import_count"] = sum(len(v) for v in imports.values())
    out["imports"] = imports
    return out


def rva_to_off(rva: int, sections: list) -> int:
    for s in sections:
        if s["vaddr"] <= rva < s["vaddr"] + max(s["vsize"], s["rawsize"]):
            return rva - s["vaddr"] + s["rawaddr"]
    return -1


def parse_imports(data: bytes, imp_rva: int, sections: list) -> dict:
    result = {}
    if imp_rva <= 0:
        return result
    off = rva_to_off(imp_rva, sections)
    if off < 0:
        return result
    for _ in range(512):
        try:
            ilt, tstamp, fwd, name_rva, iat = struct.unpack_from("<IIIII", data, off)
        except struct.error:
            break
        if name_rva == 0:
            break
        name_off = rva_to_off(name_rva, sections)
        if name_off < 0:
            break
        end = data.index(b"\0", name_off)
        dll = data[name_off:end].decode("latin1", "replace")
        funcs = []
        thunk = ilt or iat
        if thunk:
            t_off = rva_to_off(thunk, sections)
            if t_off > 0:
                for i in range(4096):
                    v = struct.unpack_from("<Q", data, t_off + i * 8)[0]
                    if v == 0:
                        break
                    if not (v >> 63):
                        f_off = rva_to_off(v & 0x7FFFFFFF, sections)
                        if f_off > 2:
                            fend = data.index(b"\0", f_off + 2)
                            funcs.append(data[f_off + 2:fend].decode("latin1", "replace"))
        result[dll] = funcs
        off += 20
    return result


STR_RE = re.compile(rb"[\x20-\x7e]{6,}")
SKILL_RE = re.compile(r"\baxl[A-Za-z][A-Za-z0-9_]{2,}")
FEATURE_RE = re.compile(r"\b(?:SIP\d{3,4}|PA\d{4}|PCB\d{4}|ORCAD[A-Za-z0-9_]*)\b")


def scan_strings(path: Path, limit_bytes: int = 400 * 1024 * 1024) -> dict:
    data = path.read_bytes()[:limit_bytes]
    strings = [m.group().decode("latin1") for m in STR_RE.finditer(data)]
    axl = Counter()
    feat = Counter()
    for s in strings:
        for m in SKILL_RE.findall(s):
            axl[m] += 1
        for m in FEATURE_RE.findall(s):
            feat[m] += 1
    return {
        "string_count": len(strings),
        "axl_symbols": len(axl),
        "axl_top": axl.most_common(40),
        "feature_tokens": len(feat),
        "feature_top": feat.most_common(40),
        "long_string_samples": sorted(strings, key=len, reverse=True)[:15],
    }


def main() -> int:
    exe = Path(sys.argv[1])
    out = Path(sys.argv[2])
    info = read_pe(exe)
    info["strings"] = scan_strings(exe)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(info, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"wrote {out}  sections={info.get('sections')}  imports={info.get('import_count')}  "
          f"strings={info['strings']['string_count']}  axl={info['strings']['axl_symbols']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
