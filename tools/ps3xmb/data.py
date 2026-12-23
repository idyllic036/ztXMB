# SPDX-License-Identifier: GPL-2.0-or-later
"""Bounds-checked reads and the identity of the verified update. No keys here."""
import struct

# The 4.93 update that ps3-xmb verified its inputs against (its import_firmware.py).
# Another update is accepted when every input matches firmware_inputs.json.
PUP_SHA256 = "158471fd834f8ea8036136b6aab43cd86c7ba73d79ca30e0af3c0fe0001cf365"


def region(data, offset, size):
    if not 0 <= offset <= offset + size <= len(data):
        raise ValueError("a field points outside its data")
    return data[offset:offset + size]


def unpack(data, offset, layout):
    return struct.unpack(layout, region(data, offset, struct.calcsize(layout)))
