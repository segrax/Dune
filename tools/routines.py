"""Inventory Dune CD's IDA routines and link evidence without inferring parity."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "docs/routines.tsv"
DIGEST = "5f30aeb84d67cf2e053a83c09c2890f010f2e25ee877ebec58ea15c5b30cfff9"


def export():
    exe = (ROOT / "data/DNCDPRG.EXE").read_bytes()
    if hashlib.sha256(exe).hexdigest() != DIGEST:
        raise ValueError("Unexpected CD executable")
    # Keep each response below IDA MCP's output limit and detect truncation.
    for start in range(0x10000, 0x1f4b0, 0x800):
        code = f"""
import idautils, ida_nalt, ida_funcs, idc
assert ida_nalt.retrieve_input_file_sha256().hex() == '{DIGEST}'
for a in idautils.Functions({start}, {min(start+0x800,0x1f4b0)}):
    print('%05X\\t%s' % (a, idc.get_func_name(a)))
print('end')
"""
        request = {"jsonrpc": "2.0", "id": start, "method": "tools/call",
                   "params": {"name": "py_eval", "arguments": {"code": code}}}
        query = urllib.request.Request("http://127.0.0.1:13338/mcp",
                                       json.dumps(request).encode(),
                                       {"Content-Type": "application/json"})
        with urllib.request.urlopen(query, timeout=15) as reply:
            data = json.load(reply)["result"]["structuredContent"]
        lines = data["stdout"].splitlines()
        if data["stderr"] or not lines or lines[-1] != "end":
            raise ValueError(f"Bad response at {start:X}: {data['stderr']}")
        for line in lines[:-1]:
            if line == "end" or not line: continue
            if "\t" not in line: raise ValueError(repr(line))
            address, name = line.split("\t")
            # IDA includes a function straddling the start of the interval.
            if start <= int(address, 16) < start + 0x800:
                yield address, name


def comments():
    # References are leads only. A comment may cite a caller or a data entry.
    refs = {}
    for path in sorted((ROOT / "src").glob("*.c")):
        code = path.read_text(encoding="utf-8")
        for block in re.finditer(r"/\*.*?\*/|//[^\n]*", code, re.S):
            for address in re.findall(r"\b1[0-9a-fA-F]{4}\b", block[0]):
                line = code.count("\n", 0, block.start()) + 1
                refs.setdefault(address.upper(), set()).add(f"{path.name}:{line}")
    return refs


def read_reviews():
    reviews = {}
    sources = {p.name: p.read_text(encoding="utf-8") for p in (ROOT / "src").glob("*.c")}
    with (ROOT / "docs/review.tsv").open(encoding="utf-8") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            address = row["address"]
            if address in reviews or not row["evidence"]:
                raise ValueError(f"Duplicate or undocumented review at {address}")
            if row['status'] in ('missing', 'platform') and not row['native']:
                reviews[address] = row
                continue
            if row["status"] not in ("matched", "translated", "partial"):
                raise ValueError(f"Unknown status at {address}")
            for entry in row["native"].split(";"):
                filename, function = entry.strip().split(":")
                pattern = r"^\w[\w \t*]*\(?\b" + re.escape(function) + r"\)?\s*\("
                if not re.search(pattern, sources.get(filename, ""), re.M):
                    raise ValueError(f"Unknown native routine at {address}: {entry}")
            reviews[address] = row
    return reviews


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ida", action="store_true", help="refresh starts and names from port 13338")
    args = parser.parse_args()
    if args.ida:
        entries = list(export())
    else:
        with TABLE.open(encoding="utf-8") as f:
            entries = [(r["address"], r["ida"]) for r in csv.DictReader(f, delimiter="\t")]
    addresses = [a for a, _ in entries]
    if len(entries) < 1000 or addresses != sorted(set(addresses)):
        raise ValueError("Incomplete or duplicate IDA inventory")
    reviews = read_reviews()
    if reviews.keys() - set(addresses):
        raise ValueError(f"Unknown routine starts: {reviews.keys() - set(addresses)}")
    refs = comments()
    rows = ["address\tida\tstatus\tnative\tevidence\tcomment_leads"]
    for a, name in entries:
        review = reviews.get(a, {})
        rows.append("\t".join([a, name, review.get("status", "unreviewed"),
                     review.get("native", ""), review.get("evidence", ""),
                     ", ".join(sorted(refs.get(a, ())))]))
    TABLE.write_text("\n".join(rows)+"\n", encoding="utf-8")
    print(f"{len(entries)} function starts, {len(reviews)} manual entries")


if __name__ == "__main__":
    main()

