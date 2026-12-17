#!/usr/bin/env python3
# POSHTEN — spaja izlaz generatora (bank_phy.inc, bank_spc.inc, bank_vlt.inc) u Source/presets/FactoryBanks.h
# upotreba: python3 tools/presets/merge_banks.py tools/presets/out Source/presets/FactoryBanks.h
import sys, pathlib

src, dst = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
parts = []
for p in ("phy", "spc", "vlt"):
    f = src / f"bank_{p}.inc"
    parts.append((p, f.read_text(encoding="utf-8")))

out = ["// POSHTEN — Physical Modeling Piano by fiftyONE3",
       "// FactoryBanks.h : GENERISANO alatom tools/presets/GenerateFactoryBanks.cpp + merge_banks.py — ne mijenjati ručno.",
       "// Svaki preset je prošao renderovanje kroz pravi procesor i automatsku validaciju (vidi komentare uz presete).",
       "#pragma once",
       "namespace poshten::factory",
       "{",
       "struct BankPreset { const char* name; const char* category; const float* values; };",
       "struct Bank { const char* const* ids; int numParams; const BankPreset* presets; int numPresets; const char* const* categories; int numCategories; };",
       "namespace detail",
       "{"]
for p, txt in parts:
    # inline (C++17) umjesto static: jedna definicija u cijelom programu (ODR), inače inline bank() dijeli TU-lokalne nizove
    out.append(txt.replace("static const ", "inline const "))
out.append("} // namespace detail")
out.append("inline const Bank& bank (int e)")
out.append("{")
out.append("    using namespace detail;")
out.append("    static const Bank b[3] {")
for p, _ in parts:
    out.append(f"        {{ {p}Ids, (int) (sizeof ({p}Ids) / sizeof ({p}Ids[0])), {p}Presets, (int) (sizeof ({p}Presets) / sizeof ({p}Presets[0])), "
               f"{p}Cats, (int) (sizeof ({p}Cats) / sizeof ({p}Cats[0])) }},")
out.append("    };")
out.append("    return b[e < 0 ? 0 : (e > 2 ? 2 : e)];")
out.append("}")
out.append("} // namespace poshten::factory")
dst.write_text("\n".join(out) + "\n", encoding="utf-8")
print(dst, "napisano")
