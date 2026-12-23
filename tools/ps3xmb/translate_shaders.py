# SPDX-License-Identifier: GPL-2.0-or-later
# Origin: https://github.com/Steinkoloss/ps3-xmb, native/tools/translate_shaders.py,
# commit 7f9ba1a08dedc7350f82aaadcf0d011693a42684, by Steinkoloss.
# Changed for zrn-xmb on 2026-12-23: command line removed, relative imports,
# PUP_SHA256 comes from data.py, not import_firmware.py.
"""Translate the verified firmware shaders for the native OpenGL renderer.

The generated GLSL is derived from original firmware and stays local. Translation
does not certify a rendered frame: bindings, precision and the complete pipeline
also need verification. Unsupported original instructions stop this command.
"""

import dataclasses
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from .cg import Program
from .glsl_fragment import translate as fragment
from .glsl_vertex import translate as vertex
from .data import PUP_SHA256  # zrn-xmb: was import_firmware


def translate(reference, output):
    if output.exists():
        raise FileExistsError("Use a new directory to preserve the generated baseline")
    manifest = json.loads((reference / "manifest.json").read_text())
    if manifest["firmware_sha256"] != PUP_SHA256:
        raise ValueError("Expected the verified original firmware import")
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    result = {"schema": "moyou.native-shaders.v1", "firmware_sha256": PUP_SHA256, "programs": {}}
    with tempfile.TemporaryDirectory(prefix=".moyou-glsl-", dir=output.parent) as temporary:
        stage = Path(temporary) / "shaders"
        stage.mkdir()
        for name, identity in manifest["files"].items():
            if not name.endswith((".vpo", ".fpo")):
                continue
            data = (reference / name).read_bytes()
            if hashlib.sha256(data).hexdigest() != identity["sha256"]:
                raise ValueError(f"Modified original shader: {name}")
            program = Program(data)
            sampler_types = {p.resource - 2048: p.type for p in program.parameters if 2048 <= p.resource <= 2063}
            suffix = ".vert" if program.profile == 7003 else ".frag"
            target = Path(name).with_suffix(suffix)
            destination = stage / target
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_text((vertex if program.profile == 7003 else fragment)(program), newline="\n")
            # Development check: compile with glslangValidator when it is installed.
            checked = subprocess.run(["glslangValidator", str(destination)], capture_output=True, text=True) \
                if shutil.which("glslangValidator") else None
            if checked and checked.returncode:
                raise ValueError(f"Translated original shader did not compile: {name}\n{checked.stdout}{checked.stderr}")
            result["programs"][name] = {
                "source_sha256": identity["sha256"], "glsl": target.as_posix(),
                "glsl_sha256": hashlib.sha256(destination.read_bytes()).hexdigest(),
                "domain": program.domain,
                "samplers": {str((i.words[0] >> 17) & 15): sampler_types[(i.words[0] >> 17) & 15]
                             for i in program.instructions if getattr(i, "mnemonic", "") == "TEX"},
                "parameters": [dataclasses.asdict(p) for p in program.parameters],
                "constants": {str(i.offset // 16 + 1): i.constant_bits for i in program.instructions
                              if getattr(i, "constant_bits", ())},
            }
        (stage / "manifest.json").write_text(json.dumps(result, indent=2, sort_keys=True) + "\n", newline="\n")
        os.rename(stage, output)
    return result
