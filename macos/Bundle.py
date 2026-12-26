# SPDX-License-Identifier: AGPL-3.0-only
"""Produce the metadata for two independent macOS instrument bundles."""
import plistlib
import sys
from pathlib import Path

target, version, kind = sys.argv[1:]
major, minor, patch = map(int, version.split("."))
name = "OCULUS K-Man 2"
info = dict(
    CFBundleExecutable=name, CFBundleName=name, CFBundleDisplayName=name,
    CFBundlePackageType="BNDL", CFBundleSignature="????",
    CFBundleIdentifier="de.oculus-music.kman2." + kind,
    CFBundleDevelopmentRegion="en", CFBundleInfoDictionaryVersion="6.0",
    CFBundleShortVersionString=version, CFBundleVersion=version,
    LSMinimumSystemVersion="12.0", NSHighResolutionCapable=True,
)
if kind == "au":
    info["AudioComponents"] = [dict(
        type="aumu", subtype="OcK2", manufacturer="Ocul",
        name="OCULUS: K-Man 2", description=name,
        version=(major << 16) | (minor << 8) | patch,
        factoryFunction="OculusKMan2Factory", tags=["Synthesizer", "Drums"],
        sandboxSafe=False,
    )]
Path(target).write_bytes(plistlib.dumps(info))
