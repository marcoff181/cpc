"""Merge the PBS .o files in each results/<folder> into results/<folder>/merged.tsv."""
from pathlib import Path

for folder in Path("results").iterdir():
    if not folder.is_dir():
        continue
    with open(folder / "merged.tsv", "w") as out:
        need_header = True
        for path in sorted(folder.glob("*.o")):
            keys, values = zip(*(p.split(":") for p in path.stem[2:].split("_")))
            lines = path.read_text().strip().splitlines()
            if not lines:
                continue
            if need_header:
                print(*keys, lines[0], sep="\t", file=out)
                need_header = False
            for row in lines[1:]:
                print(*values, row, sep="\t", file=out)
