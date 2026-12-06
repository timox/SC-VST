"""Compare the C++ relay routing with router.ps1 / session.ps1 on the same TimoxVasio state.

Run from this folder:  python3 fixture.py && g++ -std=c++17 cpp_side.cpp -o cpp_side && ./cpp_side
                       pwsh -NoProfile -File ps_side.ps1 -Repo ../.. && python3 compare.py
"""
import json, sys
a = json.load(open("ps.json")); b = json.load(open("cpp.json"))
def norm(x):
    if isinstance(x, dict): return {k: norm(v) for k, v in sorted(x.items())}
    if isinstance(x, list): return [norm(v) for v in x]
    if isinstance(x, float) and x.is_integer(): return int(x)
    return x
def strip_insert_leg(cables):   # Get-Cables does not tag insert legs; the relay does, unused in that mode
    return [{k: v for k, v in c.items() if k != "leg"} for c in cables]
bad = 0
for k in b:
    left, right = norm(a.get(k)), norm(b[k])
    if k == "insert": left, right = strip_insert_leg(left), strip_insert_leg(right)
    if left != right:
        bad += 1; print("DIFF", k)
print(f"{len(b)} scenarios, {bad} differences"); sys.exit(1 if bad else 0)
