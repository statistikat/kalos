#!/usr/bin/env python3
"""Generate tests/jvm_x13_automatic_easter.h from the frozen Easter-battery
evidence corpus (roadmap 21-I stage 2). Sources of truth: the double-captured
JVM Easter battery (captures/), the native Tier-1 replays (replay/), and the
frozen corpora (drivers/ea-corpora.txt, byte-identical to the stage-1
td1-corpora.txt, plus the kAir array in drivers/ea_replay.cpp).

The header pins THE STREAM, not the outcomes: every captured firing carries
its full JVM likelihood stream (the baseline ll0 and the candidate arms ll[k],
AICc as raw IEEE bit patterns) and the test replays each captured stream
through the machine's own comparator (kalos::jvm_aicc_select_best) — the JVM's
answer, including the rsa5c/tdeff out->in->out round flip, is a consequence of
the pinned stream, never a literal. Every pinned decision carries its raw AICC
margin; the generator refuses to emit any case whose pinned margins fall below
0.1. Do not edit the header by hand."""
import math
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EVID = (ROOT / "validation" / "evidence" / "native" / "calendar-detection"
        / "easter")
OUT = ROOT / "tests" / "jvm_x13_automatic_easter.h"

TPLS = ["rsa4", "rsa5c", "eonotd"]
KINDS = ["clean", "tdeff", "air"]
TPL_PARAMS = {"rsa4": (0, "true"), "rsa5c": (8, "true"), "eonotd": (0, "false")}
MAX_FIRINGS = 3
# Cells whose whole EAS stream the native full-pipeline replay feeds from a
# JVM-equal state (tables/eas-firings.csv, stream_status). The tdeff cells are
# state-clean at the pre-round firing only: their re-fires sit behind the
# stage-1 refine/AMI residual (corpus README) — the ATD decision bits still
# match there and the EAS bits match on every paired re-fire except the
# rsa5c/tdeff round1.eas landing.
CLEAN_CELLS = {("rsa4", "clean"), ("rsa4", "air"), ("rsa5c", "clean"),
               ("rsa5c", "air"), ("eonotd", "clean"), ("eonotd", "air")}
# Full-pipeline final-state JVM agreement (this corpus' replay qualification):
# log/lop/orders/landed-easter equal, ll/aicc within 64 ulp.
AGREE = {("rsa4", "tdeff"), ("rsa5c", "tdeff"), ("rsa5c", "air"),
         ("eonotd", "air")}
NUM = r"-?[0-9][0-9.eE+-]*"


def bits(x: float) -> int:
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def series_from_corpora():
    out = {}
    active = None
    for line in (EVID / "drivers" / "ea-corpora.txt").read_text().splitlines():
        head = line.split()
        if head and head[0] == "series":
            active = head[1]
            out[active] = []
            continue
        if active:
            out[active].append(line)
    return out


def air_array():
    txt = (EVID / "drivers" / "ea_replay.cpp").read_text()
    m = re.search(r"const double kAir\[144\] = \{(.*?)\};", txt, re.S)
    return [v.strip().rstrip(",") for v in m.group(1).split() if v.strip()]


def parse(txt, prefix):
    """(stage_or_evt, best, [(n, eff, np, ssq, aicc), ...]) per det line."""
    tag = prefix.lower()
    stages = re.findall(r"^chain (\S*" + tag + r"\S*) r\d", txt, re.M)
    rows, seen = [], 0
    for line in txt.splitlines():
        key = f"det {prefix} "
        if key not in line:
            continue
        best = int(re.search(r"best=(-?\d+)", line).group(1))
        m = re.match(r"evt (\d+)", line)
        ident = f"evt{m.group(1)}" if m else (
            stages[seen] if seen < len(stages) else f"fire{seen}")
        seen += 1
        start = line.index(" ll0") if " ll0" in line else line.index(" ll[0]")
        blocks = []
        for chunk in re.split(r"\s(?:ll0|ll\[\d+\])\s", line[start:])[1:]:
            def field(key, chunk=chunk):
                mm = re.search(key + r"=(" + NUM + r")", chunk)
                return mm.group(1) if mm else ""
            blocks.append((field("n"), field("eff"), field("np"),
                           field("ssq"), field("aicc")))
        rows.append((ident, best, blocks))
    return rows


def jvm_facts(txt):
    def one(pat):
        m = re.search(pat, txt)
        return m.group(1) if m else ""

    return {
        "log": 1 if one(r"fact \S+ log (\S+)") == "true" else 0,
        # The JVM prints the description's LoP bit as None/LeapYear; the
        # replay prints none/LeapYear/td-column. Normalized for the pin.
        "lop": one(r"lopTransform (\S+)").replace("None", "none"),
        "orders": one(r"fact \S+ orders (\d \d \d \d \d \d)"),
        "easter": 1 if "name=easter " in txt else 0,
        "ll": float(one(r"ll (\S+) adjll") or "nan"),
        "aicc": float(one(r"adjll \S+ aicc (\S+) ssq") or "nan"),
    }


def native_facts(txt):
    m = re.search(r"^fact log=(\d) mean=(\d) orders (\d \d \d \d \d \d)$", txt,
                  re.M)
    landed = re.search(r"^landed (.*)$", txt, re.M)
    names = landed.group(1).split() if landed else []
    return {
        "log": int(m.group(1)), "mean": int(m.group(2)), "orders": m.group(3),
        "lop": "LeapYear" if re.search(r"^auto_calendar preadjust=1", txt,
                                       re.M) else
               ("td-column" if "lp" in names else "none"),
        "easter": 1 if "easter" in names else 0,
        "ll": float(re.search(r"^fact ll=(\S+)", txt, re.M).group(1)),
        "aicc": float(re.search(r"aicc=(\S+) eff=", txt).group(1)),
        "log_margin": abs(float(re.search(
            r"chain transformation .*?aicc_level=([0-9.eE+-]+) "
            r"aicc_log=([0-9.eE+-]+)", txt).group(1)) - float(re.search(
            r"chain transformation .*?aicc_level=([0-9.eE+-]+) "
            r"aicc_log=([0-9.eE+-]+)", txt).group(2))),
    }


def main():
    corpora = series_from_corpora()
    kair = air_array()
    cases = []
    for tpl in TPLS:
        for kind in KINDS:
            jtxt = (EVID / "captures" / f"{tpl}-{kind}.out").read_text()
            ntxt = (EVID / "replay" / f"replay-{tpl}-{kind}-native.out"
                    ).read_text()
            j, n = jvm_facts(jtxt), native_facts(ntxt)
            je, ne = parse(jtxt, "EAS"), parse(ntxt, "EAS")
            ja, na = parse(jtxt, "ATD"), parse(ntxt, "ATD")
            if len(je) > MAX_FIRINGS or len(ne) > MAX_FIRINGS:
                sys.exit(f"{tpl}/{kind}: more than {MAX_FIRINGS} EAS firings")
            if (tpl, kind) in AGREE:
                if j["easter"] != n["easter"]:
                    sys.exit(f"easter landing bit mismatch in the agreement "
                             f"set {tpl}/{kind}")
                if j["lop"] != n["lop"]:
                    sys.exit(f"lop/preadjust bit mismatch in the agreement "
                             f"set {tpl}/{kind}")
                if j["orders"] != n["orders"]:
                    sys.exit(f"orders mismatch in the agreement set "
                             f"{tpl}/{kind}")
            if n["log_margin"] < 0.1:
                sys.exit(f"margin gate: {tpl}/{kind} log margin "
                         f"{n['log_margin']}")
            if not (math.isfinite(j["ll"]) and math.isfinite(j["aicc"])):
                sys.exit(f"jvm final likelihood missing for {tpl}/{kind}")
            # The JVM atd0 firing always pairs with the native atd0.
            if ja and ja[0][1] != na[0][1]:
                sys.exit(f"atd0 best mismatch {tpl}/{kind}")
            fires = []
            for i in range(len(je)):
                ident, best, blocks = je[i]
                base = float(blocks[0][4])
                arms = [float(b[4]) for b in blocks[1:]]
                margin = abs(base - min(arms))
                if margin < 0.1:
                    sys.exit(f"margin gate: {tpl}/{kind} eas#{i} margin "
                             f"{margin}")
                # The pinned stream must reproduce the JVM answer through the
                # machine's own comparator semantics: the strict-< candidate
                # loop (ties keep the earlier candidate), then the strict gate
                # winner < baseline (aicDiff = 0).
                sel, val = -1, 0.0
                for k, aicc in enumerate(arms):
                    if sel < 0 or aicc < val:
                        val, sel = aicc, k
                if not (sel >= 0 and val < base):
                    sel = -1
                if sel != best:
                    sys.exit(f"comparator semantics mismatch {tpl}/{kind} "
                             f"eas#{i}: stream replay {sel} vs JVM {best}")
                clean = (tpl, kind) in CLEAN_CELLS or i == 0
                if clean and i < len(ne) and ne[i][1] != best:
                    sys.exit(f"state-clean EAS best mismatch {tpl}/{kind} "
                             f"#{i}: native {ne[i][1]} vs JVM {best}")
                fires.append(dict(
                    ident=ident, native_ident=ne[i][0] if i < len(ne) else "-",
                    best=best, margin=margin, clean=clean,
                    stream=[bits(base)] + [bits(a) for a in arms],
                    native_stream=(
                        [bits(float(b[4])) for b in ne[i][2]]
                        if i < len(ne) else []),
                    native_best=ne[i][1] if i < len(ne) else -99))
            cases.append(dict(
                tpl=tpl, kind=kind, series=kind, j=j, n=n, fires=fires,
                n_native_firings=len(ne),
                atd_jvm=[b for _, b, _ in ja], atd_native=[b for _, b, _ in na],
                agree=(tpl, kind) in AGREE))

    def arr(name, values):
        out = [f"inline const double {name}[{len(values)}] = {{"]
        for i in range(0, len(values), 8):
            out.append("    " + ", ".join(values[i:i + 8]) + ",")
        out.append("};")
        return "\n".join(out)

    lines = [
        "// Item 21-I stage-2 golden replay table for the EasterDetectionModule",
        "// battery (the regAIC easter step) and its TD interplay, generated from",
        "// validation/evidence/native/calendar-detection/easter (frozen JVM",
        "// Easter battery run1/ + native Tier-1 replays; see the corpus README).",
        "// Doubles are stored as raw IEEE bit patterns. Pins:",
        "//   - the captured stream: per firing the baseline AICC (ll0) and the",
        "//     candidate AICCs (ll[k]), replayed through jvm_aicc_select_best -",
        "//     the JVM best (including the rsa5c/tdeff out->in->out round flip)",
        "//     follows from the pinned stream, it is never stored as a literal;",
        "//   - the native replay's own stream bits and its best per ordinal",
        "//     (stream-equal where the feeding state is clean, README);",
        "//   - the ATD decision bits under the easter wiring (the stage-1",
        "//     machine, unmoved);",
        "//   - the transformation bit, the LoP fork bit, the orders and the",
        "//     landed-easter bit (JVM-pinned where agree=1, baseline otherwise),",
        "//     plus the final ll/aicc bit patterns (<= 64 ulp where agree=1).",
        "// Every pinned decision carries its raw AICC margin; all are >= 0.1.",
        "// Do not edit by hand; regenerate with",
        "// tools/gen_x13_automatic_easter_golden.py.",
        "#ifndef KALOS_TESTS_JVM_X13_AUTOMATIC_EASTER_H",
        "#define KALOS_TESTS_JVM_X13_AUTOMATIC_EASTER_H",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace golden_x13auto_eas {",
        "",
        arr("kClean", corpora["clean"]),
        arr("kTdeff", corpora["tdeff"]),
        arr("kAir", kair),
        "",
        "inline constexpr int kMaxFirings = 3;",
        "",
        "struct Firing {",
        "    const char* jvm_stage;       // JVM capture event id (evt10)",
        "    const char* native_stage;    // native chain stage (eas0, round1.eas)",
        "    std::uint64_t jvm_aicc[4];   // captured stream: ll0 then ll[0..2]",
        "    std::uint64_t native_aicc[4];// native replay stream (0 past the end)",
        "    double margin;               // |baseline - best candidate|, aicDiff 0",
        "    int jvm_best;                // JVM answer for the pinned stream",
        "    int native_best;             // native replay answer (-99: no firing)",
        "    int state_clean;             // the feeding state reproduces the JVM",
        "};",
        "",
        "struct Case {",
        "    const char* tpl;        // rsa4 | rsa5c | eonotd",
        "    const char* corpus;     // clean | tdeff | air",
        "    const double* series;",
        "    std::size_t n;",
        "    int start_year;",
        "    int td_clustering;      // request field (0 = td2, 8 = td7)",
        "    bool use_td;            // automatic_trading_days (eonotd: false)",
        "    // JVM capture facts (run1/).",
        "    int jvm_log;",
        "    const char* jvm_lop;    // LeapYear = td preadjustment, td-column,",
        "                            // None = neither",
        "    const char* jvm_orders;",
        "    int jvm_easter;         // an easter variable in the final description",
        "    // Native replay facts (replay/): the pinned current behaviour.",
        "    int native_log;",
        "    int native_mean;",
        "    const char* native_lop;",
        "    const char* native_orders;",
        "    int native_easter;",
        "    std::uint64_t native_ll;",
        "    std::uint64_t native_aicc_final;",
        "    std::uint64_t jvm_ll;",
        "    std::uint64_t jvm_aicc_final;",
        "    int n_firings;          // JVM EAS firings (the pinned ordinals)",
        "    int native_firings;",
        "    Firing firings[3];",
        "    int atd_jvm[3];         // ATD bests, ordinal-paired (JVM capture)",
        "    int atd_native[3];      // ... and the native replay",
        "    int atd_firings_jvm, atd_firings_native;",
        "    double log_margin;",
        "    bool agree;             // final state JVM-pinned (not baseline)",
        "};",
        "",
        "inline const Case kCases[] = {",
    ]
    for c in cases:
        j, n = c["j"], c["n"]
        rows = []
        for f in c["fires"]:
            ja = ", ".join(f"0x{b:016X}" for b in
                           (f["stream"] + [0] * 4)[:4])
            na = ", ".join(f"0x{b:016X}" for b in
                           (f["native_stream"] + [0] * 4)[:4])
            rows.append(f'        {{"{f["ident"]}", "{f["native_ident"]}",'
                        f' {{{ja}}}, {{{na}}}, '
                        f'{f["margin"]:.10f}, {f["best"]}, {f["native_best"]}, '
                        f'{1 if f["clean"] else 0}}},')
        atd_j = ", ".join(str(v) for v in (c["atd_jvm"] + [-1] * 3)[:3])
        atd_n = ", ".join(str(v) for v in (c["atd_native"] + [-1] * 3)[:3])
        lines.append(
            f'    {{"{c["tpl"]}", "{c["kind"]}", k{c["series"].capitalize()},'
            f" {len(kair) if c['kind'] == 'air' else len(corpora[c['kind']])},"
            f" {1949 if c['kind'] == 'air' else 1990},"
            f" {TPL_PARAMS[c['tpl']][0]}, {TPL_PARAMS[c['tpl']][1]},"
            f" {j['log']}, \"{j['lop']}\", \"{j['orders']}\", {j['easter']},"
            f" {n['log']}, {n['mean']}, \"{n['lop']}\", \"{n['orders']}\","
            f" {n['easter']},"
            f" 0x{bits(n['ll']):016X}, 0x{bits(n['aicc']):016X},"
            f" 0x{bits(j['ll']):016X}, 0x{bits(j['aicc']):016X},"
            f" {len(c['fires'])}, {c['n_native_firings']},")
        lines += ["        {"] + rows + ["        },"]
        lines.append(
            f"        {{{atd_j}}}, {{{atd_n}}}, {len(c['atd_jvm'])},"
            f" {len(c['atd_native'])}, {n['log_margin']:.10f},"
            f" {'true' if c['agree'] else 'false'}}},")
    lines += [
        "};",
        "inline constexpr std::size_t kCaseCount ="
        " sizeof(kCases) / sizeof(kCases[0]);",
        "",
        "}  // namespace golden_x13auto_eas",
        "",
        "#endif  // KALOS_TESTS_JVM_X13_AUTOMATIC_EASTER_H",
        "",
    ]
    OUT.write_text("\n".join(lines))
    print(f"wrote {OUT} ({len(cases)} cases)")


if __name__ == "__main__":
    main()
