"""Emit Hydra's native binding table from the composed material fragments."""

import json
from pathlib import Path
import sys


def read_reflection(root, name):
    with (root / f"{name}.json").open(encoding="utf-8") as source:
        return json.load(source)


def material_bindings(reflection):
    parameters = reflection["parameters"]
    buffer, = (param for param in parameters if param["name"] == "pixelCB")
    fields = buffer["type"]["elementType"]["fields"]
    resources = [p for p in parameters if p["type"].get("name") == "SamplerTexture2D"]
    size = buffer["type"]["elementVarLayout"]["binding"]["size"]
    return buffer, size, fields, resources


def reflect_metal(root, name):
    buffer, size, fields, resources = material_bindings(read_reflection(root, name))
    if buffer["binding"] != {"kind": "constantBuffer", "index": 0}:
        raise ValueError("the material parameter buffer must use slot 0")
    return size, fields, resources


def value_type(field):
    field_type = field["type"]
    if field_type["kind"] == "scalar":
        return {"float32": "Float", "int32": "Integer"}[field_type["scalarType"]]
    if field_type["kind"] == "vector" and field_type["elementType"]["scalarType"] == "float32":
        return f"Float{field_type['elementCount']}"
    raise ValueError(f"unsupported parameter type for {field['name']}")


def metal_layout(root):
    size, fields, resources = reflect_metal(root, "forward")
    if (size, fields, resources) != reflect_metal(root, "opaque"):
        raise ValueError("Metal Forward and opaque capture use different material layouts")
    yield f"  artifact.parameter_buffer_size = {size};"
    for field in fields:
        name, offset = field["name"], field["binding"]["offset"]
        yield (f'  artifact.parameters.push_back({{{{"{name}", '
               f"merlin::MaterialValueType::{value_type(field)}, 1}}, {offset}}});")
    for resource in resources:
        slots = {binding["kind"]: binding["index"] for binding in resource["bindings"]}
        texture, sampler = slots["shaderResource"], slots["samplerState"]
        yield (f'  artifact.resources.push_back({{{{"{resource["name"]}", '
               "merlin::MaterialValueType::CombinedTextureSampler, 1}, "
               f"{texture}, {sampler}}});")


def descriptor_slot(parameter, count=1):
    binding = parameter["binding"]
    if (binding["kind"] != "descriptorTableSlot" or binding.get("space", 0) != 0
            or binding.get("count", 1) != count):
        raise ValueError(f"unexpected SPIR-V descriptor layout for {parameter['name']}")
    return binding["index"]


def vulkan_layout(root):
    reflection = read_reflection(root, "forward")
    buffer, size, fields, resources = material_bindings(reflection)
    entry, = reflection["entryPoints"]
    constants, = (p for p in reflection["parameters"] if p["name"] == "material_constants")
    yield f'  artifact.fragment_entry_point = "{entry["name"]}";'
    yield f"  artifact.parameter_binding = {descriptor_slot(buffer)};"
    yield f"  artifact.material_constants_binding = {descriptor_slot(constants)};"
    yield f"  artifact.parameter_buffer_size = {size};"
    yield '  artifact.reflection.target = "spirv";'
    yield "  artifact.reflection.entry_points = {artifact.fragment_entry_point};"
    for field in fields:
        name, offset = field["name"], field["binding"]["offset"]
        layout = f'"{name}", merlin::MaterialValueType::{value_type(field)}, 1'
        yield f"  artifact.parameter_bindings.push_back({{{layout}, {offset}, 0}});"
        yield f"  artifact.reflection.parameters.entries.push_back({{{layout}}});"
    for resource in resources:
        base = descriptor_slot(resource, count=2)
        fields_by_name = {field["name"]: field for field in resource["type"]["fields"]}
        texture = base + descriptor_slot(fields_by_name["tex"])
        sampler = base + descriptor_slot(fields_by_name["sampler"])
        layout = f'"{resource["name"]}", merlin::MaterialValueType::CombinedTextureSampler, 1'
        yield f"  artifact.resource_bindings.push_back({{{layout}, {texture}, {sampler}}});"
        yield f"  artifact.reflection.resources.entries.push_back({{{layout}}});"


def generate(backend, root, destination, profile="packaged"):
    layout = {"metal": metal_layout, "vulkan": vulkan_layout}[backend]
    lines = list(layout(root))
    name = backend.capitalize()
    with destination.open("w", encoding="utf-8") as output:
        print("#pragma once", file=output)
        print(f"#include <merlin/{backend}/backend.hpp>", file=output)
        print(f"namespace merlin::materialx::{profile} {{", file=output)
        print(f"inline void Set{name}Layout(merlin::{backend}::GeneratedMaterialArtifact& artifact) {{",
              file=output)
        print(*lines, sep="\n", file=output)
        print("}\n}", file=output)


if __name__ == "__main__":
    generate(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]), *sys.argv[4:])
