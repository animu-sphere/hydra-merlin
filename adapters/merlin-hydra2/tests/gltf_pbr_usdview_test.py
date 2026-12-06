"""Check glTF PBR Forward selection, instance edits, and Preview fallback."""

import os
from pathlib import Path
import runpy

from pxr import Gf, Sdf, Usd, UsdGeom, UsdLux, UsdShade
from pxr.Usdviewq.common import ColorCorrectionModes, RenderModes
from PySide6.QtGui import QImage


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
