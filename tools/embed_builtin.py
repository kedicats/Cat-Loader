#!/usr/bin/env python3
"""Rebuild embedded Lua bytes from the checked-in sources (including NUL)."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sources = (("CREDIT", "credit.lua"), ("NETLIB", "netlib.lua"), ("CONSOLE", "error_console.lua"), ("MANAGER", "mod_manager.lua"), ("RENDER", "render.lua"))
sections = []
for symbol, filename in sources:
    data = (ROOT / "loader/builtin" / filename).read_bytes()
    if symbol=="RENDER": sections.append("#ifdef ML_RENDER_HUD\n")
    sections.append("static const unsigned char BI_" + symbol + "[] = {" +
                    ",".join(map(str, data + b"\0")) + "};\n" +
                    "static const size_t BI_" + symbol + "_len = " + str(len(data)) + ";\n")
    if symbol=="RENDER": sections.append("#endif\n")
(ROOT / "loader/src/builtin_data.h").write_text("\n".join(sections))
print("Embedded Lua sources synchronized")
