#!/usr/bin/env python3
"""
usage: gen.py scaling.toml job_template.sh results/scaling/<ts>

[pbs.product] -> cartesian product -> one rendered .sh (one PBS job) per row
[mpirun.product] -> cartesian product -> generates lines of mpi run
[pbs.derive] / [cases.derive]: {key: "expression"} evaluated per row, in the
    order the keys appear in the TOML

see job_template.sh to understand expected template structure
"""
import itertools, sys, tomllib
from pathlib import Path

def product(table):
    keys = list(table)
    return [dict(zip(keys, vals)) for vals in itertools.product(*table.values())]

def derive(rows, exprs):
    for row in rows:
        for key, expr in exprs.items():  # TOML order -> later exprs may use earlier keys
            row[key] = eval(expr, {"__builtins__": {}}, row)
    return rows

toml_path, out = sys.argv[1:3]
cfg = tomllib.load(open(toml_path, "rb"))
out = Path(out)
out.mkdir(parents=True, exist_ok=True)

bin_dir = cfg["bin_dir"]
pbs_rows = derive(product(cfg["pbs"]["product"]), cfg["pbs"].get("derive", {}))
mpirun_rows = derive(product(cfg["mpirun"]["product"]), cfg["mpirun"].get("derive", {}))

header = None
for (i,pbs) in enumerate(pbs_rows):
    job_name = f"{i:02d}" + ''.join(f"_{k}:{v}" for k,v in pbs.items())

    lines = ["#!/bin/bash"]
    lines += [f"#PBS -{k} {v.format(**pbs)}" for k, v in cfg["pbs"]["directives"].items()]
    lines += cfg["init"]["commands"]
    lines.append("")

    tsv_header_parameters = [ str(k) for k in mpirun_rows[0].keys()]
    tsv_header_results = [
        "C",
        "estimate" ,
        "t_update_mean",
        "t_update_stdv",
        "t_merge_mean",
        "t_merge_stdv",
        "t_estimate_mean",
        "t_estimate_stdv"
        "t_total_mean",
        "t_total_stdv"
    ]
    tsv_header ="\t".join(tsv_header_parameters + tsv_header_results)
    lines  += [f"echo '{tsv_header}'"]

    for case in mpirun_rows:
        row = {**pbs, "bin_dir": bin_dir, **case}
        lines.append(cfg["mpirun"]["command"].format(**row))

    script = out / f"{job_name}.sh"
    script.write_text("\n".join(lines) + "\n")
    script.chmod(0o755)

print(out)
