"""Readers for files written by landmotun.

Written from the file-format specs, not from the C++ code, so they serve as an
independent check of what the C++ side writes.
"""

from __future__ import annotations

import math
import struct
import zlib
from dataclasses import dataclass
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


_SNAPSHOT_MAGIC = b"\x89LMSNAP\n"
_SNAPSHOT_VERSION = 3  # the newest; versions 1 and 2 are read too
_TYPE_F64 = 1
SECONDS_PER_YEAR = 31557600.0


@dataclass
class Snapshot:
    """The contents of a .lmsnap file.

    Every array in `fields` has shape (ny, nx) in memory order: arr[j, i] is
    field cell (i, j), so row 0 is the SOUTHERN edge. This is the opposite of
    read_pgm16, which returns rows north-up. Plot with origin="lower".
    """

    format_version: int
    program_version: str
    nx: int
    ny: int
    dx_m: float
    origin_x_m: float
    origin_y_m: float
    time_s: float
    rng_state: tuple[int, int, int, int]
    config_text: str
    scalars: dict[str, float]  # in file order; empty in a version 1 file
    fields: dict[str, np.ndarray]  # float64, in file order

    def sea_level_at(self, time_s: float) -> float:
        """The height of the sea at a time, metres: THE CURVE of src/core/sea_level.hpp from
        the scalars sea_*; 0.0 in a file without them, whose sea does not move."""
        names = ("sea_fall_m", "sea_fall_yr", "sea_rise_yr", "sea_high_yr")
        found = [self.scalars[name] for name in names if name in self.scalars]
        if not found:
            return 0.0
        if len(found) != len(names):
            raise ValueError("the snapshot has only part of the sea's curve (sea_*)")
        fall_m, fall_yr, rise_yr, high_yr = found
        years = time_s / SECONDS_PER_YEAR
        t = math.fmod(years, fall_yr + rise_yr + high_yr)
        if t <= fall_yr:
            return 0.0 - fall_m * (t / fall_yr)
        if t < fall_yr + rise_yr:
            return 0.0 - fall_m * ((fall_yr + rise_yr - t) / rise_yr)
        return 0.0

    @property
    def sea_level_m(self) -> float:
        """The level at the snapshot's own time, at which its water is found."""
        return self.sea_level_at(self.time_s)


class _HeaderReader:
    """Reads little-endian header items front to back."""

    def __init__(self, data: bytes, pos: int, path: str | Path):
        self.data = data
        self.pos = pos
        self.path = path

    def take(self, count: int) -> bytes:
        if count > len(self.data) - self.pos:
            raise ValueError(f"{self.path}: file is truncated or damaged (header runs past the end)")
        part = self.data[self.pos : self.pos + count]
        self.pos += count
        return part

    def unpack(self, fmt: str) -> tuple:
        # '<': little-endian, with no padding between items.
        return struct.unpack("<" + fmt, self.take(struct.calcsize("<" + fmt)))

    def string(self) -> bytes:
        (length,) = self.unpack("I")
        return self.take(length)


def read_snapshot(path: str | Path) -> Snapshot:
    """Read a .lmsnap snapshot (format version 1 to 3), verifying its checksums.

    Written from the format specification at the top of src/io/snapshot.hpp.
    See the Snapshot class for the array orientation.

    Raises ValueError if the file is not a valid snapshot.
    """
    data = Path(path).read_bytes()

    if len(data) < 16:
        raise ValueError(f"{path}: not a landmotun snapshot: only {len(data)} bytes long")
    if data[:8] != _SNAPSHOT_MAGIC:
        raise ValueError(f"{path}: not a landmotun snapshot: wrong magic word")
    if data[8:12] == b"\x01\x02\x03\x04":
        raise ValueError(f"{path}: written big-endian, which is not supported")
    if data[8:12] != b"\x04\x03\x02\x01":
        raise ValueError(f"{path}: damaged: bad endian marker")
    (version,) = struct.unpack_from("<I", data, 12)
    if version > _SNAPSHOT_VERSION:
        raise ValueError(
            f"{path}: format version {version} is newer than this reader supports "
            f"({_SNAPSHOT_VERSION})"
        )
    if version < 1:
        raise ValueError(f"{path}: invalid format version {version}")

    header = _HeaderReader(data, 16, path)
    nx, ny, dx_m, origin_x_m, origin_y_m, time_s = header.unpack("iidddd")
    rng_state = header.unpack("4Q")
    program_version = header.string()
    config_text = header.string()
    scalar_table = []
    if version >= 2:
        (scalar_count,) = header.unpack("I")
        if scalar_count > 1024:
            raise ValueError(f"{path}: damaged: scalar count {scalar_count} is above 1024")
        for _ in range(scalar_count):
            (name_length,) = header.unpack("H")
            name = header.take(name_length)
            scalar_table.append((name, *header.unpack("d")))
    (field_count,) = header.unpack("I")
    if field_count > 1024:
        raise ValueError(f"{path}: damaged: field count {field_count} is above 1024")
    table = []
    for _ in range(field_count):
        (name_length,) = header.unpack("H")
        name = header.take(name_length)
        table.append((name, *header.unpack("IQQI")))

    crc_position = header.pos
    (header_crc,) = header.unpack("I")
    if zlib.crc32(data[:crc_position]) != header_crc:
        raise ValueError(f"{path}: header checksum mismatch: the file is damaged")

    if not (1 <= nx <= 65536 and 1 <= ny <= 65536):
        raise ValueError(f"{path}: grid size {nx} x {ny} is outside 1..65536")
    if not (np.isfinite(dx_m) and dx_m > 0 and np.isfinite([origin_x_m, origin_y_m, time_s]).all()):
        raise ValueError(f"{path}: bad grid geometry or time")
    if not any(rng_state):
        raise ValueError(f"{path}: random generator state is all zero")

    scalars: dict[str, float] = {}
    for raw_name, value in scalar_table:
        name = raw_name.decode("utf-8")
        if not 1 <= len(raw_name) <= 255 or name in scalars:
            raise ValueError(f"{path}: empty, too long or duplicate scalar name {name!r}")
        if not np.isfinite(value):
            raise ValueError(f"{path}: scalar '{name}' is not finite")
        scalars[name] = value

    # Data starts at the next multiple of 8; the gap is zero bytes.
    offset = (header.pos + 7) // 8 * 8
    if data[header.pos : offset] != bytes(offset - header.pos):
        raise ValueError(f"{path}: damaged: padding after the header is not zero")

    fields: dict[str, np.ndarray] = {}
    for raw_name, type_code, data_offset, length, data_crc in table:
        name = raw_name.decode("utf-8")
        if not 1 <= len(raw_name) <= 255 or name in fields:
            raise ValueError(f"{path}: empty, too long or duplicate field name {name!r}")
        if type_code != _TYPE_F64:
            raise ValueError(f"{path}: field '{name}': unknown type code {type_code}")
        if length != nx * ny * 8:
            raise ValueError(f"{path}: field '{name}': data length {length} does not match the grid")
        if data_offset != offset:
            raise ValueError(f"{path}: field '{name}': data offset {data_offset}, expected {offset}")
        if offset + length > len(data):
            raise ValueError(f"{path}: field '{name}': file is truncated")
        if zlib.crc32(memoryview(data)[offset : offset + length]) != data_crc:
            raise ValueError(f"{path}: field '{name}': checksum mismatch, the data is damaged")
        values = np.frombuffer(data, dtype="<f8", count=nx * ny, offset=offset)
        # astype copies, so the array is writable and in native byte order.
        fields[name] = values.reshape(ny, nx).astype(np.float64)
        offset += length

    if offset != len(data):
        raise ValueError(f"{path}: {len(data) - offset} unexpected bytes after the last field")

    return Snapshot(
        format_version=version,
        program_version=program_version.decode("utf-8"),
        nx=nx,
        ny=ny,
        dx_m=dx_m,
        origin_x_m=origin_x_m,
        origin_y_m=origin_y_m,
        time_s=time_s,
        rng_state=rng_state,
        config_text=config_text.decode("utf-8"),
        scalars=scalars,
        fields=fields,
    )


def snapshot_differences(a: str | Path, b: str | Path) -> list[str]:
    """The names of what differs between two snapshots, bit for bit. Not who wrote
    them: program_version, which is also the first line of the config text."""
    x, y = read_snapshot(a), read_snapshot(b)
    # repr gives every bit of a float, its sign at 0 too, and the order of a dict.
    names = [n for n in ("format_version", "nx", "ny", "dx_m", "origin_x_m", "origin_y_m",
                         "time_s", "rng_state", "scalars")
             if repr(getattr(x, n)) != repr(getattr(y, n))]  # fmt: skip
    if x.config_text.split("\n", 1)[1:] != y.config_text.split("\n", 1)[1:]:
        names.append("config_text")
    if list(x.fields) != list(y.fields):
        names.append("the fields' names or order")
    names += [n for n in x.fields if n in y.fields and x.fields[n].tobytes() != y.fields[n].tobytes()]
    return names
