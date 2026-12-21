"""Validate planned utility contracts independently of active product traces."""

import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
VANGUARD = ROOT.parent / "Vanguard"
TOOLS = Path(os.environ.get("VANGUARD_TOOLS_DIR", ROOT / ".cache/verify-tools"))


def require(condition, detail):
    """Report the first invalid contract."""
    if not condition:
        raise ValueError(detail)


def planned(root, package, prefix, expected):
    """Check allocations, objectives, references and proofs against the architecture table."""
    path = f"proposals/{package}.sysml"
    text = (root / path).read_text()
    architecture = (root / "ARCHITECTURE.md").read_text()
    rows = re.findall(rf"^\| ({prefix}\d+) \| (\d+) \| ([^|]+) \| ([^|]+) \|(?: ([^|]+) \|)?$", architecture, re.M)
    require(len(rows) == len(expected) and {r[0] for r in rows} == expected, path)
    table = {r[0]: r[1:] for r in rows}
    records = {}
    for block in text.split("    requirement <")[1:]:
        code, name = block.split("> ", 1)
        name = name.split()[0]
        require(code in table and code not in records, code)
        phase, label, hosts, dependencies = table[code]
        require(label == re.sub("([A-Z])", r" \1", name).lower().capitalize(), code)
        require(re.findall(rf"allocate {name} to (\w+);", block) == hosts.split(", "), code)
        require(re.findall(r"objective\s*\{\s*verify (\w+);", block) == [name], code)
        require(f"verification def {name[0].upper() + name[1:]} {{" in block, code)
        attrs = dict(re.findall(r'(\w+) = "([^"]+)"', block))
        require(attrs["clause"] == attrs["requirementId"] == code and attrs["subsystem"] == name, code)
        require(attrs["status"] == "planned" and attrs["targetPhase"] == f"Phase {phase}", code)
        require(attrs["component"] == path and attrs["uri"] == "ARCHITECTURE.md", code)
        proof = f"verification/proposals/{code}.py"
        require(attrs["smtProof"] == proof, code)
        result = subprocess.check_output([TOOLS / "z3-venv/bin/python", VANGUARD / "verification/check_obligation.py", root / proof])
        require(json.loads(result)["scope"] == attrs["proofScope"], code)
        records[code] = (name, phase, dependencies, block)
    first_phase = 11 if prefix == "U" else 6
    require(set(records) == expected and {r[1] for r in records.values()} == set(map(str, range(first_phase, 13))), path)
    return records


def engine_plan():
    """Read the planned reusable requirements by stable ID."""
    return planned(ROOT, "UtilityGeneration", "U", {f"U{i:02}" for i in range(27, 39)})


if __name__ == "__main__":
    cli = ROOT / "build/model-tools/bin/sysml"
    roots = [ROOT / "model", ROOT / "proposals", VANGUARD / "sysml"]
    subprocess.run([cli, "check", *roots], check=True)
    subprocess.run([cli, "validate", "--profile", "sysml-2.0-requirements-structure-v1", *roots], check=True)
    print(f"Checked {len(engine_plan())} planned Orion utility contracts")
