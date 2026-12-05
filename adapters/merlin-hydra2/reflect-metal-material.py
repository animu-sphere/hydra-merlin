"""Emit Hydra's native binding table from the two composed Metal fragments."""

import json
from pathlib import Path
import sys


def reflect(root, name):
    with (root / f"{name}.json").open(encoding="utf-8") as source:
        parameters = json.load(source)["parameters"]
    buffer, = (param for param in parameters if param["name"] == "pixelCB")
    if buffer["binding"] != {"kind": "constantBuffer", "index": 0}:
        raise ValueError("the material parameter buffer must use slot 0")
    size = buffer["type"]["elementVarLayout"]["binding"]["size"]
    fields = buffer["type"]["elementType"]["fields"]
    resources = [p for p in parameters if p["type"].get("name") == "SamplerTexture2D"]
    return size, fields, resources


def value_type(field):
    field_type = field["type"]
    if field_type["kind"] == "scalar":
        return {"float32": "Float", "int32": "Integer"}[field_type["scalarType"]]
    if field_type["kind"] == "vector" and field_type["elementType"]["scalarType"] == "float32":
        return f"Float{field_type['elementCount']}"
    raise ValueError(f"unsupported parameter type for {field['name']}")


def generate(root, destination):
    size, fields, resources = reflect(root, "forward")
    if (size, fields, resources) != reflect(root, "opaque"):
        raise ValueError("Metal Forward and opaque capture use different material layouts")
    with destination.open("w", encoding="utf-8") as output:
        print("#pragma once", file=output)
        print("#include <merlin/metal/backend.hpp>", file=output)
        print("namespace merlin::materialx::packaged {", file=output)
        print("inline void SetMetalLayout(merlin::metal::GeneratedMaterialArtifact& artifact) {",
              file=output)
        print(f"  artifact.parameter_buffer_size = {size};", file=output)
        for field in fields:
            name, offset = field["name"], field["binding"]["offset"]
            print(f'  artifact.parameters.push_back({{{{"{name}", '
                  f"merlin::MaterialValueType::{value_type(field)}, 1}}, {offset}}});",
                  file=output)
        for resource in resources:
            slots = {binding["kind"]: binding["index"] for binding in resource["bindings"]}
            texture, sampler = slots["shaderResource"], slots["samplerState"]
            print(f'  artifact.resources.push_back({{{{"{resource["name"]}", '
                  "merlin::MaterialValueType::CombinedTextureSampler, 1}, "
                  f"{texture}, {sampler}}});", file=output)
        print("}\n}", file=output)


if __name__ == "__main__":
    generate(Path(sys.argv[1]), Path(sys.argv[2]))
