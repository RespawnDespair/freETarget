#!/usr/bin/env python3
"""Packs web/ into src/web_files.h, so the page is part of the firmware. --check only compares."""
import gzip
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8",
         ".json": "application/json", ".svg": "image/svg+xml"}


def build():
    web = ROOT / "web"
    files = sorted(p for p in web.rglob("*") if p.suffix in TYPES)
    out = ["// Made by tools/build_web.py from web/. Do not edit.", "#pragma once", "#include <cstddef>", "#include <cstdint>", ""]
    table = []
    for i, p in enumerate(files):
        plain = p.read_bytes()
        data = bytearray(gzip.compress(plain, 9, mtime=0))
        data[9] = 255                           # operating system: unknown, so every computer gives the same file
        out.append(f"static const uint8_t WEB_{i}[] = {{")
        out += ["  " + ",".join(map(str, data[k:k + 32])) + "," for k in range(0, len(data), 32)]
        out.append("};")
        path = "/" + p.relative_to(web).as_posix()
        table.append(f'  {{"{"/" if path == "/index.html" else path}", "{TYPES[p.suffix]}", "\\"{hashlib.sha256(plain).hexdigest()[:12]}\\"", '
                     f"WEB_{i}, sizeof(WEB_{i})}},")
    out += ["", "struct WebFile { const char* path; const char* type; const char* etag; const uint8_t* data; size_t size; };",
            "static const WebFile WEB_FILES[] = {", *table, "};", "",
            "// The cards once more, readable: they are stored with every finished card.",
            "struct WebCard { const char* id; const char* json; };", "static const WebCard WEB_CARDS[] = {"]
    for name in json.loads((web / "cards" / "index.json").read_text()):
        card = json.loads((web / "cards" / f"{name}.json").read_text())
        out.append(f'  {{"{name}", R"JSON({json.dumps(card, ensure_ascii=False, separators=(",", ":"))})JSON"}},')
    return "\n".join(out + ["};", ""])


if __name__ == "__main__":
    target = ROOT / "src" / "web_files.h"
    text = build()
    if "--check" in sys.argv:
        if not target.exists() or target.read_text() != text:
            sys.exit("src/web_files.h is out of date: run tools/build_web.py")
        print("ok web_files.h is up to date")
    else:
        target.write_text(text)
        print(f"{target.relative_to(ROOT)}: {len(text) // 1024} KB of source")
