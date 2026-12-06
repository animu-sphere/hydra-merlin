"""Check glTF PBR Forward selection, instance edits, and Preview fallback."""

import os
from pathlib import Path
import runpy

from pxr import Gf, Sdf, Usd, UsdGeom, UsdLux, UsdShade
from pxr.Usdviewq.common import ColorCorrectionModes, RenderModes
from PySide6.QtGui import QColor, QImage


def _make_fixture(stage):
    stage.GetPrimAtPath("/World").SetActive(False)
    camera = UsdGeom.Camera.Get(stage, "/Camera")
    camera.GetFocalLengthAttr().Set(25)
    camera.GetPrim().GetAttribute("xformOp:transform").Set(
        Gf.Matrix4d().SetTranslate(Gf.Vec3d(0, 0, 5)))

    mesh = UsdGeom.Mesh.Define(stage, "/GltfProbe")
    mesh.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    mesh.CreatePointsAttr([(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)])
    mesh.CreateFaceVertexCountsAttr([4])
    mesh.CreateFaceVertexIndicesAttr([0, 1, 2, 3])
    UsdGeom.PrimvarsAPI(mesh).CreatePrimvar(
        "st", Sdf.ValueTypeNames.TexCoord2fArray, UsdGeom.Tokens.vertex
    ).Set([(0, 0), (1, 0), (1, 1), (0, 1)])

    material = UsdShade.Material.Define(stage, "/GltfMaterial")
    preview = UsdShade.Shader.Define(stage, "/GltfMaterial/Preview")
    preview.CreateIdAttr("UsdPreviewSurface")
    preview.CreateInput("diffuseColor", Sdf.ValueTypeNames.Color3f).Set(Gf.Vec3f(0, 1, 0))
    preview.CreateInput("roughness", Sdf.ValueTypeNames.Float).Set(0.75)
    assert material.CreateSurfaceOutput().ConnectToSource(
        preview.CreateOutput("surface", Sdf.ValueTypeNames.Token))

    graph = UsdShade.NodeGraph.Define(stage, "/GltfMaterial/mtlx")
    shader = UsdShade.Shader.Define(stage, "/GltfMaterial/mtlx/surface")
    shader.CreateIdAttr("ND_gltf_pbr_surfaceshader")
    shader.CreateInput("base_color", Sdf.ValueTypeNames.Color3f).Set(Gf.Vec3f(1, 0, 0))
    shader.CreateInput("metallic", Sdf.ValueTypeNames.Float).Set(0)
    shader.CreateInput("roughness", Sdf.ValueTypeNames.Float).Set(0.75)
    shader.CreateInput("alpha_mode", Sdf.ValueTypeNames.Int).Set(0)
    shader.CreateInput("emissive", Sdf.ValueTypeNames.Color3f).Set(Gf.Vec3f(0))
    terminal = graph.CreateOutput("surface", Sdf.ValueTypeNames.Token)
    assert terminal.ConnectToSource(shader.CreateOutput("out", Sdf.ValueTypeNames.Token))
    assert material.CreateSurfaceOutput("mtlx").ConnectToSource(terminal)
    UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim()).Bind(material)
    return shader


def _add_textures(shader, directory):
    stage = shader.GetPrim().GetStage()
    graph = shader.GetPath().GetParentPath()

    def node(name, identifier, output_type):
        result = UsdShade.Shader.Define(stage, graph.AppendChild(name))
        result.CreateIdAttr(identifier)
        return result, result.CreateOutput("out", output_type)

    def write(name, rows):
        image = QImage(2, 2, QImage.Format_RGBA8888)
        for y, color in enumerate(rows):
            for x in range(image.width()):
                image.setPixelColor(x, y, QColor(*color))
        path = directory / (name + ".png")
        assert image.save(str(path)), path
        return Sdf.AssetPath(str(path))

    types = Sdf.ValueTypeNames
    packed_rough = write("packed-rough", [(250, 217, 0)] * 2)
    packed_metal = write("packed-metal", [(0, 64, 255)] * 2)
    flat = write("normal-flat", [(128, 128, 255)] * 2)
    tilted = write("normal-tilted", [(255, 128, 128)] * 2)
    # The top image row must appear at high MaterialX v. The alpha channel
    # is deliberately fractional to exercise glTF's OPAQUE coverage.
    albedo_asset = write("albedo", [(220, 30, 30, 64), (30, 30, 220, 64)])
    coordinates, st = node("st", "ND_geompropvalue_vector2", types.Float2)
    coordinates.CreateInput("geomprop", types.String).Set("st")

    def image(name, kind, output_type, asset):
        result, out = node(name, "ND_image_" + kind, output_type)
        file_input = result.CreateInput("file", types.Asset)
        file_input.Set(asset)
        assert result.CreateInput("texcoord", types.Float2).ConnectToSource(st)
        result.CreateInput("filtertype", types.String).Set("closest")
        return file_input, out

    albedo_file, albedo = image("albedo", "color4", types.Color4f, albedo_asset)
    albedo_file.GetAttr().SetColorSpace("srgb_texture")
    rgb, color = node("rgb", "ND_convert_color4_color3", types.Color3f)
    assert rgb.CreateInput("in", types.Color4f).ConnectToSource(albedo)
    tint, tinted = node("tint", "ND_multiply_color3", types.Color3f)
    assert tint.CreateInput("in1", types.Color3f).ConnectToSource(color)
    factor = tint.CreateInput("in2", types.Color3f)
    factor.Set(Gf.Vec3f(1))
    assert shader.GetInput("base_color").ConnectToSource(tinted)
    alpha_node, alpha = node("alphaChannel", "ND_extract_color4", types.Float)
    assert alpha_node.CreateInput("in", types.Color4f).ConnectToSource(albedo)
    alpha_node.CreateInput("index", types.Int).Set(3)
    assert shader.CreateInput("alpha", types.Float).ConnectToSource(alpha)
    shader.CreateInput("alpha_cutoff", types.Float).Set(0.75)

    packed_file, packed = image("packed", "vector4", types.Float4, packed_rough)
    for name, index in (("roughness", 1), ("metallic", 2)):
        channel, out = node(name + "Channel", "ND_extract_vector4", types.Float)
        assert channel.CreateInput("in", types.Float4).ConnectToSource(packed)
        channel.CreateInput("index", types.Int).Set(index)
        assert shader.GetInput(name).ConnectToSource(out)

    normal_file, normal = image("normalImage", "vector4", types.Float4, flat)
    convert, xyz = node("normalXyz", "ND_convert_vector4_vector3", types.Vector3f)
    assert convert.CreateInput("in", types.Float4).ConnectToSource(normal)
    normal_map, out = node("normalMap", "ND_normalmap_float", types.Vector3f)
    assert normal_map.CreateInput("in", types.Vector3f).ConnectToSource(xyz)
    assert shader.CreateInput("normal", types.Vector3f).ConnectToSource(out)

    _, occlusion_image = image("occlusionImage", "vector4", types.Float4,
                               write("occlusion", [(0, 255, 255)] * 2))
    channel, red = node("occlusionChannel", "ND_extract_vector4", types.Float)
    assert channel.CreateInput("in", types.Float4).ConnectToSource(occlusion_image)
    channel.CreateInput("index", types.Int).Set(0)
    mix, occlusion = node("occlusionStrength", "ND_mix_float", types.Float)
    assert mix.CreateInput("fg", types.Float).ConnectToSource(red)
    mix.CreateInput("bg", types.Float).Set(1)
    strength = mix.CreateInput("mix", types.Float)
    strength.Set(1)

    glow = write("emissive", [(0, 128, 0)] * 2)
    emissive_file, emissive = image("emissiveImage", "color3", types.Color3f, glow)
    emissive_file.GetAttr().SetColorSpace("srgb_texture")
    return (factor, packed_file, packed_metal, normal_file, tilted, flat,
            occlusion, strength, emissive, emissive_file, glow)


def testUsdviewInputFunction(controller):
    stage = controller._dataModel.stage
    settings = controller._dataModel.viewSettings
    controller._dataModel.selection.clearPrims()
    settings.showHUD = False
    settings.showBBoxes = False
    settings.renderMode = RenderModes.SMOOTH_SHADED
    settings.ambientLightOnly = True
    settings.domeLightEnabled = False
    settings.enableSceneLights = False
    settings.enableSceneMaterials = True
    settings.colorCorrectionMode = ColorCorrectionModes.DISABLED
    controller._stageView.DrawAxis = lambda *_: None
    controller._stageView.SetPhysicalWindowSize(401, 301)

    helper_path = Path(os.environ["MERLIN_USDVIEW_SMOKE_HELPERS"])
    helpers = runpy.run_path(str(helper_path))
    root, extension = os.path.splitext(os.environ["MERLIN_HYDRA2_SMOKE_IMAGE"])

    if stage.GetRootLayer().GetFileFormat().formatId == "gltf":
        bounds = UsdGeom.BBoxCache(
            Usd.TimeCode.Default(), [UsdGeom.Tokens.default_]).ComputeWorldBound(
                stage.GetDefaultPrim()).ComputeAlignedRange()
        target = bounds.GetMidpoint()
        size = max(bounds.GetSize())
        camera = runpy.run_path(str(helper_path.with_name("forward_scene_usdview_test.py")))[
            "_scene_camera"]({"name": "spheres", "eye": target + Gf.Vec3d(0, 0, 2 * size),
                              "target": target, "vertical_fov_degrees": 36}, False)
        camera.overrideNear = size * 0.05
        camera.overrideFar = size * 8
        settings.autoComputeClippingPlanes = False
        controller._stageView.switchToFreeCamera(False)
        settings.freeCamera = camera
        settings.domeLightEnabled = True
        baseline = helpers["_render_phase"](controller, "gltf-pbr-sample")
        assert baseline["draw_count"] > 0, baseline
        assert baseline["covered_pixels"] > baseline["width"] * baseline["height"] * 0.1, baseline
        assert baseline["generated_material_draw_count"] == baseline["draw_count"], baseline
        assert baseline["generated_material_fallback_count"] == 0, baseline
        return

    def capture(phase, draws, channel=None):
        event = helpers["_render_phase"](controller, phase)
        assert event["generated_material_draw_count"] == draws, event
        assert event["generated_material_fallback_count"] == 0, event
        image = QImage(f"{root}-{phase}{extension}")
        assert not image.isNull(), phase
        color = image.pixelColor(image.width() // 2, image.height() // 2)
        rgb = (color.red(), color.green(), color.blue())
        if channel is not None:
            assert all(rgb[channel] > value + 12 for i, value in enumerate(rgb) if i != channel), rgb
        return event, rgb

    with Usd.EditContext(stage, stage.GetSessionLayer()):
        shader = _make_fixture(stage)
        capture("gltf-pbr-generated", draws=1, channel=0)
        shader.GetInput("base_color").Set(Gf.Vec3f(0, 0, 1))
        edited, _ = capture("gltf-pbr-edited", draws=1, channel=2)
        assert edited["pipeline_creation_count"] == 0, edited

        shader.CreateInput("clearcoat", Sdf.ValueTypeNames.Float).Set(0.5)
        capture("gltf-pbr-preview", draws=0, channel=1)
        shader.GetPrim().RemoveProperty("inputs:clearcoat")
        capture("gltf-pbr-restored", draws=1, channel=2)

        # Align a white distant light with the camera and the probe's normal.
        # This measures the direct lobe with a stable light across host backends.
        settings.ambientLightOnly = False
        settings.enableSceneLights = True
        light = UsdLux.DistantLight.Define(stage, "/GltfProbeLight")
        light.CreateAngleAttr(0)
        light.CreateIntensityAttr(0.75)
        shader.GetInput("base_color").Set(Gf.Vec3f(0.5))
        metallic = shader.GetInput("metallic")
        roughness = shader.GetInput("roughness")
        roughness.Set(0.85)
        _, dielectric = capture("gltf-pbr-rough-dielectric", draws=1)
        metallic.Set(1)
        _, rough_metal = capture("gltf-pbr-rough-metal", draws=1)
        roughness.Set(0.25)
        _, polished_metal = capture("gltf-pbr-polished-metal", draws=1)
        assert rough_metal[0] + 8 < dielectric[0], (rough_metal, dielectric)
        assert polished_metal[0] > rough_metal[0] + 24, (polished_metal, rough_metal)

        directory = Path(root).parent
        (factor, packed, metal, normal, tilted, flat, occlusion, strength, emissive,
         emissive_file, glow) = _add_textures(shader, directory)
        capture("gltf-pbr-textured", draws=1)
        baseline = QImage(f"{root}-gltf-pbr-textured{extension}")
        x, y = baseline.width() // 2, baseline.height() // 2
        top = baseline.pixelColor(x, y - 30)
        bottom = baseline.pixelColor(x, y + 30)
        assert top.red() > top.blue() + 12 and bottom.blue() > bottom.red() + 12, (top, bottom)

        def warm(phase, draws=1, channel=None):
            capture(phase, draws, channel)
            for event in helpers["_read_events"]():
                if event["phase"] == phase:
                    assert event["pipeline_creation_count"] == 0, event
                    assert event["shader_module_cache_misses"] == 0, event
            return QImage(f"{root}-{phase}{extension}")

        factor.Set(Gf.Vec3f(0.2, 1, 1))
        edited = warm("gltf-pbr-textured-factor")
        assert edited.pixelColor(x, y - 30).red() + 12 < top.red()
        factor.Set(Gf.Vec3f(1))
        packed_baseline = packed.Get()
        assert packed.Set(metal)
        edited = warm("gltf-pbr-textured-packed")
        assert abs(edited.pixelColor(x, y).blue() - baseline.pixelColor(x, y).blue()) > 12
        assert packed.Set(packed_baseline)
        assert normal.Set(tilted)
        edited = warm("gltf-pbr-textured-normal")
        assert edited.pixelColor(x, y - 30).red() + 12 < top.red()

        assert normal.Set(Sdf.AssetPath(str(directory / "missing-gltf-normal.png")))
        capture("gltf-pbr-textured-fallback", draws=0, channel=1)
        assert normal.Set(flat)
        restored = warm("gltf-pbr-textured-restored")
        assert restored == baseline

        assert shader.CreateInput("occlusion", Sdf.ValueTypeNames.Float).ConnectToSource(occlusion)
        assert warm("gltf-pbr-occlusion-direct") == baseline
        dome = UsdLux.DomeLight.Define(stage, "/GltfProbeDome")
        dome.CreateIntensityAttr(1)
        capture("gltf-pbr-occlusion-indirect", draws=1)
        occluded = QImage(f"{root}-gltf-pbr-occlusion-indirect{extension}")
        strength.Set(0)
        indirect = warm("gltf-pbr-occlusion-zero-strength")
        assert indirect.pixelColor(x, y - 30).red() > occluded.pixelColor(x, y - 30).red() + 12

        controller._stageView.SetRendererSetting("merlin:toneMapping", "none")
        before = warm("gltf-pbr-emissive-linear-baseline").pixelColor(x, y - 30)
        assert shader.GetInput("emissive").ConnectToSource(emissive)
        emissive_baseline = warm("gltf-pbr-emissive")
        lit = emissive_baseline.pixelColor(x, y - 30)
        # sRGB 128 decodes to 0.216 in the linear viewport, about 55 RGBA8 steps.
        assert 53 <= lit.green() - before.green() <= 57, (lit, before)
        assert lit.red() == before.red() and lit.blue() == before.blue(), (lit, before)
        assert emissive_file.Set(Sdf.AssetPath(str(directory / "missing-gltf-emissive.png")))
        capture("gltf-pbr-emissive-fallback", draws=0, channel=1)
        assert emissive_file.Set(glow)
        assert warm("gltf-pbr-emissive-restored") == emissive_baseline
