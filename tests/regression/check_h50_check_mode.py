#!/usr/bin/env python3
"""H50-check-mode, T1-T7: HARM checks existing assertions on many traces (--check-only, --check-file,
--check-json, --fd faults) with per-file verdicts: each VCD file on its own, x/z = unknown, pending at the end of a
file holds. The traces are written by this script (small VCDs, scope top, sub-scope sub).
Usage: check_h50_check_mode.py <harm> <T1..T7>"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

harm, which = str(Path(sys.argv[1]).resolve()), sys.argv[2]
ok = True


def fail(msg):
    global ok
    ok = False
    print("FAIL:", msg)


def vcd(path, sigs):
    """sigs: name -> list of per-cycle values ('0', '1', 'x', or a bit string for a vector); the name 'sub.d' puts d
    in the sub-scope. The value of cycle i is set after the negative edge before posedge i, so HARM samples it at
    posedge i."""
    n = len(next(iter(sigs.values())))
    ids, lines = {}, ["$timescale 1ns $end", "$scope module top $end", "$var wire 1 ! clk $end"]
    sub = []
    for k, (name, vals) in enumerate(sigs.items()):
        ids[name] = chr(ord('"') + k)
        width = len(vals[0])
        decl = f"$var wire {width} {ids[name]} {name.split('.')[-1]}{f' [{width - 1}:0]' if width > 1 else ''} $end"
        (sub if name.startswith("sub.") else lines).append(decl)
    if sub:
        lines += ["$scope module sub $end"] + sub + ["$upscope $end"]
    lines += ["$upscope $end", "$enddefinitions $end"]

    def val(name, v):
        return f"b{v} {ids[name]}" if len(v) > 1 else f"{v}{ids[name]}"

    lines += ["#0", "0!"] + [val(nm, vs[0]) for nm, vs in sigs.items()]
    for i in range(n):
        lines += [f"#{10 * i + 5}", "1!", f"#{10 * i + 10}", "0!"]
        if i + 1 < n:
            lines += [val(nm, vs[i + 1]) for nm, vs in sigs.items()]
    Path(path).write_text("\n".join(lines) + "\n")


def run(d, args, expect_ok=True):
    r = subprocess.run([harm] + args + ["--psilent"], cwd=d, capture_output=True, text=True)
    log = re.sub(r"\x1b\[[0-9;]*m", "", r.stdout + r.stderr)
    if expect_ok and r.returncode != 0:
        fail(f"HARM exited {r.returncode}: {' '.join(args)}\n{log[-1500:]}")
    return r.returncode, log


def check_json(d, golden_dir, assertions, extra=(), name="out.json"):
    """--check-only on the VCDs of golden_dir with the given assertions (--check-file); returns the JSON or None."""
    (d / "ass.txt").write_text("\n".join(assertions) + "\n")
    out = d / name
    if out.exists():
        out.unlink()
    rc, log = run(d, ["--vcd-dir", str(golden_dir), "--vcd-ss", "top", "--vcd-r", "--clk", "clk", "--check-only",
                      "--check-file", "ass.txt", "--check-json", str(out)] + list(extra))
    if rc != 0 or not out.exists():
        fail(f"no JSON written ({' '.join(extra)})")
        return None
    return json.loads(out.read_text())


def by_text(j):
    return {a["text"]: a for a in j["assertions"]}


def files(a, key="golden"):
    """per-file results of an assertion, by file name"""
    return {Path(f["file"]).name: f for f in a[key]["files"]} if key == "golden" else None


with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    g = d / "g"
    g.mkdir()

    if which == "T1":
        # mined assertions with ?: and $past over sub-scope names parse back as check assertions and hold
        import random
        rnd = random.Random(1)
        n = 40
        a = [rnd.choice("01") for _ in range(n)]
        dd = [rnd.choice("01") for _ in range(n)]
        cnt = [format(rnd.randrange(16), "04b") for _ in range(n)]
        y = [cnt[i] if a[i] == "1" else "0000" for i in range(n)]
        b = ["0"] + [("1" if a[i - 1] == "1" and dd[i - 1] == "1" else "0") for i in range(1, n)]
        vcd(g / "t1.vcd", {"a": a, "b": b, "cnt": cnt, "y": y, "sub.d": dd})
        (d / "conf.xml").write_text("""<harm>
  <context name="default">
    <prop exp="a" loc="a"/>
    <prop exp="sub::d" loc="a"/>
    <prop exp="!a" loc="a"/>
    <prop exp="b == $past(a &amp;&amp; sub::d)" loc="c"/>
    <prop exp="y == (a ? cnt : 4'b0)" loc="c"/>
    <prop exp="y == (1'b0 ? 4'b0 : y)" loc="c"/>
    <template exp="G(P0 |-> P1)"/>
  </context>
</harm>
""")
        info = d / "info.json"
        rc, log = run(d, ["--vcd-dir", str(g), "--vcd-ss", "top", "--vcd-r", "--clk", "clk", "--conf", "conf.xml",
                          "--dump-assertion-info", str(info)])
        mined = [x["text"] for x in json.loads(info.read_text())["assertions"]] if info.exists() else []
        forms = {"?": any("?" in m for m in mined), "$past": any("$past" in m for m in mined)}
        if not all(forms.values()) or len(mined) < 4:
            fail(f"fixture mined {len(mined)} assertions, forms {forms}: {mined}")
        j = check_json(d, g, mined)
        if j:
            got = {a["text"]: a["golden"]["verdict"] for a in j["assertions"]}
            if len(j["assertions"]) != len(mined):
                fail(f"{len(mined)} mined, {len(j['assertions'])} checked")
            for m, a in zip(mined, j["assertions"]):
                if a["golden"]["verdict"] not in ("holds",):
                    fail(f"mined {m!r} checks as {a['golden']['verdict']}")

    elif which == "T2":
        # a |=> window that would fail only across the boundary of two files holds; the same with a --reset cut;
        # mining on the same traces keeps the assertion
        vcd(g / "g1.vcd", {"a": list("011"), "b": list("111"), "r": list("000")})
        vcd(g / "g2.vcd", {"a": list("000"), "b": list("011"), "r": list("000")})
        j = check_json(d, g, ["G({a} |=> b)"])
        if j:
            a = by_text(j)["G({a} |=> b)"]
            fs = files(a)
            if a["golden"]["verdict"] != "holds" or fs["g1.vcd"]["pending"] != 1 or fs["g2.vcd"]["verdict"] != "vacuous":
                fail(f"boundary: {json.dumps(a)}")
        (d / "conf.xml").write_text('<harm><context name="default"><prop exp="a" loc="a"/><prop exp="b" loc="c"/>'
                                    '<template exp="G(P0 |=> P1)"/></context></harm>\n')
        info = d / "info.json"
        run(d, ["--vcd-dir", str(g), "--vcd-ss", "top", "--vcd-r", "--clk", "clk", "--conf", "conf.xml",
                "--dump-assertion-info", str(info)])
        mined = [x["text"] for x in json.loads(info.read_text())["assertions"]] if info.exists() else []
        if "G({a} |=> b)" not in mined:
            fail(f"mining did not keep G({{a}} |=> b): {mined}")
        r = d / "r"
        r.mkdir()
        vcd(r / "r1.vcd", {"a": list("1100"), "b": list("1101"), "r": list("0100")})
        j = check_json(d, r, ["G({a} |=> b)"], ["--reset", "r"], "outr.json")
        jn = check_json(d, r, ["G({a} |=> b)"], [], "outn.json")
        if j and jn:
            if by_text(j)["G({a} |=> b)"]["golden"]["verdict"] != "holds":
                fail(f"--reset cut: {json.dumps(by_text(j))}")
            if by_text(jn)["G({a} |=> b)"]["golden"]["verdict"] != "fails":
                fail(f"without --reset the same trace must fail: {json.dumps(by_text(jn))}")

    elif which == "T3":
        # x/z, the end of a file, cycle 0
        vcd(g / "xa.vcd", {"a": list("100"), "b": list("0x1")})          # the only violation reads x: unknown
        vcd(g / "xb.vcd", {"a": list("1010"), "b": list("00x1")})        # violation at 0-1, x later: fails
        vcd(g / "pe.vcd", {"a": list("101"), "b": list("111")})          # holds, one attempt pending at the end
        vcd(g / "c0.vcd", {"a": list("100"), "b": list("011")})          # G({a} |-> b) fails at cycle 0
        j = check_json(d, g, ["G({a} |=> b)", "G({a} |-> b)"])
        if j:
            nx = files(by_text(j)["G({a} |=> b)"])
            want = {"xa.vcd": ("unknown", None, 0, 1), "xb.vcd": ("fails", {"start": 0, "end": 1}, 1, 0),
                    "pe.vcd": ("holds", None, 0, 0)}
            for f, (v, ff, nf, nu) in want.items():
                r = nx[f]
                if (r["verdict"], r["first_fail"], r["failing"], r["unknown"]) != (v, ff, nf, nu):
                    fail(f"G({{a}} |=> b) on {f}: {r}")
            if nx["pe.vcd"]["pending"] != 1:
                fail(f"pending on pe.vcd: {nx['pe.vcd']}")
            n0 = files(by_text(j)["G({a} |-> b)"])
            if (n0["c0.vcd"]["verdict"], n0["c0.vcd"]["first_fail"]) != ("fails", {"start": 0, "end": 0}):
                fail(f"G({{a}} |-> b) on c0.vcd: {n0['c0.vcd']}")
            if by_text(j)["G({a} |=> b)"]["golden"]["verdict"] != "fails":
                fail("the golden verdict over files: fails if any file fails")

    elif which == "T4":
        # JSON schema and values on 3 files: holds, fails (file-local cycles), vacuous
        vcd(g / "t1.vcd", {"a": list("0101"), "b": list("0101")})
        vcd(g / "t2.vcd", {"a": list("0010"), "b": list("1100")})
        vcd(g / "t3.vcd", {"a": list("000"), "b": list("101")})
        j = check_json(d, g, ["G({a} |-> b)", "G({a && !a} |-> b)"])
        if j:
            if (j.get("format"), j.get("version")) != ("harm-check", "1") or "harm" not in j:
                fail(f"header: { {k: j.get(k) for k in ('format', 'version', 'harm')} }")
            if [(Path(x["file"]).name, x["length"]) for x in j["golden"]] != [("t1.vcd", 4), ("t2.vcd", 4),
                                                                              ("t3.vcd", 3)]:
                fail(f"golden files: {j['golden']}")
            a0, a1 = j["assertions"]
            if (a0["index"], a0["context"], a0["text"], a1["index"]) != (0, "default", "G({a} |-> b)", 1):
                fail(f"assertion fields: {a0['index'], a0['context'], a0['text'], a1['index']}")
            f0 = files(a0)
            exp = {"t1.vcd": {"verdict": "holds", "first_fail": None, "failing": 0, "unknown": 0, "pending": 0,
                              "ant_hits": 2},
                   "t2.vcd": {"verdict": "fails", "first_fail": {"start": 2, "end": 2}, "failing": 1, "unknown": 0,
                              "pending": 0, "ant_hits": 0},
                   "t3.vcd": {"verdict": "vacuous", "first_fail": None, "failing": 0, "unknown": 0, "pending": 0,
                              "ant_hits": 0}}
            for f, e in exp.items():
                got = {k: f0[f].get(k) for k in e}
                if got != e:
                    fail(f"G({{a}} |-> b) on {f}: {got} != {e}")
            if a0["golden"]["verdict"] != "fails" or a1["golden"]["verdict"] != "vacuous":
                fail(f"golden verdicts: {a0['golden']['verdict']}, {a1['golden']['verdict']}")

    elif which == "T5":
        # 1 and 8 threads give the same JSON; --check-file and check="1" templates give the same JSON
        import random
        rnd = random.Random(5)
        for k in range(3):
            vcd(g / f"t{k}.vcd", {s: [rnd.choice("01") for _ in range(200)] for s in ("a", "b", "c")})
        ass = [f"G({{{x}}} |-> {y})" for x in ("a", "b", "c", "a && b", "!c") for y in ("a", "b", "c", "!a")]
        ass += [f"G({{{x}}} |=> {y})" for x in ("a", "b", "a || c") for y in ("b", "!c")]
        j1 = check_json(d, g, ass, ["--max-threads", "1"], "o1.json")
        j8 = check_json(d, g, ass, ["--max-threads", "8"], "o8.json")
        if j1 and j8 and j1 != j8:
            fail("1 and 8 threads differ")
        conf = "<harm><context name=\"default\">" + "".join(
            f'<template check="1" exp="{x.replace("&", "&amp;").replace(">", "&gt;")}"/>' for x in ass) + \
            "</context></harm>\n"
        (d / "conf.xml").write_text(conf)
        out = d / "oc.json"
        run(d, ["--vcd-dir", str(g), "--vcd-ss", "top", "--vcd-r", "--clk", "clk", "--check-only", "--conf",
                "conf.xml", "--check-json", str(out)])
        jc = json.loads(out.read_text()) if out.exists() else None
        if not jc or jc != j1:
            fail("check=\"1\" templates and --check-file differ")
            if jc:
                for x, y in zip(jc["assertions"], j1["assertions"]):
                    if x != y:
                        print(json.dumps(x)[:600]); print(json.dumps(y)[:600]); break

    elif which == "T6":
        # kill matrix: faults are files or directories of files; an assertion that fails on golden kills nothing
        vcd(g / "g1.vcd", {"a": list("0101"), "b": list("0101"), "c": list("1111")})
        vcd(g / "g2.vcd", {"a": list("1100"), "b": list("1100"), "c": list("0111")})
        fd = d / "fd"
        (fd / "m1").mkdir(parents=True)
        vcd(fd / "m1" / "x1.vcd", {"a": list("0101"), "b": list("0101"), "c": list("1111")})   # no violation
        vcd(fd / "m1" / "x2.vcd", {"a": list("1100"), "b": list("1000"), "c": list("1111")})   # breaks a |-> b
        (fd / "m2").mkdir()
        vcd(fd / "m2" / "x1.vcd", {"a": list("0101"), "b": list("0101"), "c": list("1111")})   # nothing
        vcd(fd / "m3.vcd", {"a": list("0101"), "b": list("0101"), "c": list("1110")})           # breaks c (golden too)
        j = check_json(d, g, ["G({a} |-> b)", "G({b} |-> a)", "G({a} |-> c)"], ["--fd", str(fd)])
        if j:
            if [x["name"] for x in j["faults"]] != ["m1", "m2", "m3.vcd"]:
                fail(f"faults: {j['faults']}")
            t = by_text(j)
            want = {"G({a} |-> b)": ["m1"], "G({b} |-> a)": [], "G({a} |-> c)": []}
            for k, v in want.items():
                if t[k]["kills"] != v:
                    fail(f"{k} kills {t[k]['kills']}, expected {v}")
            if t["G({a} |-> c)"]["golden"]["verdict"] != "fails":
                fail("G({a} |-> c) should fail on golden (g2 cycle 0)")
            fv = {x["name"]: x["verdict"] for x in t["G({a} |-> b)"]["faults"]}
            if fv != {"m1": "fails", "m2": "holds", "m3.vcd": "holds"}:
                fail(f"fault verdicts of G({{a}} |-> b): {fv}")

    elif which == "T7":
        # --check-only mines nothing: the mining templates are ignored, only the check templates are checked
        vcd(g / "t1.vcd", {"a": list("0101"), "b": list("0101")})
        (d / "conf.xml").write_text('<harm><context name="default"><prop exp="a" loc="a"/><prop exp="b" loc="c"/>'
                                    '<template exp="G(P0 |-> P1)"/>'
                                    '<template check="1" exp="G({b} |-&gt; a)"/></context></harm>\n')
        out = d / "o.json"
        info = d / "info.json"
        rc, log = run(d, ["--vcd-dir", str(g), "--vcd-ss", "top", "--vcd-r", "--clk", "clk", "--check-only",
                          "--conf", "conf.xml", "--check-json", str(out), "--dump-assertion-info", str(info)])
        j = json.loads(out.read_text()) if out.exists() else None
        if not j or [a["text"] for a in j["assertions"]] != ["G({b} |-> a)"]:
            fail(f"check-only assertions: {j and [a['text'] for a in j['assertions']]}")
        if info.exists() and json.loads(info.read_text())["assertions"]:
            fail("check-only mined assertions")
        if "Mining" in log and "context" in log.split("Mining", 1)[1][:30]:
            fail("check-only started mining")
    else:
        fail(f"unknown test {which}")

print("OK" if ok else "FAILED")
sys.exit(0 if ok else 1)
