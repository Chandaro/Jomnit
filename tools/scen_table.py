"""Outcome per scenario: python -I tools/scen_table.py <data dir>"""
import csv, collections, sys
r = list(csv.DictReader(open(sys.argv[1] + "/episodes.csv")))
d = collections.defaultdict(collections.Counter)
for x in r: d[x["scenario"]][x["crash_type"]] += 1
for k in sorted(d, key=lambda k: -sum(d[k].values())):
    n = sum(d[k].values())
    print(f"{k:26s} {n:4d}  fell {1 - d[k]['none'] / n:4.0%}  ", dict(d[k]))
