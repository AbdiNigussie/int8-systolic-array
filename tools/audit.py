"""Audit small checked-in evidence without requiring a simulator, GPU or FPGA license."""
import csv
import math
from pathlib import Path
import subprocess as sp
import sys
from xml.etree import ElementTree

if not __debug__:
    raise RuntimeError("run with assertions enabled")
root = Path(__file__).resolve().parents[1]
def table(name):
    with (root/"results"/name).open(encoding="utf8") as f:
        return list(csv.DictReader(f))

def script(directory, *cmd):
    sp.run([sys.executable,*cmd],cwd=directory,check=True,stdout=sp.DEVNULL)

def baseline():
    original = root/"archive/handoff/results"
    rerun = root/"archive/local-baseline"
    for path in original.iterdir():
        if path.name != "compile.txt":
            assert path.read_text()==(rerun/path.name).read_text(), path
    print("PASS stored handoff versus baseline results")

def array():
    script(root,"analyze.py")
    rows=table("bandwidth.csv")
    assert len(rows)==128
    for r in rows:
        m,n,k,d,bw=[int(r[x]) for x in ("M","N","K","D","Bpc")]
        clocks=int(r["cycles"])
        assert int(r["in_bytes"])==bw*(int(r["overlap"])+int(r["wait"]))
        assert int(r["out_bytes"])==bw*int(r["drain"])
        assert clocks==sum(int(r[x]) for x in ("wait","k_steps","skew_ticks","clears","drain"))
        assert math.isclose(float(r["utilization"]),m*n*k/(clocks*d*d),abs_tol=1e-6)
    print("PASS 128 bandwidth schedules, utilization and byte accounting")

def implementation():
    from vivado import CASES
    parts=set()
    for name,(top,placement,configs) in CASES.items():
        file="vivado_wait_default.csv" if name=="wait-control" else "vivado.csv"
        rows=table(file)
        for row,(size,banks) in zip(rows,configs,strict=True):
            parts.add((row["tool"],row["part"],row["ns"]))
            assert (row["top"],row["stage"],row["placement"])==(top,"route_design",placement)
            assert (int(row["parameter"]),int(row["banks"]))==(size,banks)
            assert int(row["routable"])==int(row["routed"])>0 and int(row["errors"])==0
            assert int(row["ff"])>0 and int(row["lut_sites"])>=int(row["lut_memory"])>=0
            assert float(row["bram_tiles"])>=0 and int(row["dsp"])>=0
            assert row["setup_from"] and row["setup_to"]
            assert math.isclose(float(row["data_ns"]),float(row["logic_ns"])+float(row["route_ns"]),abs_tol=.002)
            assert all(math.isfinite(float(row[k])) for k in ("setup_slack_ns","hold_slack_ns"))
    assert len(parts)==1
    print("PASS saved Vivado route status, paths and matched settings")

baseline()
array()
implementation()
for svg in (root/"results").glob("*.svg"):
    ElementTree.parse(svg)
for wave in (root/"results").glob("*.vcd"):
    assert "$enddefinitions" in wave.read_text() and wave.stat().st_size < 150000
