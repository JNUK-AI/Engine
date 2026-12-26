"""Check all promoted engine contracts and downstream operational network proposals."""

import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
VANGUARD = ROOT / "tools" / "vanguard"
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
    phases = set(expected.values())
    rows = [row for row in rows if int(row[1]) in phases]
    require(len(rows) == len(expected) and {r[0] for r in rows} == set(expected), path)
    table = {r[0]: r[1:] for r in rows}
    records = {}
    for block in text.split("    requirement <")[1:]:
        code, name = block.split("> ", 1)
        name = name.split()[0]
        require(code in table and code not in records, code)
        phase, label, hosts, dependencies = table[code]
        require(int(phase) == expected[code], code)
        require(set(hosts.split(", ")) <= {"offline", "editorPlay", "standalone"}, code)
        require(not re.search(r"assert satisfy|runtimeTest =", block), code)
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
    require(set(records) == set(expected), path)
    return records


def promotion_rows(architecture: str) -> list[tuple[str, str, str, str]]:
    """Read plain or code-formatted identifiers with matching delimiters per cell."""
    pattern = (
        r"^\| (`?)(R\d+)\1 \| (`?)(U\d+)\3 "
        r"[^|\n]*?\[(\w+)\]\((tests/\w+\.cpp)\) \|$"
    )
    return [(code, proposal, suite, file) for _, code, _, proposal, suite, file
            in re.findall(pattern, architecture, re.M)]


def engine_plan():
    """Validate the completed promotion map before checking for remaining proposals."""
    architecture = (ROOT / "ARCHITECTURE.md").read_text()
    model = (ROOT / "model/Orion.sysml").read_text()
    rows = promotion_rows(architecture)
    require(len(rows) == 231 and {r[0] for r in rows} == {f"R{i}" for i in range(88, 319)}, "Active generation IDs")
    require({r[1] for r in rows} == {f"U{i:02}" for i in range(1, 117)}, "Promoted proposals")
    for code, proposal, suite, file in rows:
        block = model.split(f"    requirement <{code}> ")[-1].split("    requirement <")[0]
        require(f'verification def {suite} ' in block and f'runtimeTest = "{file}"' in block, code)
        if int(code[1:]) >= 97:
            require(proposal == f"U{6 + (int(code[1:]) - 97) // 2:02}", code)
    expected = {}
    return planned(ROOT, "UtilityGeneration", "U", expected)


if __name__ == "__main__":
    cli = ROOT / "build/model-tools/bin/sysml"
    roots = [ROOT / "model", ROOT / "proposals", VANGUARD / "sysml"]
    subprocess.run([cli, "check", *roots], check=True)
    subprocess.run([cli, "validate", "--profile", "sysml-2.0-requirements-structure-v1", *roots], check=True)
    engine_plan()
    print("Checked 231 active Orion generation contracts for 116 promoted proposals and 0 planned contracts")
