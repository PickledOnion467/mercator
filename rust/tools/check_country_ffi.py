#!/usr/bin/env python3
"""Build and exercise the Project Alice Rust country audit C ABI.

Windows:  python rust/tools/check_country_ffi.py
Unix:     python3 rust/tools/check_country_ffi.py

This tests the actual compiled Rust DLL/shared library through ctypes. It does
not build the Project Alice game executable, and cannot establish full scenario
parity: only country-tag counts, tag-set hashing, and diagnostics are checked.
"""
from __future__ import annotations

import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'rust/alice-data-ffi/Cargo.toml'
FIXTURE = ROOT / 'rust/alice-data/tests/fixtures/vic2-mini/common/countries.txt'
OFFSET = 14695981039346656037
PRIME = 1099511628211


class Summary(ctypes.Structure):
    _fields_ = [
        ('abi_version', ctypes.c_uint32),
        ('country_count', ctypes.c_uint32),
        ('error_count', ctypes.c_uint32),
        ('warning_count', ctypes.c_uint32),
        ('tags_fnv1a64', ctypes.c_uint64),
    ]


def fingerprint(*tags: bytes) -> int:
    result = OFFSET
    for tag in sorted(set(tags)):
        assert len(tag) == 3
        for byte in tag:
            result ^= byte
            result = (result * PRIME) & 0xFFFFFFFFFFFFFFFF
    return result


def audit(function, raw: bytes) -> Summary:
    result = Summary()
    buffer = ctypes.create_string_buffer(raw) if raw else None
    pointer = ctypes.cast(buffer, ctypes.c_void_p) if buffer is not None else None
    status = function(pointer, len(raw), ctypes.byref(result))
    if status != 0:
        raise RuntimeError(f'Rust C ABI returned status {status}')
    return result


def main() -> int:
    if not shutil.which('cargo'):
        raise RuntimeError('cargo is not on PATH; reopen PowerShell or add $env:USERPROFILE\\.cargo\\bin')
    subprocess.run(['cargo', 'build', '--release', '--lib', '--manifest-path', str(MANIFEST)],
                   cwd=ROOT, check=True)
    target = Path(os.environ.get('CARGO_TARGET_DIR', MANIFEST.parent / 'target')) / 'release'
    if os.name == 'nt':
        library = target / 'alice_data_ffi.dll'
    elif sys.platform == 'darwin':
        library = target / 'libalice_data_ffi.dylib'
    else:
        library = target / 'libalice_data_ffi.so'
    if not library.is_file():
        raise RuntimeError(f'Could not find compiled Rust library: {library}')
    loaded = ctypes.CDLL(str(library))
    function = loaded.alice_country_audit_v1
    function.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(Summary)]
    function.restype = ctypes.c_int32
    if ctypes.sizeof(Summary) != 24:
        raise AssertionError(f'Unexpected FFI structure size: {ctypes.sizeof(Summary)}')

    result = audit(function, FIXTURE.read_bytes())
    assert result.abi_version == 1, result.abi_version
    assert result.country_count == 3, result.country_count
    assert result.error_count == 0, result.error_count
    assert result.warning_count == 0, result.warning_count
    assert result.tags_fnv1a64 == fingerprint(b'ENG', b'FRA', b'PRU'), hex(result.tags_fnv1a64)
    print('[PASS] native ABI: synthetic country registry and exact tag fingerprint')

    bad = audit(function, b'ENG = a.txt\nNOT = bad.txt\nFRA = b.txt\nFRA = c.txt')
    assert (bad.country_count, bad.error_count, bad.warning_count) == (2, 1, 1), bad
    assert bad.tags_fnv1a64 == fingerprint(b'ENG', b'FRA')
    print('[PASS] native ABI: reserved/duplicate country diagnostics')

    empty = audit(function, b'')
    assert empty.country_count == 0 and empty.tags_fnv1a64 == OFFSET, empty
    code = function(None, 1, ctypes.byref(Summary()))
    assert code == -1, code
    print('[PASS] native ABI: empty input and invalid-pointer rejection')
    print('SUCCESS: Phase 4 Rust country-audit C ABI passed all tests')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError, AssertionError, subprocess.CalledProcessError) as error:
        print(f'[FAIL] {error}', file=sys.stderr)
        sys.exit(1)
