"""Read-only inventory of EU4 shader declarations. Emits metadata, never shader bodies."""
import argparse
import json
from pathlib import Path
import re
import sys


LEXEME = re.compile(r'//[^\n]*|/\*.*?\*/|\#\#[^\n]*|\[\[.*?\]\]|"(?:\\.|[^"\\])*"', re.S)
FIELD = re.compile(r'\b([A-Za-z]\w*)\s*=\s*(?:"([^"\n]*)"|(\w+))')
QUOTED = re.compile(r'"([^"\n]+)"')
BRACE = re.compile(r'[{}]|"(?:\\.|[^"\\])*"')
BUILTIN = re.compile(r'\b(?:[A-Z]\w*_POW2_[XY]|MAP_SIZE_[XY]|PDX_POSITION|PDX_COLOR)\b')
CONDITION = re.compile(r'^\s*#\s*(?:if|ifdef|ifndef|elif)\b([^\n]*)', re.M)
IDENTIFIER = re.compile(r'\b[A-Z][A-Z0-9_]+\b')


def blank(value):
    return "".join("\n" if char == "\n" else " " for char in value)


def blocks(text, header):
    for match in re.finditer(header + r"\s*\{", text, re.M):
        start = match.end()
        depth = 1
        for token in BRACE.finditer(text, start):
            depth += (token[0] == "{") - (token[0] == "}")
            if not depth:
                yield match, text[start:token.start()]
                break
        else:
            raise ValueError(f"unclosed block on line {text.count(chr(10), 0, match.start()) + 1}")


def properties(body):
    return {match[1]: match[2] if match[2] is not None else match[3] for match in FIELD.finditer(body)}


def inspect(text):
    code = []

    def isolate(match):
        token = match[0]
        if token.startswith("[["):
            code.append(LEXEME.sub(lambda item: blank(item[0]) if item[0].startswith(("//", "/*")) else item[0],
                                   token[2:-2]))
        return token if token.startswith('"') else blank(token)

    decl = LEXEME.sub(isolate, text)
    source = decl + "\n" + "\n".join(code)

    def line(match):
        leading_space = len(match[0]) - len(match[0].lstrip())
        return decl.count("\n", 0, match.start() + leading_space) + 1

    report = {
        "includes": [name for _, body in blocks(decl, r"^\s*Includes\s*=") for name in QUOTED.findall(body)],
        "effects": {},
        "stages": {},
        "parameters": [
            {"buffer": int(match[1]), "base": int(match[2]), "line": line(match),
             "fields": [{"type": field[1], "name": field[2],
                         **({"array_size": int(field[3])} if field[3] else {})}
                        for field in re.finditer(r"\b(\w+)\s+(\w+)(?:\s*\[\s*(\d+)\s*\])?\s*;", body)]}
            for match, body in blocks(decl, r"^\s*ConstantBuffer\s*\(\s*(\d+)\s*,\s*(\d+)\s*\)")
        ],
        "states": {},
        "variant_symbols": sorted(set(IDENTIFIER.findall("\n".join(CONDITION.findall(source))))),
        "builtin_references": sorted(set(BUILTIN.findall(source))),
    }
    for stage in ("VertexShader", "PixelShader"):
        samplers, entries = {}, []
        for _, body in blocks(decl, rf"^\s*{stage}\s*="):
            entries.extend(re.findall(r"\bMainCode\s+(\w+)", body))
            for _, table in blocks(body, r"^\s*Samplers\s*="):
                for match, fields in blocks(table, r"^\s*(\w+)\s*="):
                    props = properties(fields)
                    if match[1] in samplers:
                        raise ValueError(f"duplicate {stage} sampler {match[1]}")
                    slot = int(props.pop("Index"))
                    samplers[match[1]] = {"slot": slot, **props}
        if samplers or entries:
            report["stages"][stage] = {"entrypoints": entries, "samplers": samplers}
    for match, body in blocks(decl, r"^\s*Effect\s+(\w+)"):
        variant = [token for _, flags in blocks(body, r"^\s*Defines\s*=") for token in QUOTED.findall(flags)]
        report["effects"][match[1]] = {"line": line(match), **properties(body), "defines": variant}
    for match, body in blocks(decl, r"^\s*(BlendState|DepthStencilState|RasterizerState)\s+(\w+)"):
        report["states"].setdefault(match[1], {})[match[2]] = properties(body)
    return report


def audit(root):
    fx = (root / "gfx" / "FX").resolve(strict=True)
    reports = {}
    for file in sorted(fx.iterdir()):
        if file.suffix.lower() not in {".fxh", ".shader"} or not file.is_file():
            continue
        if not file.resolve().is_relative_to(fx):
            raise ValueError(f"shader path leaves gfx/FX: {file.name}")
        try:
            reports[file.name] = inspect(file.read_text(encoding="utf-8-sig", errors="strict"))
        except (ValueError, KeyError) as error:
            raise ValueError(f"{file.name}: {error}") from error
    if not reports:
        raise ValueError("no shader files found")

    def includes(name, chain=()):
        if name in chain:
            raise ValueError("shader include cycle: " + " -> ".join((*chain, name)))
        if name not in reports:
            raise ValueError("missing shader include: " + " -> ".join((*chain, name)))
        return {name}.union(*(includes(child, (*chain, name)) for child in reports[name]["includes"]))

    unresolved = []
    for file, report in reports.items():
        report["include_closure"] = sorted(includes(file) - {file})
        for name, effect in report["effects"].items():
            for stage in ("VertexShader", "PixelShader"):
                entry = effect.get(stage)
                entries = report["stages"].get(stage, {}).get("entrypoints", ())
                if entry and entry not in entries:
                    unresolved.append({"file": file, "effect": name, "stage": stage, "entrypoint": entry})
    return {"files": reports, "unresolved_stage_references": unresolved}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    arguments = parser.parse_args()
    try:
        print(json.dumps(audit(arguments.installation), indent=2, sort_keys=True))
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
