"""Compare the composed Metal Forward bindings with the graph-only fixtures."""

import json
from pathlib import Path
import re
import sys


def read_reflection(path):
    with path.open(encoding="utf-8") as source:
        return json.load(source)


def parameters(reflection):
    return {param["name"]: param for param in reflection["parameters"]}


def buffer_size(param):
    return param["type"]["elementVarLayout"]["binding"]["size"]


def verify_pass(path, material, capture):
    reflection = read_reflection(path.with_suffix(".metal.reflection.json"))
    entry, = reflection["entryPoints"]
    expected_entry = "merlin_fragment_opaque_materialx" if capture else "merlin_fragment_materialx"
    assert (entry["name"], entry["stage"]) == (expected_entry, "fragment"), path

    source = path.read_text(encoding="utf-8")
    signature, = re.findall(r"\[\[fragment\]\]([^{}]+)", source)
    assert re.search(rf"\b{expected_entry}\(", signature), path
    bound = re.findall(r"(\w+)_\d+ \[\[(buffer|texture|sampler)\((\d+)\)\]\]", signature)
    actual = {(name, category, int(slot)) for name, category, slot in bound}
    assert len({(category, slot) for _, category, slot in actual}) == len(bound), path

    reflected = parameters(reflection)
    expected = {
        ("pixelCB", "buffer", 0),
        ("draw_constants", "buffer", 1),
        ("material_constants", "buffer", 2),
        ("specular_environment", "texture", 8),
        ("forward_shadow_depth", "texture", 11),
    }
    if not capture:
        expected.update({("opaque_scene_color", "texture", 9), ("opaque_scene_depth", "texture", 10)})
    assert buffer_size(reflected["draw_constants"]) == 144, path
    assert buffer_size(reflected["material_constants"]) == 1408, path
    for name, category, slot in expected:
        kind = "constantBuffer" if category == "buffer" else "shaderResource"
        assert reflected[name]["binding"] == {"kind": kind, "index": slot}, (path, name)

    # Match the entire layout, including uniform offsets/strides and the
    # split texture/sampler indices. The standalone layout is checked against
    # MaterialX's logical reflection by merlin-material-target-reflection.
    for name, param in material.items():
        assert reflected[name] == param, (path, name)
        if name == "pixelCB":
            continue
        assert param["type"]["name"] == "SamplerTexture2D", (path, name)
        slots = {binding["kind"]: binding["index"] for binding in param["bindings"]}
        expected.add((f"{name}_tex", "texture", slots["shaderResource"]))
        expected.add((f"{name}_sampler", "sampler", slots["samplerState"]))
    assert actual == expected, (path, actual ^ expected)

    result = entry["result"]
    outputs = [result] if capture else result["type"]["fields"]
    assert [output["binding"]["index"] for output in outputs] == ([0] if capture else [0, 1, 2]), path
    color = outputs[0]["type"]
    assert color["elementCount"] == 4 and color["elementType"]["scalarType"] == "float32", path
    assert all(output["type"]["scalarType"] == "uint32" for output in outputs[1:]), path


SURFACES = ("standard-surface", "gltf-pbr", "open-pbr", "standard-surface-normalmap",
            "gltf-pbr-boombox-profile", "standard-surface-calibration", "standard-surface-wood")


def verify_surface(root, surface):
    material = parameters(read_reflection(root / f"materialx-{surface}.metal.reflection.json"))
    verify_pass(root / f"materialx-forward-{surface}.metal", material, capture=False)
    verify_pass(root / f"materialx-opaque-{surface}.metal", material, capture=True)
    return material


if __name__ == "__main__":
    for surface in SURFACES:
        verify_surface(Path(sys.argv[1]), surface)
    print("Metal MaterialX Forward and opaque-capture binding layouts verified")
