"""Build the reflected Slang fixtures into libraries for the native image test."""

from pathlib import Path
import subprocess
import sys

from materialx_metal_forward_reflection_test import SURFACES, buffer_size, verify_surface


def make_library(xcrun, root, surface):
    material = verify_surface(root, surface)
    for pass_name in ("forward", "opaque"):
        source = root / f"materialx-{pass_name}-{surface}.metal"
        air = source.with_suffix(".air")
        subprocess.run([xcrun, "-sdk", "macosx", "metal", "-std=macos-metal2.4",
                        f"-fmodules-cache-path={root / 'materialx-metal-module-cache'}",
                        "-c", source, "-o", air], check=True)
        subprocess.run([xcrun, "-sdk", "macosx", "metallib", air,
                        "-o", source.with_suffix(".metallib")], check=True)

    buffer = material.pop("pixelCB")
    fields = buffer["type"]["elementType"]["fields"]
    # Target-reflection tests independently check names, types, and array sizes
    # against the logical module. Pass the concrete offsets and indices here.
    with (root / f"materialx-{surface}.bindings").open("w", encoding="utf-8") as output:
        print(buffer_size(buffer), len(fields), len(material), file=output)
        for field in fields:
            print(field["name"], field["binding"]["offset"], file=output)
        for name, resource in material.items():
            slots = {binding["kind"]: binding["index"] for binding in resource["bindings"]}
            print(name, slots["shaderResource"], slots["samplerState"], file=output)


def main():
    xcrun, root, executable, *fixture_args = sys.argv[1:]
    root = Path(root)
    for surface in SURFACES:
        make_library(xcrun, root, surface)
    return subprocess.run([executable, root, *fixture_args], check=False).returncode


if __name__ == "__main__":
    sys.exit(main())
