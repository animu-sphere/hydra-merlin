"""Open Chess Set and controlled Forward material checks through usdview."""

import hashlib
import json
import math
import os
from pathlib import Path
import runpy
from statistics import median

from pxr import Gf, Sdf, Usd, UsdGeom, UsdLux, UsdShade
from pxr.Usdviewq.common import ColorCorrectionModes, RenderModes
from PySide6.QtGui import QColor, QImage


def _changed_pixels(first, second):
    assert len(first) == len(second)
    return sum(
        any(abs(first[i + c] - second[i + c]) > 4 for c in range(3))
        for i in range(0, len(first), 4)
    )


def testUsdviewInputFunction(appController):
    stage = appController._dataModel.stage
    settings = appController._dataModel.viewSettings
    view = appController._stageView
    assert stage.GetDefaultPrim().GetName() == "ChessSet"
    settings.showBBoxes = False
    settings.showHUD = False
    settings.renderMode = RenderModes.SMOOTH_SHADED
    settings.colorCorrectionMode = ColorCorrectionModes.SRGB
    settings.enableSceneMaterials = True
    settings.enableSceneLights = False
    settings.ambientLightOnly = True
    settings.domeLightEnabled = False
    settings.autoComputeClippingPlanes = False
    appController._dataModel.selection.clearPrims()
    view.DrawAxis = lambda _: None
    view.SetPhysicalWindowSize(801, 601)
    view.updateView(resetCam=True, forceComputeBBox=True)
    view.switchToFreeCamera(False)

    helper_path = Path(os.environ["MERLIN_USDVIEW_SMOKE_HELPERS"])
    helpers = runpy.run_path(str(helper_path))
    render_phase = helpers["_render_phase"]
    scene_camera = runpy.run_path(
        str(helper_path.with_name("forward_scene_usdview_test.py")))["_scene_camera"]
    camera = {"name": "board", "eye": [0.51, 0.63, 0.88],
              "target": [0, 0.035, 0], "vertical_fov_degrees": 42,
              "near": 0.02, "far": 5.0}
    free_camera = scene_camera(camera, False)
    free_camera.overrideNear = camera["near"]
    free_camera.overrideFar = camera["far"]
    settings.freeCamera = free_camera
    exposure_ev = 1.5
    view.SetRendererSetting("merlin:exposureEv", exposure_ev)
    root, ext = os.path.splitext(os.environ["MERLIN_HYDRA2_SMOKE_IMAGE"])

    def capture(phase):
        event = render_phase(appController, phase)
        image = QImage(f"{root}-{phase}{ext}").convertToFormat(
            QImage.Format.Format_RGBA8888)
        assert not image.isNull(), phase
        return event, image

    def pixels(image):
        return bytes(image.constBits())[:image.sizeInBytes()]

    baseline, material_pixels = capture("baseline")
    # Board and all 32 pieces, including both point-instanced pawn groups.
    assert baseline["draw_count"] >= 33, baseline["draw_count"]
    assert baseline["textured_materials"] >= 13, baseline["textured_materials"]
    assert baseline["normal_map_materials"] >= 13, baseline["normal_map_materials"]
    assert baseline["metallic_map_materials"] >= 11, baseline
    assert baseline["roughness_map_materials"] >= 15, baseline
    assert baseline["normal_map_disabled_draws"] == 0, baseline
    assert baseline["material_fallbacks"] == 0, baseline

    settings.domeLightEnabled = True
    _, dome_pixels = capture("chess-dome")
    settings.domeLightEnabled = False

    settings.renderMode = RenderModes.GEOM_ONLY
    _, geometry_pixels = capture("chess-geometry")
    settings.renderMode = RenderModes.SMOOTH_SHADED
    view.SetRendererSetting("merlin:debugView", "shading-normal-base")
    _, base_normals = capture("chess-normal-base")
    view.SetRendererSetting("merlin:debugView", "normal")
    _, mapped_normals = capture("chess-normal")
    view.SetRendererSetting("merlin:debugView", "none")
    restored, restored_pixels = capture("chess-restored")
    changed_material = _changed_pixels(pixels(material_pixels), pixels(geometry_pixels))
    changed_dome = _changed_pixels(pixels(material_pixels), pixels(dome_pixels))
    changed_normal = _changed_pixels(pixels(base_normals), pixels(mapped_normals))
    assert changed_material > baseline["covered_pixels"] * 0.25, changed_material
    assert changed_normal > baseline["covered_pixels"] * 0.01, changed_normal
    assert changed_dome > baseline["covered_pixels"] * 0.25, changed_dome
    assert pixels(restored_pixels) == pixels(material_pixels), "material capture did not restore"
    assert restored["upload_bytes"] == 0, restored
    assert restored["pipeline_creation_count"] == 0, restored

    with Usd.EditContext(stage, stage.GetSessionLayer()):
        generated = None
        if os.environ.get("MERLIN_HYDRA2_GENERATED_MATERIALX") == "1":
            generated = _check_generated_board(
                stage, baseline, pixels(material_pixels), capture, pixels, helpers["_read_events"])
        material_differences = _check_chess_inputs(
            stage, pixels(material_pixels), capture, pixels)
        settings.domeLightEnabled = True
        transmission = _check_pawn_transmission(stage, pixels(dome_pixels), capture, pixels)
        refraction = _check_pawn_refraction(stage, pixels(dome_pixels), capture, pixels)
        settings.domeLightEnabled = False
        specular, emission, opacity = _check_standard_surface(
            stage, settings, view, scene_camera, capture)

    evidence = {
        "schema": "merlin-usdview-forward-chess/v2",
        "backend": os.environ["MERLIN_HYDRA2_TEST_BACKEND"],
        "root_layer_sha256": hashlib.sha256(
            Path(stage.GetRootLayer().realPath).read_bytes()).hexdigest(),
        "camera": camera,
        "exposure_ev": exposure_ev,
        "draw_count": baseline["draw_count"],
        "textured_materials": baseline["textured_materials"],
        "normal_map_materials": baseline["normal_map_materials"],
        "metallic_map_materials": baseline["metallic_map_materials"],
        "roughness_map_materials": baseline["roughness_map_materials"],
        "covered_pixels": baseline["covered_pixels"],
        "material_changed_pixels": changed_material,
        "normal_changed_pixels": changed_normal,
        "dome_changed_pixels": changed_dome,
        "authored_input_changed_pixels": material_differences,
        "pawn_transmission_changed_pixels": transmission,
        "pawn_refraction_changed_pixels": refraction,
        "specular_probe": specular,
        "emission_probe": emission,
        "opacity_probe": opacity,
    }
    if generated is not None:
        evidence["generated_board"] = generated
    Path(f"{root}-forward-chess.json").write_text(
        json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


def _check_generated_board(stage, baseline, baseline_pixels, capture, pixels, read_events):
    draw_count = baseline["generated_material_draw_count"]
    assert draw_count > 0 and baseline["generated_material_fallback_count"] == 0, baseline
    board, = (UsdShade.Shader(prim)
              for prim in Usd.PrimRange(stage.GetPrimAtPath("/ChessSet/Chessboard"))
              if prim.IsA(UsdShade.Shader) and UsdShade.Shader(prim).GetIdAttr().Get()
              == "ND_standard_surface_surfaceshader")
    for _ in range(9):
        _, image = capture("chess-generated-warm")
        assert pixels(image) == baseline_pixels

    base = board.CreateInput("base", Sdf.ValueTypeNames.Float)
    base.Set(0.35)
    weighted, image = capture("chess-generated-weight")
    assert weighted["generated_material_draw_count"] == draw_count, weighted
    assert _changed_pixels(baseline_pixels, pixels(image)) > 8
    base.GetAttr().Clear()

    coat = board.CreateInput("coat", Sdf.ValueTypeNames.Float)
    coat.Set(0.5)
    unsupported, image = capture("chess-generated-unsupported")
    assert unsupported["generated_material_draw_count"] == draw_count - 1, unsupported
    max_reference_delta = max(abs(a - b) for a, b in zip(baseline_pixels, pixels(image)))
    assert max_reference_delta <= 2, max_reference_delta
    coat.GetAttr().Clear()

    missing_image = UsdShade.Shader.Define(
        stage, board.GetPrim().GetParent().GetPath().AppendChild("MerlinMissingBoardImage"))
    missing_image.CreateIdAttr("ND_image_color3")
    missing_image.CreateInput("file", Sdf.ValueTypeNames.Asset).Set(
        Sdf.AssetPath("merlin-missing-board.jpg"))
    missing_output = missing_image.CreateOutput("out", Sdf.ValueTypeNames.Color3f)
    base_color = board.GetInput("base_color")
    assert base_color.ConnectToSource(missing_output)
    missing, image = capture("chess-generated-missing")
    assert missing["generated_material_draw_count"] == draw_count - 1, missing
    assert _changed_pixels(baseline_pixels, pixels(image)) > 8
    base_color.ClearSources()

    restored, image = capture("chess-generated-restored")
    assert restored["generated_material_draw_count"] == draw_count, restored
    assert pixels(image) == baseline_pixels

    events = read_events()
    warm = [e for e in events if e["phase"] == "chess-generated-warm"]
    first = next(e for e in events if e["generated_material_draw_count"] > 0)
    cached_phases = {"chess-generated-warm", "chess-generated-weight", "chess-generated-restored"}
    for event in events:
        if event["phase"] in cached_phases:
            assert event["pipeline_creation_count"] == 0, event
            assert event["shader_module_cache_misses"] == 0, event
    return {
        "generated_draws": draw_count,
        "handwritten_reference_max_channel_delta": max_reference_delta,
        "first_generated_frame_backend_ns": first["backend_total_ns"],
        "first_generated_frame_gpu_ns": first["gpu_execution_ns"],
        "first_generated_frame_pipeline_creations": first["pipeline_creation_count"],
        "first_generated_frame_shader_cache_misses": first["shader_module_cache_misses"],
        "warm_backend_median_ns": int(median(e["backend_total_ns"] for e in warm)),
        "warm_gpu_median_ns": int(median(e["gpu_execution_ns"] for e in warm)),
        "warm_frames": len(warm),
    }


def _check_chess_inputs(stage, baseline, capture, pixels):
    # Make temporary overrides in usdview's session layer. Each image changes
    # one input on the board, the black pieces, or the white pieces.
    inputs = (("base_color", Gf.Vec3f(0.18)), ("normal", None),
              ("metalness", 0.75), ("specular_roughness", 0.8))
    differences = {}
    for group in ("Chessboard", "Black", "White"):
        prims = Usd.PrimRange(stage.GetPrimAtPath(f"/ChessSet/{group}"))
        shaders = [UsdShade.Shader(prim) for prim in prims
                   if prim.IsA(UsdShade.Shader) and UsdShade.Shader(prim).GetIdAttr().Get()
                   == "ND_standard_surface_surfaceshader"]
        assert shaders, group
        for name, value in inputs:
            connected = [shader.GetInput(name) for shader in shaders
                         if shader.GetInput(name).HasConnectedSource()]
            assert connected, (group, name)
            for shader_input in connected:
                shader_input.DisconnectSource()
                if value is not None:
                    shader_input.Set(value)
            phase = f"chess-{group.lower()}-{name}"
            _, image = capture(phase)
            differences[phase] = _changed_pixels(baseline, pixels(image))
            assert differences[phase] > 8, (phase, differences[phase])
            for shader_input in connected:
                shader_input.ClearSources()
                if value is not None:
                    shader_input.GetAttr().Clear()
    _, restored = capture("chess-inputs-restored")
    assert pixels(restored) == baseline, "authored inputs did not restore"
    return differences


def _check_pawn_transmission(stage, baseline, capture, pixels):
    changed = {}
    for group, suffix in (("Black", "B"), ("White", "W")):
        # usdMtlx forwards the shader input from this material interface.
        material = UsdShade.Material.Get(
            stage, f"/ChessSet/{group}/Pawns/Pawn/Materials/M_Pawn_Top_{suffix}")
        assert material, group
        weight = material.GetInput("transmission")
        assert weight.Get() == 1, group
        weight.Set(0.0)
        event, opaque = capture(f"chess-{group.lower()}-transmission-disabled")
        changed[group] = _changed_pixels(baseline, pixels(opaque))
        assert changed[group] > 8, (group, changed[group])
        assert event["pipeline_creation_count"] == 0, event
        weight.GetAttr().Clear()
    _, restored = capture("chess-transmission-restored")
    assert pixels(restored) == baseline, "pawn transmission did not restore"
    return changed


def _check_pawn_refraction(stage, baseline, capture, pixels):
    weights = [UsdShade.Material.Get(
        stage, f"/ChessSet/{group}/Pawns/Pawn/Materials/M_Pawn_Top_{suffix}"
    ).GetInput("transmission") for group, suffix in (("Black", "B"), ("White", "W"))]
    for weight in weights:
        weight.Set(0.0)
    _, opaque = capture("chess-refraction-opaque")
    board = stage.GetPrimAtPath("/ChessSet/Chessboard")
    emissions = []
    for prim in Usd.PrimRange(board):
        shader = UsdShade.Shader(prim)
        if not shader or shader.GetIdAttr().Get() != "ND_standard_surface_surfaceshader":
            continue
        weight = shader.CreateInput("emission", Sdf.ValueTypeNames.Float)
        color = shader.CreateInput("emission_color", Sdf.ValueTypeNames.Color3f)
        for shader_input in (weight, color):
            if shader_input.HasConnectedSource():
                shader_input.DisconnectSource()
        weight.Set(1.0)
        color.Set(Gf.Vec3f(0, 2, 0))
        emissions.extend((weight, color))
    assert emissions, "no Open Chess Set board surfaces to recolor"
    _, opaque_green = capture("chess-refraction-opaque-green")
    for weight in weights:
        weight.GetAttr().Clear()
    _, transmitted_green = capture("chess-refraction-transmitted-green")
    for emission in emissions:
        emission.ClearSources()
        emission.GetAttr().Clear()

    # The board is hidden at these pixels with opaque heads. Its emission
    # can reach them only when it is sampled through a head.
    opaque, opaque_green, transmitted_green = map(pixels, (opaque, opaque_green, transmitted_green))
    changed = sum(
        max(abs(opaque[i + c] - opaque_green[i + c]) for c in range(3)) <= 2
        and max(abs(baseline[i + c] - opaque[i + c]) for c in range(3)) > 4
        and transmitted_green[i + 1] - baseline[i + 1] > 8
        for i in range(0, len(baseline), 4)
    )
    assert changed > 8, f"no board emission visible through the pawn heads ({changed} pixels)"
    _, restored = capture("chess-refraction-restored")
    assert pixels(restored) == baseline, "refraction capture did not restore"
    return changed


def _check_standard_surface(stage, settings, view, scene_camera, capture):
    stage.GetDefaultPrim().SetActive(False)
    mesh = UsdGeom.Mesh.Define(stage, "/SpecularProbe")
    mesh.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    mesh.CreatePointsAttr([(-8, -8, 0), (8, -8, 0), (8, 8, 0), (-8, 8, 0)])
    mesh.CreateFaceVertexCountsAttr([4])
    mesh.CreateFaceVertexIndicesAttr([0, 1, 2, 3])
    mesh.CreateNormalsAttr([(0, 0, 1)] * 4)
    mesh.SetNormalsInterpolation(UsdGeom.Tokens.vertex)
    material = UsdShade.Material.Define(stage, "/SpecularMaterial")
    shader = UsdShade.Shader.Define(stage, "/SpecularMaterial/Surface")
    shader.CreateIdAttr("ND_standard_surface_surfaceshader")
    shader.CreateInput("base_color", Sdf.ValueTypeNames.Color3f).Set(Gf.Vec3f(0.6, 0.2, 0.1))
    metallic = shader.CreateInput("metalness", Sdf.ValueTypeNames.Float)
    roughness = shader.CreateInput("specular_roughness", Sdf.ValueTypeNames.Float)
    material.CreateSurfaceOutput("mtlx").ConnectToSource(shader.ConnectableAPI(), "out")
    UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim()).Bind(material)
    light = UsdLux.DistantLight.Define(stage, "/SpecularLight")
    light.CreateAngleAttr(10)
    light.CreateIntensityAttr(0.32 / math.sin(math.radians(5)) ** 2)
    settings.freeCamera = scene_camera({"name": "specular probe", "eye": [0, 0, 3],
        "target": [0, 0, 0], "vertical_fov_degrees": 85}, False)
    settings.colorCorrectionMode = ColorCorrectionModes.DISABLED
    settings.domeLightTexturesVisible = False
    view.SetRendererSetting("merlin:exposureEv", -1.0)

    def sample(phase, metal, rough, dome):
        metallic.Set(metal)
        roughness.Set(rough)
        settings.domeLightEnabled = dome
        event, image = capture(phase)
        assert event["draw_count"] == 1 and event["material_fallbacks"] == 0, event
        x, y = image.width() // 2, image.height() // 2
        center = image.pixelColor(x, y).red()
        half_width = sum(image.pixelColor(column, y).red() * 2 >= center
                         for column in range(image.width()))
        return {"center_red": center, "width_at_half_peak": half_width,
                "image_width": image.width()}

    result = {}
    for source in ("camera", "distant"):
        settings.ambientLightOnly = source == "camera"
        settings.enableSceneLights = source == "distant"
        for dome in (False, True):
            prefix = f"specular-{source}-{'dome' if dome else 'direct'}"
            dielectric = sample(f"{prefix}-dielectric", 0.0, 0.4, dome)
            narrow = sample(f"{prefix}-narrow", 1.0, 0.4, dome)
            broad = sample(f"{prefix}-broad", 1.0, 0.6, dome)
            if not dome:
                assert narrow["center_red"] > broad["center_red"] > 0, (narrow, broad)
                assert narrow["center_red"] > dielectric["center_red"], (narrow, dielectric)
                assert (0 < narrow["width_at_half_peak"] < broad["width_at_half_peak"] <
                        broad["image_width"]), (narrow, broad)
            result[prefix] = {"dielectric": dielectric, "narrow": narrow, "broad": broad}
        direct, with_dome = (result[f"specular-{source}-{state}"] for state in ("direct", "dome"))
        assert with_dome["dielectric"]["center_red"] > direct["dielectric"]["center_red"]
        assert with_dome["narrow"]["center_red"] > direct["narrow"]["center_red"]
        assert with_dome["broad"]["center_red"] > direct["broad"]["center_red"]

    settings.ambientLightOnly = False
    settings.enableSceneLights = False
    unlit = sample("specular-dome-only-off", 1.0, 0.045, False)
    sharp = sample("specular-dome-only-sharp", 1.0, 0.045, True)
    rough = sample("specular-dome-only-rough", 1.0, 0.75, True)
    assert unlit["center_red"] == 0, unlit
    assert min(sharp["center_red"], rough["center_red"]) > 0, (sharp, rough)
    assert sharp != rough, (sharp, rough)
    result["specular-dome-only"] = {"unlit": unlit, "sharp": sharp, "rough": rough}
    _check_surface_constants(settings, shader, capture)
    result["authored_constants"] = _check_specular_constants(settings, view, shader, capture)
    settings.enableSceneLights = False
    settings.domeLightEnabled = False
    emission = _check_emission(stage, view, mesh, shader, capture)
    opacity = _check_opacity_image(stage, mesh, shader, capture)
    return result, emission, opacity


def _define_constant(stage, path, node_type, value_type):
    shader = UsdShade.Shader.Define(stage, path)
    shader.CreateIdAttr(node_type)
    return shader.CreateInput("value", value_type), shader.CreateOutput("out", value_type)


def _check_surface_constants(settings, shader, capture):
    settings.domeLightEnabled = False
    settings.enableSceneLights = True
    stage = shader.GetPrim().GetStage()
    inputs = []
    constants = []
    for name, node_type, value_type in (
        ("base", "ND_constant_float", Sdf.ValueTypeNames.Float),
        ("base_color", "ND_constant_color3", Sdf.ValueTypeNames.Color3f),
        ("metalness", "ND_constant_float", Sdf.ValueTypeNames.Float),
        ("specular_roughness", "ND_constant_float", Sdf.ValueTypeNames.Float),
    ):
        inputs.append(shader.CreateInput(name, value_type))
        constants.append(_define_constant(stage, f"/SpecularMaterial/Constant_{name}",
                                          node_type, value_type))

    initial = (0.5, Gf.Vec3f(0.6, 0.2, 0.1), 0.0, 0.4)
    edited = (0.8, Gf.Vec3f(0.1, 0.4, 0.6), 0.75, 0.6)

    def sample(phase, attrs, values):
        for attr, value in zip(attrs, values):
            assert attr.Set(value)
        event, image = capture(f"surface-constants-{phase}")
        assert event["draw_count"] == 1 and event["material_fallbacks"] == 0, event
        assert event["pipeline_creation_count"] == 0 and event["upload_bytes"] == 0, event
        return image

    inline = sample("inline", inputs, initial)
    inline_edit = sample("inline-edit", inputs, edited)
    assert inline != inline_edit
    for attr, (_, output) in zip(inputs, constants):
        assert attr.ConnectToSource(output)
    node_values = [value for value, _ in constants]
    assert sample("connected", node_values, initial) == inline
    assert sample("connected-edit", node_values, edited) == inline_edit
    for attr in inputs:
        attr.ClearSources()
    assert sample("disconnected", inputs, initial) == inline
    inputs[0].GetAttr().Clear()


def _check_specular_constants(settings, view, shader, capture):
    shader.GetInput("base_color").Set(Gf.Vec3f(0))
    shader.GetInput("metalness").Set(0)
    weight = shader.CreateInput("specular", Sdf.ValueTypeNames.Float)
    ior = shader.CreateInput("specular_IOR", Sdf.ValueTypeNames.Float)
    tint = shader.CreateInput("specular_color", Sdf.ValueTypeNames.Color3f)
    inputs = (weight, ior, tint)
    constants = [
        _define_constant(shader.GetPrim().GetStage(), f"/SpecularMaterial/{name}",
                         node_type, value_type)
        for name, node_type, value_type in (
            ("SpecularWeight", "ND_constant_float", Sdf.ValueTypeNames.Float),
            ("SpecularIor", "ND_constant_float", Sdf.ValueTypeNames.Float),
            ("SpecularTint", "ND_constant_color3", Sdf.ValueTypeNames.Color3f),
        )
    ]
    result = {}
    for dome_only in (False, True):
        source = "dome" if dome_only else "distant"
        settings.enableSceneLights = not dome_only
        settings.domeLightEnabled = dome_only
        shader.GetInput("specular_roughness").Set(0.2 if dome_only else 0.4)
        # Keep the weaker dome reflection above RGBA8 quantization.
        view.SetRendererSetting("merlin:exposureEv", 3.0 if dome_only else -1.0)

        def sample(phase, strength, index, color, *, value_inputs=inputs):
            for attr, value in zip(value_inputs, (strength, index, Gf.Vec3f(*color))):
                attr.Set(value)
            event, image = capture(f"specular-constants-{source}-{phase}")
            assert event["draw_count"] == 1 and event["pipeline_creation_count"] == 0, event
            assert event["upload_bytes"] == 0, event
            pixel = image.pixelColor(image.width() // 2, image.height() // 2)
            return pixel.getRgb()[:3]

        white = (1, 1, 1)
        default = sample("default", 1.0, 1.5, white)
        high_ior = sample("high-ior", 1.0, 2.0, white)
        tinted = sample("tinted", 1.0, 1.5, (1, 0, 0))
        half = sample("half-weight", 0.5, 1.5, white)
        assert high_ior[0] > default[0] > half[0] > 0, (source, high_ior, default, half)
        assert tinted == (default[0], 0, 0), (source, default, tinted)
        assert sample("zero-weight", 0.0, 1.5, white) == (0, 0, 0)
        assert sample("matched-ior", 1.0, 1.0, white) == (0, 0, 0)
        assert sample("invalid-ior", 1.0, 0.5, white) == default

        for attr, (_, output) in zip(inputs, constants):
            assert attr.ConnectToSource(output)
        node_inputs = [value for value, _ in constants]
        assert sample("connected", 1.0, 2.0, white, value_inputs=node_inputs) == high_ior
        assert sample("connected-tint", 1.0, 1.5, (1, 0, 0), value_inputs=node_inputs) == tinted
        assert sample("connected-weight", 0.5, 1.5, white, value_inputs=node_inputs) == half
        for attr in inputs:
            attr.ClearSources()
        assert sample("restored", 1.0, 1.5, white) == default
        result[source] = {"default_rgb": default, "high_ior_rgb": high_ior,
                          "half_weight_rgb": half, "tinted_rgb": tinted}
    return result


def _check_emission(stage, view, mesh, shader, capture):
    # All three sources are disabled. In linear output the center should be
    # exactly the authored weight times color, within AOV quantization.
    view.SetRendererSetting("merlin:exposureEv", 0.0)
    view.SetRendererSetting("merlin:toneMapping", "none")
    weight = shader.CreateInput("emission", Sdf.ValueTypeNames.Float)
    color = shader.CreateInput("emission_color", Sdf.ValueTypeNames.Color3f)
    result = {}

    def sample(name, expected, *, emissive_maps=0):
        event, image = capture(f"emission-{name}")
        center = image.pixelColor(image.width() // 2, image.height() // 2).getRgb()[:3]
        assert all(abs(actual - round(255 * value)) <= 1
                   for actual, value in zip(center, expected)), (name, center, expected)
        assert event["draw_count"] == 1 and event["pipeline_creation_count"] == 0, event
        assert event["emissive_map_materials"] == emissive_maps, event
        result[name] = center

    sample("default", (0, 0, 0))
    weight.Set(0.25)
    sample("white", (0.25, 0.25, 0.25))
    color.Set(Gf.Vec3f(1, 0.5, 0.25))
    sample("color", (0.25, 0.125, 0.0625))
    weight.Set(0.5)
    sample("brighter", (0.5, 0.25, 0.125))
    weight.Set(-0.5)
    sample("invalid", (0, 0, 0))
    weight.Set(0.5)
    node_weight, weight_output = _define_constant(stage, "/SpecularMaterial/EmissionWeight",
        "ND_constant_float", Sdf.ValueTypeNames.Float)
    node_color, color_output = _define_constant(stage, "/SpecularMaterial/EmissionColor",
        "ND_constant_color3", Sdf.ValueTypeNames.Color3f)
    node_weight.Set(0.5)
    node_color.Set(Gf.Vec3f(1, 0.5, 0.25))
    assert weight.ConnectToSource(weight_output) and color.ConnectToSource(color_output)
    sample("connected", (0.5, 0.25, 0.125))
    node_weight.Set(0.25)
    node_color.Set(Gf.Vec3f(0.25, 0.5, 1))
    sample("connected-edit", (0.0625, 0.125, 0.25))
    weight.ClearSources()
    color.ClearSources()
    sample("restored", (0.5, 0.25, 0.125))

    path = Path(os.environ["MERLIN_HYDRA2_SMOKE_IMAGE"]).with_suffix(".emission.png")
    image = QImage(2, 2, QImage.Format.Format_RGB888)
    rgb = [(255, 0, 0), (0, 128, 0), (0, 0, 255), (128, 0, 128)]
    for i, channels in enumerate(rgb):
        image.setPixelColor(i % 2, i // 2, QColor(*channels))
    assert image.save(str(path)), path
    texture = UsdShade.Shader.Define(stage, "/SpecularMaterial/EmissionImage")
    texture.CreateIdAttr("ND_image_color3")
    file = texture.CreateInput("file", Sdf.ValueTypeNames.Asset)
    file.Set(Sdf.AssetPath(path.as_posix()))
    file.GetAttr().SetColorSpace("srgb_texture")
    texture.CreateInput("filtertype", Sdf.ValueTypeNames.String).Set("closest")
    output = texture.CreateOutput("out", Sdf.ValueTypeNames.Color3f)
    color.ConnectToSource(output)
    sample("image-without-uv", (0, 0, 0), emissive_maps=1)

    st = UsdGeom.PrimvarsAPI(mesh).CreatePrimvar(
        "st", Sdf.ValueTypeNames.TexCoord2fArray, UsdGeom.Tokens.vertex)
    st.Set([(0, 0), (1, 0), (1, 1), (0, 1)])

    def sample_image(name, intensity):
        event, image = capture(f"emission-{name}")
        assert event["emissive_map_materials"] == 1 and event["draw_count"] == 1, event
        assert event["upload_bytes"] == event["pipeline_creation_count"] == 0, event
        half = ((128 / 255 + 0.055) / 1.055) ** 2.4
        expected = [(1, 0, 0), (0, half, 0), (0, 0, 1), (half, 0, half)]
        actual = [
            image.pixelColor(image.width() * x // 4, image.height() * y // 4).getRgb()[:3]
            for y in (1, 3) for x in (1, 3)
        ]
        for pixel, linear in zip(actual, expected):
            assert all(abs(a - round(255 * intensity * b)) <= 1
                       for a, b in zip(pixel, linear)), (name, actual, expected)
        result[name] = actual

    sample_image("image", 0.5)
    uv = UsdShade.Shader.Define(stage, "/SpecularMaterial/EmissionUv")
    uv.CreateIdAttr("ND_geompropvalue_vector2")
    uv.CreateInput("geomprop", Sdf.ValueTypeNames.String).Set("st")
    uv_output = uv.CreateOutput("out", Sdf.ValueTypeNames.Float2)
    texcoord = texture.CreateInput("texcoord", Sdf.ValueTypeNames.Float2)
    assert texcoord.ConnectToSource(uv_output)
    sample_image("image-named-st", 0.5)
    weight.Set(0.25)
    sample_image("image-dimmer", 0.25)
    file.Set(Sdf.AssetPath(path.with_suffix(".missing.png").as_posix()))
    sample("image-missing-file", (0, 0, 0))
    color.ClearSources()
    sample("image-disconnected", (0.25, 0.125, 0.0625))
    return result


def _check_opacity_image(stage, mesh, shader, capture):
    path = Path(os.environ["MERLIN_HYDRA2_SMOKE_IMAGE"]).with_suffix(".opacity.png")
    image = QImage(2, 1, QImage.Format.Format_RGB888)
    image.setPixelColor(0, 0, QColor(255, 0, 0))
    image.setPixelColor(1, 0, QColor(0, 255, 0))
    assert image.save(str(path)), path
    texture = UsdShade.Shader.Define(stage, "/SpecularMaterial/OpacityImage")
    texture.CreateIdAttr("ND_image_color3")
    file = texture.CreateInput("file", Sdf.ValueTypeNames.Asset)
    file.Set(Sdf.AssetPath(path.as_posix()))
    texture.CreateInput("filtertype", Sdf.ValueTypeNames.String).Set("closest")
    output = texture.CreateOutput("out", Sdf.ValueTypeNames.Color3f)
    opacity = shader.CreateInput("opacity", Sdf.ValueTypeNames.Color3f)
    uv = UsdGeom.PrimvarsAPI(mesh).GetPrimvar("st").GetAttr()
    coordinates = uv.Get()

    opaque, reference = capture("opacity-opaque")
    covered = opaque["covered_pixels"]
    assert opaque["opacity_map_materials"] == 0
    assert opacity.ConnectToSource(output)
    masked, image = capture("opacity-image")
    assert masked["opacity_map_materials"] == 1
    assert 0.45 * covered < masked["covered_pixels"] < 0.55 * covered, masked
    y = image.height() // 2
    left, right = image.width() // 4, image.width() * 3 // 4
    assert image.pixelColor(left, y).getRgb()[:3] != reference.pixelColor(left, y).getRgb()[:3]
    assert image.pixelColor(right, y).getRgb()[:3] == reference.pixelColor(right, y).getRgb()[:3]

    uv.Block()
    no_uv, image = capture("opacity-no-uv")
    assert no_uv["opacity_map_materials"] == 1 and no_uv["covered_pixels"] == covered
    assert image == reference
    uv.Set(coordinates)
    file.Set(Sdf.AssetPath(path.with_suffix(".missing.png").as_posix()))
    missing, image = capture("opacity-missing-file")
    assert missing["opacity_map_materials"] == 0 and missing["covered_pixels"] == covered
    assert image == reference
    opacity.ClearSources()
    disconnected, image = capture("opacity-disconnected")
    assert disconnected["opacity_map_materials"] == 0 and image == reference
    return {"opaque_pixels": covered, "masked_pixels": masked["covered_pixels"]}
