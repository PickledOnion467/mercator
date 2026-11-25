#!/usr/bin/env python3
"""Compare Rust lexer output against Alice v1.1.4's real original C++ lexer.

Run from anywhere:
  python rust/tools/check_lexer_parity.py
  python rust/tools/check_lexer_parity.py C:/Victoria2/history/provinces/1.txt

Requires cargo and a C++ compiler: g++, clang++, or MSVC cl (Developer Shell).
This script extracts the unchanged C++ scanner functions out of the original
parsers.cpp at test time, builds a standalone reference runner, and compares
exact token kind, line, offset and length for fixtures plus random binary data.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import random
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'src/parsing/parsers.cpp'
DRIVER = ROOT / 'rust/tools/reference_lexer_main.cpp'
MANIFEST = ROOT / 'rust/alice-lexer/Cargo.toml'


def command(cmd: list[str], *, cwd: Path | None = None) -> None:
    proc = subprocess.run(cmd, cwd=cwd, text=True, capture_output=True, check=False)
    if proc.returncode:
        details = '\n'.join(part for part in (proc.stdout, proc.stderr) if part).strip()
        raise RuntimeError(f'Command failed ({proc.returncode}): {cmd}\n{details}')


def compile_reference(temp: Path) -> Path:
    source = SOURCE.read_text(encoding='utf-8')
    begin = source.index('namespace parsers {')
    end = source.index('bool parse_bool(', begin)
    # Everything before parse_bool contains the original standalone lexer.
    # The optional Rust #ifdef is not enabled in this compilation.
    extracted = '#include "parsers.hpp"\n#include <algorithm>\n' + source[begin:end] + '\n}\n'
    extracted_path = temp / 'native_lexer_reference.cpp'
    extracted_path.write_text(extracted, encoding='utf-8')
    include_flags = [str(ROOT / 'src/parsing'), str(ROOT / 'src/common_types')]
    output = temp / ('alice-reference-lexer.exe' if os.name == 'nt' else 'alice-reference-lexer')

    # A normal PowerShell does not inherit Visual Studio's compiler environment.
    # Prefer the installed Developer Command Prompt on Windows so the parity
    # check is repeatable from a clean shell; CXX still overrides this for CI.
    compiler = os.environ.get('CXX') or shutil.which('cl')
    devcmd_candidates = []
    if os.name == 'nt':
        if os.environ.get('VSDEVCMD'):
            devcmd_candidates.append(Path(os.environ['VSDEVCMD']))
        devcmd_candidates.extend([
            Path(r'C:\\Program Files\\Microsoft Visual Studio\\18\\BuildTools\\Common7\\Tools\\VsDevCmd.bat'),
            Path(r'C:\\Program Files\\Microsoft Visual Studio\\2022\\BuildTools\\Common7\\Tools\\VsDevCmd.bat'),
        ])
    devcmd = next((candidate for candidate in devcmd_candidates if candidate.is_file()), None)
    if not compiler and not devcmd:
        compiler = shutil.which('g++') or shutil.which('clang++')
    if not compiler and not devcmd:
        raise RuntimeError('No C++ compiler found: install g++, clang++, or Visual Studio Build Tools')

    if devcmd and not compiler:
        args = ['cl', '/nologo', '/EHsc', '/std:c++20']
        args += ['/I' + flag for flag in include_flags]
        args += [str(extracted_path), str(DRIVER), '/Fe:' + str(output)]
        command([
            'cmd.exe', '/d', '/s', '/c',
            f'call "{devcmd}" -arch=x64 -host_arch=x64 >nul && {subprocess.list2cmdline(args)}',
        ], cwd=temp)
    elif Path(compiler).stem.lower() == 'cl':
        args = [compiler, '/nologo', '/EHsc', '/std:c++20']
        args += ['/I' + flag for flag in include_flags]
        args += [str(extracted_path), str(DRIVER), '/Fe:' + str(output)]
    else:
        args = [compiler, '-std=c++20', '-O1']
        for flag in include_flags:
            args.extend(['-I', flag])
        args += [str(extracted_path), str(DRIVER), '-o', str(output)]
    command(args, cwd=temp)
    return output


def run(executable: Path, filename: Path) -> bytes:
    proc = subprocess.run([str(executable), str(filename)], capture_output=True, check=False)
    if proc.returncode:
        raise RuntimeError(f'{executable.name} failed for {filename}: {proc.stderr.decode(errors="replace")}')
    return proc.stdout


def compare(name: str, filepath: Path, reference: Path, rust: Path) -> None:
    expected = run(reference, filepath)
    actual = run(rust, filepath)
    # MSVC/C++ text-mode stdout translates LF to CRLF on Windows, while
    # Rust println! may emit LF. Compare logical token records, not wire bytes.
    ref_lines = expected.splitlines()
    rust_lines = actual.splitlines()
    if ref_lines == rust_lines:
        print(f'[PASS] {name} ({len(ref_lines)} tokens)')
        return
    for index, (one, two) in enumerate(zip(ref_lines, rust_lines)):
        if one != two:
            raise AssertionError(f'{name}: token #{index}: C++={one!r}, Rust={two!r}')
    raise AssertionError(f'{name}: count mismatch: C++={len(ref_lines)}, Rust={len(rust_lines)}')


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', nargs='*', type=Path, help='additional script files to check')
    args = parser.parse_args()
    if not shutil.which('cargo'):
        raise RuntimeError('cargo not found; install Rust from https://rustup.rs/')

    manifest_dir = MANIFEST.parent
    command(['cargo', 'build', '--quiet', '--release', '--manifest-path', str(MANIFEST), '--bin', 'alice-lex-dump'])
    # Cargo workspaces put target output beside the workspace manifest, not
    # beside the member manifest passed above.
    rust = ROOT / 'rust/target/release' / ('alice-lex-dump.exe' if os.name == 'nt' else 'alice-lex-dump')
    # If CARGO_TARGET_DIR is already configured, use it rather than the default.
    if 'CARGO_TARGET_DIR' in os.environ:
        rust = Path(os.environ['CARGO_TARGET_DIR']) / 'release' / rust.name
    with tempfile.TemporaryDirectory(prefix='alice-lexer-check-') as directory:
        temp = Path(directory)
        reference = compile_reference(temp)
        scripts = [
            ROOT / 'assets/alice.gui',
            ROOT / 'assets/alice.gfx',
            ROOT / 'assets/alice_menubar.gui',
            ROOT / 'tests/test_parsers.txt',
            ROOT / 'src/parsing/parser_defs.txt',
            ROOT / 'src/parsing/trigger_parser_defs.txt',
            *args.files,
        ]
        for filename in scripts:
            compare(str(filename.relative_to(ROOT)) if filename.is_relative_to(ROOT) else str(filename), filename, reference, rust)

        rng = random.Random(1836)
        alphabet = b'#{}=!<>"\' abcXYZ0123\r\n\t,;\xff\x80\x00'
        for index in range(128):
            sample = bytes(rng.choice(alphabet) for _ in range(rng.randint(0, 1024)))
            filename = temp / f'case_{index:03}.txt'
            filename.write_bytes(sample)
            compare(f'fuzz-{index:03}', filename, reference, rust)
    print('SUCCESS: every Rust token matched the v1.1.4 C++ reference')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError, AssertionError) as error:
        print(f'[FAIL] {error}', file=sys.stderr)
        sys.exit(1)
