# SPDX-License-Identifier: Apache-2.0
"""Generate pt_elements_data.c from PubChem (public domain) + data/stories.json.

    python components/app_elements/tools/gen_elements.py

Display strings are formatted here (units, superscripts, °C/K) so the device
never formats numbers. Ranks (0..1000) place each value among all known values,
exactly like the confirmed HTML prototype. Commit the script and the output.
"""
import csv
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
DATA = HERE / "data"
OUT = HERE / "pt_elements_data.c"

# IUPAC spellings where PubChem uses the US ones.
IUPAC_NAMES = {13: "Aluminium", 55: "Caesium"}

CATEGORIES = ["Alkali metal", "Alkaline earth metal", "Transition metal", "Post-transition metal",
              "Metalloid", "Nonmetal", "Halogen", "Noble gas", "Lanthanide", "Actinide"]
PLURALS = ["Alkali metals", "Alkaline earth", "Transition metals", "Post-transition", "Metalloids",
           "Nonmetals", "Halogens", "Noble gases", "Lanthanides", "Actinides"]
NOBLE = ["He", "Ne", "Ar", "Kr", "Xe", "Rn"]
SUP = str.maketrans("0123456789", "⁰¹²³⁴⁵⁶⁷⁸⁹")
PROPS = ["m", "d", "mp", "bp", "en", "ie", "ea", "ar"]


def num(s):
    try:
        return float(s)
    except ValueError:
        return None


def position(z):
    if 57 <= z <= 71:
        return z - 57 + 3, 9
    if 89 <= z <= 103:
        return z - 89 + 3, 10
    if z == 1:
        return 1, 1
    if z == 2:
        return 18, 1
    if z <= 10:
        return (z - 2 if z <= 4 else z + 8), 2
    if z <= 18:
        return (z - 10 if z <= 12 else z), 3
    if z <= 36:
        return z - 18, 4
    if z <= 54:
        return z - 36, 5
    if z <= 86:
        return (z - 54 if z <= 56 else z - 68), 6
    return (z - 86 if z <= 88 else z - 100), 7


def trim(x):
    """Number as PubChem wrote it, without a trailing .0"""
    s = repr(x) if isinstance(x, float) else str(x)
    return s[:-2] if s.endswith(".0") else s


def fmt_mass(m):
    if m is None:
        return "—"
    if m >= 100:
        return f"{m:.2f}"
    return f"{m:.3f}".rstrip("0").rstrip(".")


def fmt_c(k):
    c = k - 273.15
    return f"{c:.1f} °C" if -100 < c < 100 else f"{c:.0f} °C"


def precision3(x):
    s = f"{x:.3g}"
    return s


def fmt_density(e):
    if e["d"] is None:
        return ""
    if e["st"] == "gas" and not e["exp"]:
        return f"{precision3(e['d'] * 1000)} g/L"
    return f"{precision3(e['d'])} g/cm³" if e["d"] < 1 else f"{e['d']:.2f} g/cm³"


def c_str(s):
    out = []
    for b in s.encode("utf-8"):
        if b == 0x22:
            out.append('\\"')
        elif b == 0x5C:
            out.append("\\\\")
        elif 32 <= b < 127:
            out.append(chr(b))
        else:
            out.append(f"\\{b:03o}")
    return '"' + "".join(out) + '"'


def main():
    rows = list(csv.DictReader(open(DATA / "pubchem.csv", encoding="utf-8")))
    stories = json.load(open(DATA / "stories.json", encoding="utf-8"))
    core, els = {}, []
    for r in rows:
        z = int(r["AtomicNumber"])
        raw = r["ElectronConfiguration"]
        predicted = "(predicted)" in raw or "(calculated)" in raw
        conf = raw.replace("(predicted)", "").replace("(calculated)", "").strip()
        subs = []
        m = re.match(r"\[(\w+)\]\s*(.*)", conf)
        own = conf
        if m:
            subs += core[m.group(1)]
            own = m.group(2)
        listed = re.findall(r"(\d)([spdf])(\d+)", own)
        subs += [(int(n), l, int(c)) for n, l, c in listed]
        if r["Symbol"] in NOBLE:
            core[r["Symbol"]] = subs
        shells = [0] * 7
        for n, _, c in subs:
            shells[n - 1] += c
        while shells and shells[-1] == 0:
            shells.pop()
        x, y = position(z)
        st = r["StandardState"].replace("Expected to be a ", "").lower()
        pretty = re.sub(r"(\d[spdf])(\d+)", lambda q: q.group(1) + q.group(2).translate(SUP), conf)
        pretty = pretty.replace("]", "] ").replace("  ", " ")
        last = [f"{n}{l}{c}" for n, l, c in subs[-2:]]
        els.append(dict(
            z=z, s=r["Symbol"], n=IUPAC_NAMES.get(z, r["Name"]), c=CATEGORIES.index(r["GroupBlock"]), x=x, y=y,
            g=x if y <= 7 else 3, p={1: 1, 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7, 9: 6, 10: 7}[y],
            st=st, exp=r["StandardState"].startswith("Expected"), pred=predicted, sh=shells,
            yr=0 if r["YearDiscovered"] == "Ancient" else int(r["YearDiscovered"]),
            m=num(r["AtomicWeight"]), d=num(r["Density"]), mp=num(r["MeltingPoint"]), bp=num(r["BoilingPoint"]),
            en=num(r["Electronegativity"]), ie=num(r["IonizationEnergy"]), ea=num(r["ElectronAffinity"]),
            ar=num(r["AtomicRadius"]), conf=pretty, outer=last, ox=r["OxidationStates"] or "—",
        ))

    def ranker(key):
        vals = sorted(e[key] for e in els if e[key] is not None and e[key] > 0)

        def rank(x):
            if x is None:
                return -1
            i = next(k for k, v in enumerate(vals) if v >= x) if x <= vals[-1] else len(vals) - 1
            return round(1000 * i / (len(vals) - 1))
        return rank
    rankers = [ranker(k) for k in PROPS]

    missing = []
    lines = [
        "// SPDX-License-Identifier: Apache-2.0",
        "// Generated by tools/gen_elements.py from PubChem (public domain) and data/stories.json. Do not edit.",
        '#include "pt_elements.h"',
        "#include <stddef.h>",
        "",
        "static const pt_element_t ELEMENTS[PT_ELEMENT_COUNT] = {",
    ]
    for e in els:
        story = stories.get(str(e["z"]))
        if not story:
            missing.append(e["z"])
            story = {"by": "", "name": "", "text": "", "uses": []}
        year = story.get("year", e["yr"])
        block = "f" if e["y"] >= 9 else "s" if (e["x"] <= 2 or e["z"] == 2) else "d" if e["x"] <= 12 else "p"
        values = [
            fmt_mass(e["m"]) + " u" if e["m"] is not None else "",
            fmt_density(e),
            fmt_c(e["mp"]) if e["mp"] is not None else "",
            fmt_c(e["bp"]) if e["bp"] is not None else "",
            f"{trim(e['en'])} Pauling" if e["en"] is not None else "",
            f"{trim(e['ie'])} eV" if e["ie"] is not None else "",
            f"{trim(e['ea'])} eV" if e["ea"] is not None else "",
            f"{trim(e['ar'])} pm" if e["ar"] is not None else "",
        ]
        by = story["by"]
        if by.startswith("Known"):
            by = ""
        state = {"solid": "PT_STATE_SOLID", "liquid": "PT_STATE_LIQUID", "gas": "PT_STATE_GAS"}[e["st"]]
        sh = ", ".join(str(v) for v in e["sh"])
        ranks = ", ".join(str(rk(e[k])) for rk, k in zip(rankers, PROPS))
        lines += [
            "    {",
            f"        .z = {e['z']}, .col = {e['x']}, .row = {e['y']}, .group = {e['g']}, .period = {e['p']},",
            f"        .category = {e['c']}, .state = {state}, .block = PT_BLOCK_{block.upper()},",
            f"        .state_expected = {'true' if e['exp'] else 'false'}, .config_predicted = {'true' if e['pred'] else 'false'},",
            f"        .shell_count = {len(e['sh'])}, .shells = {{{sh}}}, .year = {year},",
            f"        .rank = {{{ranks}}},",
            f"        .symbol = {c_str(e['s'])}, .name = {c_str(e['n'])}, .mass = {c_str(fmt_mass(e['m']))},",
            "        .value = {" + ", ".join(c_str(v) for v in values) + "},",
            f"        .melt_k = {c_str(trim(e['mp']) + ' K' if e['mp'] is not None else '')},"
            f" .boil_k = {c_str(trim(e['bp']) + ' K' if e['bp'] is not None else '')},",
            f"        .config = {c_str(e['conf'])},",
            f"        .outer = {{{c_str(e['outer'][0])}, {c_str(e['outer'][1] if len(e['outer']) > 1 else '')}}},",
            f"        .oxidation = {c_str(e['ox'])},",
            f"        .discoverer = {c_str(by)},",
            f"        .name_origin = {c_str(story['name'])},",
            f"        .story = {c_str(story['text'])},",
            f"        .uses = {c_str('|'.join(story['uses']))},",
            "    },",
        ]
    lines += [
        "};",
        "",
        "static const char *const CATEGORY_NAMES[PT_CAT_COUNT] = {" + ", ".join(c_str(c) for c in CATEGORIES) + "};",
        "static const char *const CATEGORY_PLURALS[PT_CAT_COUNT] = {" + ", ".join(c_str(c) for c in PLURALS) + "};",
        "",
        "const pt_element_t *pt_element(int index)",
        "{",
        "    return (index >= 0 && index < PT_ELEMENT_COUNT) ? &ELEMENTS[index] : NULL;",
        "}",
        "",
        "const char *pt_category_name(pt_category_t c)",
        "{",
        '    return (unsigned)c < PT_CAT_COUNT ? CATEGORY_NAMES[c] : "";',
        "}",
        "",
        "const char *pt_category_plural(pt_category_t c)",
        "{",
        '    return (unsigned)c < PT_CAT_COUNT ? CATEGORY_PLURALS[c] : "";',
        "}",
        "",
    ]
    OUT.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"wrote {OUT.name}: {len(els)} elements, {OUT.stat().st_size} bytes")
    if missing:
        print(f"WARNING: {len(missing)} elements without a story: {missing[:12]}{'...' if len(missing) > 12 else ''}")
        if "--strict" in sys.argv:
            sys.exit(1)


if __name__ == "__main__":
    main()
