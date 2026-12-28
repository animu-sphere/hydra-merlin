"""Check Slang reflection and emitted MSL against the native Metal upload ABI."""
import json
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])


def load(stem, entry, stage):
    data = json.loads((root / f"{stem}.metal.reflection.json").read_text())
    ep, = data["entryPoints"]
    assert (ep["name"], ep["stage"]) == (entry, stage), stem
    return data, (root / f"{stem}.metal").read_text()


def parameter(data, source, name, kind, slot, attribute="buffer", used=True):
    param, = (p for p in data["parameters"] if p["name"] == name)
    binding = param.get("binding", param.get("bindings", [None])[0])
    assert (binding["kind"], binding["index"]) == (kind, slot), name
    if used:
        assert re.search(rf"\b{name}_\d+ \[\[{attribute}\({slot}\)\]\]", source), name
    return param["type"]


def constants(typ, size, fields):
    assert typ["elementVarLayout"]["binding"]["size"] == size, typ
    actual = typ["elementType"]["fields"]
    assert [(f["name"], f["binding"]["offset"], f["binding"]["size"]) for f in actual] == fields


material_fields = [("base_color", 0, 16), ("light_direction_intensity", 16, 16),
                   ("light_color_alpha_cutoff", 32, 16), ("diffuse_environment", 48, 144), ("output_transform", 192, 16),
                   ("surface_policy", 208, 16), ("normal_map", 224, 16), ("normal_map_resource", 240, 16),
                   ("light_policy", 256, 16), ("additional_light_directions", 272, 112),
                   ("additional_light_colors", 384, 112), ("world_to_environment", 496, 64),
                   ("surface_factors", 560, 16), ("scalar_texture_resources", 576, 16),
                   ("clip_to_view_direction", 592, 48), ("specular_environment_scale", 640, 16),
                   ("emissive_radiance", 656, 16), ("emissive_opacity_texture_resources", 672, 16),
                   ("specular_factors", 688, 16), ("transmission_factors", 704, 16),
                   ("clip_to_world", 720, 64), ("spot_light_cones", 784, 128),
                   ("spot_light_inner_angles", 912, 32), ("world_to_shadow", 944, 64),
                   ("shadow_parameters", 1008, 16), ("area_lights", 1024, 384)]
draw_fields = [("model_view_projection", 0, 64), ("normal_matrix_column0", 64, 16),
               ("normal_matrix_column1", 80, 16), ("normal_matrix_column2", 96, 16),
               ("feature_mask", 112, 4), ("prim_id", 116, 4), ("instance_id", 120, 4),
               ("texture_index", 124, 4), ("sampler_index", 128, 4), ("padding", 132, 12)]
scene_fields = [("view_projection", 0, 64), ("draw_slot", 64, 4), ("padding", 68, 12)]

data, source = load("forward.shadow-vertex", "merlin_shadow_vertex", "vertex")
constants(parameter(data, source, "shadow_draw", "constantBuffer", 1), 64,
          [("model_to_shadow", 0, 64)])
assert re.search(r"\[\[attribute\(0\)\]\]", source)

for stem, entry, stage in [
    ("forward.vertex", "merlin_vertex", "vertex"),
    ("forward.conventional", "merlin_fragment_conventional", "fragment"),
    ("forward.argument-buffer", "merlin_fragment_argument_buffer", "fragment"),
    ("forward.opaque-conventional", "merlin_fragment_opaque_conventional", "fragment"),
    ("forward.opaque-argument-buffer", "merlin_fragment_opaque_argument_buffer", "fragment"),
    ("forward.blended-conventional", "merlin_fragment_blended_conventional", "fragment"),
    ("forward.blended-argument-buffer", "merlin_fragment_blended_argument_buffer", "fragment"),
    ("forward.gpu-scene-vertex", "merlin_vertex_gpu_scene", "vertex"),
    ("forward.gpu-scene-fragment", "merlin_fragment_gpu_scene", "fragment"),
    ("forward.opaque-gpu-scene", "merlin_fragment_opaque_gpu_scene", "fragment"),
]:
    data, source = load(stem, entry, stage)
    scene = "gpu-scene" in stem
    opaque = ".opaque-" in stem
    blended = ".blended-" in stem
    constants(parameter(data, source, "gpu_scene_constants" if scene else "draw_constants",
                        "constantBuffer", 1), 80 if scene else 144,
              scene_fields if scene else draw_fields)
    if stage == "vertex":
        fields = data["entryPoints"][0]["parameters"][0]["type"]["fields"]
        assert [f["binding"]["index"] for f in fields] == [0, 1, 2, 3, 4]
        assert [f["type"]["elementCount"] for f in fields] == [3, 3, 4, 2, 4]
    else:
        constants(parameter(data, source, "material_constants", "constantBuffer", 2), 1408, material_fields)
        parameter(data, source, "specular_environment", "shaderResource", 8, "texture")
        parameter(data, source, "forward_shadow_depth", "shaderResource", 11, "texture")
        assert re.search(r"depth2d<float, access::\w+> forward_shadow_depth_\d+", source)
        assert not re.search(r"(?m)^float ForwardShadowVisibility_\d+\(", source)
        result = data["entryPoints"][0]["result"]
        if opaque or blended:
            assert result["binding"]["index"] == 0
            assert result["type"]["elementCount"] == 4
            assert result["type"]["elementType"]["scalarType"] == "float32"
        if blended:
            assert not re.search(r"(?m)^float4 ForwardBlendColor_\d+\(", source)
        if opaque:
            assert "opaque_scene_color_" not in source and "opaque_scene_depth_" not in source
        else:
            # These fragment AIR files link into the same metallib.
            for helper in ("ForwardRayExit", "ForwardOpaqueDepthAt", "SampleForwardOpaqueScene"):
                assert not re.search(rf"(?m)^(?:float|bool) {helper}_\d+\(", source), (stem, helper)
            parameter(data, source, "opaque_scene_color", "shaderResource", 9, "texture")
            parameter(data, source, "opaque_scene_depth", "shaderResource", 10, "texture")
            assert re.search(r"depth2d<float, access::\w+> opaque_scene_depth_\d+", source)
            if not blended:
                outputs = result["type"]["fields"]
                assert [f["binding"]["index"] for f in outputs] == [0, 1, 2]
                assert outputs[0]["type"]["elementType"]["scalarType"] == "float32"
                assert [f["type"]["scalarType"] for f in outputs[1:]] == ["uint32", "uint32"]
    if scene:
        for name, slot, size in [("gpu_geometries", 4, 64), ("gpu_instances", 5, 128),
                                 ("gpu_materials", 6, 160), ("gpu_draws", 7, 32)]:
            typ = parameter(data, source, name, "constantBuffer", slot)
            assert typ["baseShape"] == "structuredBuffer"
            fields = typ["resultType"]["fields"]
            assert max(f["binding"]["offset"] + f["binding"]["size"] for f in fields) == size
            assert re.search(rf"device const\* {name}_\d+", source), name
    if stage == "fragment" and (stem.endswith("argument-buffer") or scene):
        typ = parameter(data, source, "resources", "constantBuffer", 3)
        fields = typ["elementType"]["fields"]
        assert [(f["name"], f["type"]["elementCount"]) for f in fields] == [("textures", 128), ("samplers", 32)]
        assert [(f["binding"]["offset"], f["binding"]["size"]) for f in fields] == [(0, 1024), (1024, 256)]
        assert typ["elementVarLayout"]["binding"]["count"] == 160
    if stem.endswith("conventional"):
        parameter(data, source, "base_color_texture", "shaderResource", 0, "texture")
        parameter(data, source, "base_color_sampler", "samplerState", 0, "sampler")
        parameter(data, source, "normal_texture", "shaderResource", 1, "texture")
        parameter(data, source, "normal_sampler", "samplerState", 1, "sampler")
        parameter(data, source, "metallic_texture", "shaderResource", 2, "texture")
        parameter(data, source, "metallic_sampler", "samplerState", 2, "sampler")
        parameter(data, source, "roughness_texture", "shaderResource", 3, "texture")
        parameter(data, source, "roughness_sampler", "samplerState", 3, "sampler")
        parameter(data, source, "emissive_texture", "shaderResource", 4, "texture")
        parameter(data, source, "emissive_sampler", "samplerState", 4, "sampler")
        parameter(data, source, "opacity_texture", "shaderResource", 5, "texture")
        parameter(data, source, "opacity_sampler", "samplerState", 5, "sampler")

load("presentation.vertex", "merlin_presentation_vertex", "vertex")
data, source = load("presentation.fragment", "merlin_presentation_fragment", "fragment")
parameter(data, source, "presentation_color", "shaderResource", 0, "texture")
parameter(data, source, "presentation_sampler", "samplerState", 0, "sampler")
constants(parameter(data, source, "presentation_constants", "constantBuffer", 0), 4, [("color_space", 0, 4)])
data, source = load("forward.color-convert", "merlin_convert_color", "compute")
assert data["entryPoints"][0]["threadGroupSize"] == [8, 8, 1]
parameter(data, source, "source_color", "shaderResource", 0, "texture")
parameter(data, source, "destination_color", "shaderResource", 1, "texture")
data, source = load("gaussian.composite", "gaussian_composite", "compute")
assert data["entryPoints"][0]["threadGroupSize"] == [8, 8, 1]
parameter(data, source, "splats", "shaderResource", 0, "texture")
parameter(data, source, "destination", "shaderResource", 1, "texture")
load("dome.vertex", "merlin_dome_vertex", "vertex")
data, source = load("dome.fragment", "merlin_dome_fragment", "fragment")
parameter(data, source, "dome_environment", "shaderResource", 0, "texture")
constants(parameter(data, source, "dome_constants", "constantBuffer", 0), 80,
          [("clip_to_environment", 0, 64), ("radiance_scale", 64, 16)])
print("Metal Forward, GPU Scene, dome, presentation and color-copy ABI verified")
