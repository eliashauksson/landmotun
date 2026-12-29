"""Puts straight weak zones into a snapshot's rock, for test 4 of the first rock trials.

The world must be made with level layers 10 km thick, so that no run cuts through one. Every
cell is then given the middle of one hard layer, and the cells of the zones the middle of a
soft one: `geology_offset_m` belongs to a cell, so a zone is upright and one cell wide.
A zone is a chain of cells with one cell in each column, so its neighbours touch at a side or
a corner at any angle from 0 to 45 degrees (measured from the east-west line).

write_snapshot writes the layout that src/io/snapshot.hpp specifies, version 2 or 3.
"""

import math
import struct
import zlib
from pathlib import Path

import numpy as np

from lmio import read_snapshot
from step_case import read_layers

SPACING_M = 6000.0  # between neighbouring zones, square to them


def write_snapshot(path: Path, s) -> None:
    def text(t: str) -> bytes:
        return struct.pack("<I", len(t.encode())) + t.encode()

    def name(t: str) -> bytes:
        return struct.pack("<H", len(t.encode())) + t.encode()

    head = b"\x89LMSNAP\n" + struct.pack("<II", 0x01020304, max(s.format_version, 2))
    head += struct.pack("<iidddd", s.nx, s.ny, s.dx_m, s.origin_x_m, s.origin_y_m, s.time_s)
    head += struct.pack("<4Q", *s.rng_state) + text(s.program_version) + text(s.config_text)
    head += struct.pack("<I", len(s.scalars))
    for n, value in s.scalars.items():
        head += name(n) + struct.pack("<d", value)
    head += struct.pack("<I", len(s.fields))
    data = [f.astype("<f8").tobytes() for f in s.fields.values()]
    size = len(head) + sum(len(name(n)) + 24 for n in s.fields) + 4
    at = (size + 7) // 8 * 8
    padding = at - size
    for n, d in zip(s.fields, data):
        head += name(n) + struct.pack("<IQQI", 1, at, len(d), zlib.crc32(d))
        at += len(d)
    head += struct.pack("<I", zlib.crc32(head))
    path.write_bytes(head + bytes(padding) + b"".join(data))


def zone_cells(cells: int, dx: float, angle: float) -> np.ndarray:
    """The cells [j, i] of the zones at this angle; none at all for an angle below 0."""
    zone = np.zeros((cells, cells), dtype=bool)
    if angle < 0:
        return zone
    slope, i = math.tan(math.radians(angle)), np.arange(cells)
    between = SPACING_M / math.cos(math.radians(angle)) / dx  # along a column, in cells
    first = -math.ceil(cells * slope / between)
    for n in range(first, math.ceil(cells / between)):
        j = np.floor((n + 0.5) * between + slope * i).astype(int)
        inside = (j >= 0) & (j < cells)
        zone[j[inside], i[inside]] = True
    return zone


def put_zones(path: Path, angle: float) -> None:
    s = read_snapshot(path)
    layers = read_layers(s)
    offset = s.fields["geology_offset_m"]
    if layers.thickness != 10000.0 or np.ptp(offset) != 0.0:
        raise SystemExit(f"{path}: needs level layers 10 km thick")
    hard = next(n for n in range(1000) if layers.factor(n) != 1.0)
    soft = next(n for n in range(1000) if layers.factor(n) == 1.0)
    middle = (np.array([hard, soft]) + 0.5) * layers.thickness
    s.fields["geology_offset_m"] = np.where(zone_cells(s.nx, s.dx_m, angle), middle[1], middle[0])
    write_snapshot(path, s)
