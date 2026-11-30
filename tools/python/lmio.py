"""Readers for files written by landmotun.

Written from the file-format specs, not from the C++ code, so they serve as an
independent check of what the C++ side writes.
"""

from __future__ import annotations

from pathlib import Path

import numpy as np

_WHITESPACE = b" \t\n\v\f\r"


def _read_header_token(data: bytes, pos: int) -> tuple[bytes, int]:
    """Skip whitespace and '#' comments, then read one token.

    Returns the token and the position just after it.
    """
    n = len(data)
    while pos < n:
        c = data[pos : pos + 1]
        if c in _WHITESPACE:
            pos += 1
        elif c == b"#":
            # A comment runs to the end of the line.
            while pos < n and data[pos : pos + 1] not in b"\n\r":
                pos += 1
        else:
            break
    start = pos
    while pos < n and data[pos : pos + 1] not in _WHITESPACE and data[pos : pos + 1] != b"#":
        pos += 1
    if pos == start:
        raise ValueError("PGM header ended early")
    return data[start:pos], pos


def _header_int(token: bytes, name: str) -> int:
    if not token.isdigit():
        raise ValueError(f"PGM header: {name} is not a decimal number: {token!r}")
    return int(token)


def read_pgm16(path: str | Path) -> np.ndarray:
    """Read a 16-bit binary PGM (Netpbm "P5", maxval 256..65535).

    Returns a uint16 array of shape (ny, nx) in file order: row 0 is the top
    of the image. landmotun writes images north-up, so field cell (i, j) is
    arr[ny - 1 - j, i]. Values are the raw codes; the .toml sidecar gives
    value = offset + scale * code.

    Raises ValueError if the file is not a valid 16-bit PGM.
    """
    data = Path(path).read_bytes()

    if data[:2] != b"P5":
        raise ValueError(f"{path}: not a binary PGM (magic is {data[:2]!r}, expected b'P5')")
    pos = 2
    tok, pos = _read_header_token(data, pos)
    width = _header_int(tok, "width")
    tok, pos = _read_header_token(data, pos)
    height = _header_int(tok, "height")
    tok, pos = _read_header_token(data, pos)
    maxval = _header_int(tok, "maxval")

    if width <= 0 or height <= 0:
        raise ValueError(f"{path}: bad size {width} x {height}")
    if not 256 <= maxval <= 65535:
        raise ValueError(f"{path}: maxval {maxval} is not a 16-bit PGM (needs 256..65535)")

    # Exactly one whitespace byte separates maxval from the samples.
    # (Check the length first: an empty slice b"" counts as "in" any bytes.)
    if pos >= len(data) or data[pos : pos + 1] not in _WHITESPACE:
        raise ValueError(f"{path}: no whitespace byte after maxval")
    pos += 1

    expected = 2 * width * height
    sample_bytes = len(data) - pos
    if sample_bytes != expected:
        raise ValueError(f"{path}: expected {expected} bytes of samples, found {sample_bytes}")

    # '>u2': big-endian, most significant byte first, as Netpbm requires.
    arr = np.frombuffer(data, dtype=">u2", count=width * height, offset=pos)
    return arr.reshape(height, width).astype(np.uint16)
