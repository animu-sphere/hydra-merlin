"""Focused Forward lighting, shadow and camera-output checks."""

import itertools
import json
import math
import os
import runpy
from pathlib import Path

from pxr import Gf, Sdf, UsdGeom, UsdLux, UsdShade, Vt
from pxr.Usdviewq.common import ColorCorrectionModes, RenderModes
from PySide6.QtGui import QImage

# testusdview executes callbacks without __file__; the CMake runner supplies
# the helper path explicitly, independent of cwd and host script location.
_helpers = runpy.run_path(os.environ["MERLIN_USDVIEW_SMOKE_HELPERS"])
_render_phase = _helpers["_render_phase"]
_read_events = _helpers["_read_events"]


def check_center_headroom(center, albedo, enabled, phase):
    if enabled:
        assert all(0 < channel < 255 for channel in center), f"{phase}: lost headroom: {center}"
    else:
        assert center == [0, 0, 0], f"{phase}: disabled light contributed energy: {center}"


def _check_forward_lighting(app_controller):
    """Isolate the real Hdx camera light and the host output transform."""
    stage = app_controller._dataModel.stage
    settings = app_controller._dataModel.viewSettings
    stage.GetPrimAtPath("/World").SetActive(False)
    mesh = UsdGeom.Mesh.Define(stage, "/ForwardProbe")
    mesh.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    mesh.CreatePointsAttr(Vt.Vec3fArray([
        Gf.Vec3f(-1.2, -1.2, 0), Gf.Vec3f(1.2, -1.2, 0),
        Gf.Vec3f(1.2, 1.2, 0), Gf.Vec3f(-1.2, 1.2, 0)]))
    mesh.CreateFaceVertexCountsAttr(Vt.IntArray([4]))
    mesh.CreateFaceVertexIndicesAttr(Vt.IntArray([0, 1, 2, 3]))
    mesh.CreateNormalsAttr(Vt.Vec3fArray([Gf.Vec3f(0, 0, 1)] * 4))
    mesh.SetNormalsInterpolation(UsdGeom.Tokens.vertex)
    material = UsdShade.Material.Define(stage, "/ForwardMaterial")
    shader = UsdShade.Shader.Define(stage, "/ForwardMaterial/Preview")
    shader.CreateIdAttr("UsdPreviewSurface")
    shader.CreateInput("diffuseColor", Sdf.ValueTypeNames.Color3f).Set(
        Gf.Vec3f(0.4, 0.1875, 0.1))
    material.CreateSurfaceOutput().ConnectToSource(
        shader.ConnectableAPI(), "surface")
    UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim()).Bind(material)
    app_controller._dataModel.selection.clearPrims()
    settings.renderMode = RenderModes.SMOOTH_SHADED
    settings.domeLightEnabled = False
    settings.enableSceneLights = True
    view = app_controller._stageView
    view.DrawAxis = lambda _: None
    view.SetPhysicalWindowSize(401, 301)
    camera_attr = stage.GetPrimAtPath("/Camera").GetAttribute("xformOp:transform")
    static = Gf.Matrix4d(1).SetTranslate(Gf.Vec3d(0, 0, 5))
    moving = Gf.Matrix4d(1).SetLookAt(
        Gf.Vec3d(2.5, 0, 4.330127), Gf.Vec3d(0), Gf.Vec3d(0, 1, 0)).GetInverse()
    root, ext = os.path.splitext(os.environ["MERLIN_HYDRA2_SMOKE_IMAGE"])
    evidence = []
    centers = {}
    settings.colorCorrectionMode = ColorCorrectionModes.DISABLED
    settings.ambientLightOnly = False
    camera_attr.Set(static)
    if os.environ.get("MERLIN_FORWARD_NAVIGATION_ONLY") == "1":
        # FreeCamera uses focus distance as the orbit/pan scale. USD's default
        # zero distance cannot exercise truck or dolly; widen the lens so every
        # gesture also changes the patch silhouette inside the framebuffer.
        camera = UsdGeom.Camera(stage.GetPrimAtPath("/Camera"))
        camera.CreateFocusDistanceAttr(5)
        camera.CreateFocalLengthAttr(25)
    _render_phase(app_controller, "baseline")

    if os.environ.get("MERLIN_FORWARD_NORMALS_ONLY") == "1":
        normals = runpy.run_path(os.path.join(
            os.path.dirname(os.environ["MERLIN_USDVIEW_SMOKE_HELPERS"]),
            "forward_normals_usdview_test.py"))
        normals["check_forward_normals"](
            app_controller, root, ext, _render_phase, _read_events)
        return

    if os.environ.get("MERLIN_FORWARD_NAVIGATION_ONLY") == "1":
        navigation = runpy.run_path(os.path.join(
            os.path.dirname(os.environ["MERLIN_USDVIEW_SMOKE_HELPERS"]),
            "forward_navigation_usdview_test.py"))
        navigation["check_forward_navigation"](
            app_controller, shader, root, ext, _render_phase, _read_events,
            check_center=check_center_headroom)
        return

    if os.environ.get("MERLIN_FORWARD_MOTION_ONLY") == "1":
        _check_forward_motion(app_controller, shader, camera_attr, root, ext)
        return

    def pixels(phase):
        image = QImage(f"{root}-{phase}{ext}").convertToFormat(
            QImage.Format.Format_RGBA8888)
        assert not image.isNull()
        rgb = image.pixelColor(image.width() // 2, image.height() // 2)
        return bytes(image.constBits())[:image.sizeInBytes()], [
            rgb.red(), rgb.green(), rgb.blue()]

    for albedo, value in (("color", Gf.Vec3f(0.4, 0.1875, 0.1)),
                          ("white", Gf.Vec3f(1))):
        shader.GetInput("diffuseColor").Set(value)
        for output, correction in (
                ("linear", ColorCorrectionModes.DISABLED),
                ("srgb", ColorCorrectionModes.SRGB)):
            settings.colorCorrectionMode = correction
            for enabled in (False, True):
                settings.ambientLightOnly = enabled  # usdview's Camera Light checkbox
                images = {}
                for pose, transform in (("static", static), ("moving", moving),
                                        ("restored", static)):
                    camera_attr.Set(transform)
                    phase = f"lighting-{albedo}-{output}-{'on' if enabled else 'off'}-{pose}"
                    # First capture consumes the edit. Repeated converged captures
                    # check stability after motion and light re-creation.
                    _render_phase(app_controller, phase)
                    image, center = pixels(phase)
                    for _ in range(2):
                        event = _render_phase(app_controller, phase)
                        assert pixels(phase)[0] == image, f"{phase}: static flicker"
                    events = [e for e in _read_events() if e["phase"] == phase]
                    for event in events:
                        for field in ("points_fetch_count", "topology_fetch_count",
                                      "primvar_fetch_count", "upload_bytes",
                                      "pipeline_creation_count"):
                            assert event[field] == 0, f"{phase}: unexpected {field}"
                    assert event["draw_count"] == 1
                    assert event["generated_material_fallback_count"] == 0
                    check_center_headroom(center, albedo, enabled, phase)
                    images[pose] = image
                    centers[(output, enabled, pose)] = center
                    evidence.append({"phase": phase, "center_rgb": center,
                                     "camera_light": enabled, "output": output,
                                     "albedo": albedo, "upload_bytes": event["upload_bytes"],
                                     "pipeline_creation_count": event["pipeline_creation_count"]})
                assert images["static"] == images["restored"], "camera return changed image"
                assert images["static"] != images["moving"], "camera motion had no effect"

        def srgb(value):
            linear = value / 255.0
            return round(255 * (12.92 * linear if linear <= 0.0031308 else
                                1.055 * linear ** (1 / 2.4) - 0.055))

        for enabled in (False, True):
            for pose in ("static", "moving", "restored"):
                linear = centers[("linear", enabled, pose)]
                display = centers[("srgb", enabled, pose)]
                assert all(abs(actual - srgb(value)) <= 2
                           for actual, value in zip(display, linear)), (
                    f"unexpected host sRGB transform: {linear} -> {display}")
        for output in ("linear", "srgb"):
            off = centers[(output, False, "static")]
            on = centers[(output, True, "static")]
            moved = centers[(output, True, "moving")]
            assert all(a < b for a, b in zip(off, on)), "camera-light energy regression"
            assert all(a >= b for a, b in zip(on, moved)), "camera-light direction regression"
            assert off == centers[(output, False, "moving")], "disabled light contributed energy"
    with open(root + "-forward-lighting.json", "w", encoding="utf-8") as stream:
        json.dump({"schema": "merlin-usdview-forward-lighting/v2",
                   "backend": os.environ["MERLIN_HYDRA2_TEST_BACKEND"],
                   "white_off_policy": "black-required",
                   "lighting_profile": "forward-explicit-lights-reinhard/v1",
                   "off_policy": "no-light-contribution",
                   "srgb_center_tolerance": 2, "phases": evidence}, stream, indent=2)
        stream.write("\n")

    _check_forward_output(app_controller, shader, camera_attr, static, root, ext)
    _check_host_light_switches(app_controller, stage, shader, root, ext, _render_phase)
    _check_point_light(app_controller, stage, pixels)
    _check_environment_and_area_lighting(app_controller, stage, root, ext, pixels)
    _check_directional_shadow(app_controller, stage, pixels, root)


def _check_host_light_switches(app_controller, stage, shader, root, ext, capture):
    settings = app_controller._dataModel.viewSettings
    settings.colorCorrectionMode = ColorCorrectionModes.DISABLED
    UsdGeom.Camera(stage.GetPrimAtPath("/Camera")).GetFocalLengthAttr().Set(25)
    shader.GetInput("diffuseColor").Set(Gf.Vec3f(0.5))
    light = UsdLux.DistantLight.Define(stage, "/ForwardAuthoredLight")
    light.CreateColorAttr(Gf.Vec3f(1, 0, 0))
    light.CreateAngleAttr(10)
    light.CreateIntensityAttr(0.25 / math.sin(math.radians(5)) ** 2)

    def sample(phase):
        capture(app_controller, phase)
        image = QImage(f"{root}-{phase}{ext}")
        assert not image.isNull(), phase
        center = image.pixelColor(image.width() // 2, image.height() // 2)
        background = [image.pixelColor(x, 8).getRgb() for x in range(8, image.width() - 8, 16)]
        return [center.red(), center.green(), center.blue()], background

    samples = {}
    for scene, camera, dome in itertools.product((0, 1), repeat=3):
        settings.enableSceneLights = bool(scene)
        settings.ambientLightOnly = bool(camera)
        settings.domeLightEnabled = bool(dome)
        samples[scene, camera, dome] = sample(f"light-switches-{scene}{camera}{dome}")

    off = samples[0, 0, 0][0]
    scene_only = samples[1, 0, 0][0]
    camera_only = samples[0, 1, 0][0]
    both = samples[1, 1, 0][0]
    dome_only = samples[0, 0, 1][0]
    assert scene_only[0] > off[0] and scene_only[1:] == off[1:], samples
    assert all(a > b for a, b in zip(camera_only, off)), samples
    assert both[0] > camera_only[0] and both[1:] == camera_only[1:], samples
    assert all(a > b for a, b in zip(dome_only, off)), samples
    clear = samples[0, 0, 0][1]
    panorama = samples[0, 0, 1][1]
    assert len(set(panorama)) > 4 and panorama != clear, samples
    for (scene, camera, dome), (_, background) in samples.items():
        assert background == (panorama if dome else clear), (scene, camera, dome)
    settings.domeLightTexturesVisible = False
    center, background = sample("light-switches-dome-hidden")
    assert center == samples[1, 1, 1][0] and background == clear
    settings.domeLightTexturesVisible = True
    assert sample("light-switches-dome-restored") == samples[1, 1, 1]
    with open(root + "-light-switches.json", "w", encoding="utf-8") as stream:
        json.dump({"".join(map(str, state)): {"center_rgb": data[0], "background": data[1]}
                   for state, data in samples.items()}, stream, indent=2)
    light.GetPrim().SetActive(False)


def _check_point_light(app_controller, stage, pixels):
    settings = app_controller._dataModel.viewSettings
    settings.ambientLightOnly = False
    settings.domeLightEnabled = False
    settings.enableSceneLights = True

    def sample(name, expected, kind="point"):
        phase = f"{kind}-light-{name}"
        event = _render_phase(app_controller, phase)
        image, center = pixels(phase)
        expected_blue = round(255 * expected / (1 + expected))
        assert center[:2] == [0, 0] and abs(center[2] - expected_blue) <= 1, (phase, center)
        assert event["validation_messages"] == 0 and event["draw_count"] == 1, phase
        for field in ("points_fetch_count", "topology_fetch_count", "primvar_fetch_count",
                      "upload_bytes", "pipeline_creation_count"):
            assert event[field] == 0, (phase, field, event[field])
        return image

    baseline = sample("unlit", 0)
    area = UsdLux.SphereLight.Define(stage, "/ForwardAreaLight")
    area.CreateIntensityAttr(10.0)
    UsdGeom.Xformable(area.GetPrim()).AddTranslateOp().Set(Gf.Vec3d(0, 0, 1))
    assert sample("area-fallback", 0) == baseline
    area.GetPrim().SetActive(False)
    light = UsdLux.SphereLight.Define(stage, "/ForwardPointLight")
    light.CreateTreatAsPointAttr(True)
    light.CreateColorAttr(Gf.Vec3f(0, 0, 1))
    light.CreateIntensityAttr(0.8 * math.pi)
    translate = UsdGeom.Xformable(light.GetPrim()).AddTranslateOp()
    translate.Set(Gf.Vec3d(0, 0, 1))
    near = sample("near", 0.4)
    translate.Set(Gf.Vec3d(0, 0, 2))
    sample("far", 0.1)
    light.CreateExposureAttr(1.0)
    sample("exposed", 0.2)
    light.GetExposureAttr().Set(0.0)
    translate.Set(Gf.Vec3d(0, 0, 1))
    assert sample("restored", 0.4) == near
    settings.enableSceneLights = False
    assert sample("disabled", 0) == baseline

    settings.enableSceneLights = True
    shaping = UsdLux.ShapingAPI.Apply(light.GetPrim())
    angle = shaping.CreateShapingConeAngleAttr(20.0)
    softness = shaping.CreateShapingConeSoftnessAttr(0.0)
    rotate = UsdGeom.Xformable(light.GetPrim()).AddRotateYOp()
    rotate.Set(15.0)
    hard = sample("hard-edge", 0.4, "spot")
    softness.Set(0.5)
    soft = sample("soft-edge", 0.2, "spot")
    assert hard != soft
    angle.Set(181.0)
    rotate.Set(180.0)
    assert sample("invalid-angle", 0.2, "spot") == soft
    angle.Set(20.0)
    assert sample("rotated-away", 0, "spot") == baseline
    rotate.Set(15.0)
    assert sample("restored", 0.2, "spot") == soft
    settings.enableSceneLights = False
    assert sample("disabled", 0, "spot") == baseline


def _check_environment_and_area_lighting(app_controller, stage, root, ext, pixels):
    settings = app_controller._dataModel.viewSettings
    stage.GetPrimAtPath("/ForwardPointLight").SetActive(False)
    settings.enableSceneLights = True

    def capture(name, warmed=True):
        phase = f"environment-area-{name}"
        event = _render_phase(app_controller, phase)
        assert event["validation_messages"] == 0 and event["draw_count"] == 1, phase
        if warmed:
            for field in ("points_fetch_count", "topology_fetch_count", "primvar_fetch_count",
                          "upload_bytes", "pipeline_creation_count"):
                assert event[field] == 0, (phase, field, event[field])
        image = QImage(f"{root}-{phase}{ext}")
        return pixels(phase)[1], image.pixelColor(8, 8).getRgb()[:3]

    def check_temperature(light, name):
        color = light.GetColorAttr()
        original_color = color.Get()
        authored = Gf.Vec3f(0.5, 0.75, 0.9)
        white = UsdLux.BlackbodyTemperatureAsRgb(6500)
        warm = UsdLux.BlackbodyTemperatureAsRgb(3000)
        tint = Gf.Vec3f(*(warm[i] / white[i] for i in range(3)))
        color.Set(Gf.CompMult(authored, tint))
        reference = capture(f"{name}-temperature-reference")

        color.Set(authored)
        enabled = light.CreateEnableColorTemperatureAttr(True)
        temperature = light.CreateColorTemperatureAttr(3000)
        assert capture(f"{name}-temperature-warm") == reference

        temperature.Set(999)
        color.Set(Gf.Vec3f(1))
        assert capture(f"{name}-temperature-invalid") == reference

        color.Set(authored)
        temperature.Clear()
        neutral = capture(f"{name}-temperature-neutral")
        assert neutral != reference, (name, neutral, reference)
        enabled.Set(False)
        temperature.Set(999)
        assert capture(f"{name}-temperature-disabled") == neutral
        color.Set(original_color)

    dark = capture("unlit")
    rect = UsdLux.RectLight.Define(stage, "/ForwardRectangle")
    rect.CreateColorAttr(Gf.Vec3f(1, 0, 0))
    rect.CreateIntensityAttr(math.pi)
    width = rect.CreateWidthAttr(0.5)
    rect.CreateHeightAttr(0.5)
    transform = UsdGeom.Xformable(rect.GetPrim())
    transform.AddTranslateOp().Set(Gf.Vec3d(0, 0, 1))
    rotation = transform.AddRotateYOp()
    rotation.Set(0)
    small = capture("rect-small")
    assert small[0][0] > 10 and small[0][1:] == [0, 0], small
    width.Set(1)
    large = capture("rect-large")
    assert large[0][0] > small[0][0] + 10 and large[0][1:] == [0, 0], large
    width.Set(0)
    assert capture("rect-invalid-width") == large
    width.Set(1)
    rotation.Set(180)
    assert capture("rect-back") == dark
    rotation.Set(0)
    assert capture("rect-restored") == large
    normalize = rect.CreateNormalizeAttr(True)
    rect.GetIntensityAttr().Set(math.pi / 4)
    exposure = rect.CreateExposureAttr(1)
    assert capture("rect-normalized-exposure") == large
    normalize.Set(False)
    rect.GetIntensityAttr().Set(math.pi)
    exposure.Set(0)
    check_temperature(rect, "rect")

    dome = UsdLux.DomeLight.Define(stage, "/ForwardUniformDome")
    dome.CreateColorAttr(Gf.Vec3f(0, 0.5, 0))
    dome.CreateIntensityAttr(1)
    mixed, background = capture("uniform-mixed", warmed=False)
    assert mixed[0] == large[0][0] and abs(mixed[1] - 51) <= 1 and mixed[2] == 0, mixed
    assert background[0] == background[2] == 0 and abs(background[1] - 128) <= 1, background
    settings.domeLightTexturesVisible = False
    assert capture("uniform-hidden") == (mixed, dark[1])
    exposure = dome.CreateExposureAttr(-1)
    dim, _ = capture("uniform-dimmer")
    assert dim[0] == mixed[0] and abs(dim[1] - 28) <= 1 and dim[2] == 0, dim
    exposure.Set(0)
    settings.domeLightTexturesVisible = True
    assert capture("uniform-restored") == (mixed, background)
    dome.GetPrim().SetActive(False)
    rect.GetPrim().SetActive(False)
    assert capture("removed") == dark

    disk = UsdLux.DiskLight.Define(stage, "/ForwardDisk")
    disk.CreateColorAttr(Gf.Vec3f(0, 0, 1))
    disk.CreateIntensityAttr(math.pi)
    radius = disk.CreateRadiusAttr(0.25)
    transform = UsdGeom.Xformable(disk.GetPrim())
    transform.AddTranslateOp().Set(Gf.Vec3d(0, 0, 1))
    rotation = transform.AddRotateYOp()
    rotation.Set(0)
    small, _ = capture("disk-small")
    radius.Set(0.5)
    large, background = capture("disk-large")
    assert small[:2] == large[:2] == [0, 0] and large[2] > small[2] > 10
    radius.Set(-1)
    assert capture("disk-invalid-radius") == (large, background)
    radius.Set(0.5)
    rotation.Set(180)
    assert capture("disk-back") == dark
    rotation.Set(0)
    assert capture("disk-restored") == (large, background)
    check_temperature(disk, "disk")
    disk.GetPrim().SetActive(False)

    fixtures = Path(os.environ["MERLIN_USDVIEW_SMOKE_HELPERS"]).parent / "fixtures"
    dome = UsdLux.DomeLight.Define(stage, "/ForwardTexturedDome")
    dome.CreateTextureFormatAttr(UsdLux.Tokens.latlong)
    dome.CreateExposureAttr(-1)
    texture = dome.CreateTextureFileAttr()

    def use(file, phase):
        texture.Set(Sdf.AssetPath((fixtures / file).resolve().as_posix()))
        samples = capture(phase, warmed=False)
        return samples, pixels(f"environment-area-{phase}")[0]

    reference, reference_pixels = use("dome-rgbe-reference.hdr", "exr-hdr-reference")
    assert reference[0] != dark[0] and reference[1] != dark[1], reference
    assert use("dome-rgb-half.exr", "exr-half") == (reference, reference_pixels)
    assert use("dome-rgba-float.exr", "exr-float") == (reference, reference_pixels)
    check_temperature(dome, "exr")
    settings.domeLightTexturesVisible = False
    assert capture("exr-hidden") == (reference[0], dark[1])
    settings.domeLightTexturesVisible = True
    assert use("missing-dome.exr", "exr-invalid") == (reference, reference_pixels)
    dome.GetPrim().SetActive(False)
    assert capture("exr-removed") == dark


def _check_directional_shadow(app_controller, stage, pixels, root):
    settings = app_controller._dataModel.viewSettings
    stage.GetPrimAtPath("/ForwardPointLight").SetActive(False)
    settings.enableSceneLights = True
    caster = UsdGeom.Mesh.Define(stage, "/ForwardShadowCaster")
    caster.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    caster.CreatePointsAttr(Vt.Vec3fArray([
        Gf.Vec3f(0.4, -0.2, 0.6), Gf.Vec3f(0.8, -0.2, 0.6),
        Gf.Vec3f(0.8, 0.2, 0.6), Gf.Vec3f(0.4, 0.2, 0.6)]))
    caster.CreateFaceVertexCountsAttr(Vt.IntArray([4]))
    caster.CreateFaceVertexIndicesAttr(Vt.IntArray([0, 1, 2, 3]))
    caster_translate = UsdGeom.Xformable(caster.GetPrim()).AddTranslateOp()
    caster_translate.Set(Gf.Vec3d(0))
    fill = UsdLux.DistantLight.Define(stage, "/ForwardShadowFill")
    fill.CreateColorAttr(Gf.Vec3f(0, 1, 0))
    fill.CreateNormalizeAttr(True)
    fill.CreateIntensityAttr(math.pi)
    UsdLux.ShadowAPI.Apply(fill.GetPrim()).CreateShadowEnableAttr(False)
    sun = UsdLux.DistantLight.Define(stage, "/ForwardShadowSun")
    sun.CreateColorAttr(Gf.Vec3f(1, 0, 0))
    sun.CreateNormalizeAttr(True)
    sun.CreateIntensityAttr(math.pi)
    sun_rotate = UsdGeom.Xformable(sun.GetPrim()).AddRotateYOp()
    sun_rotate.Set(45)
    shadow_enabled = UsdLux.ShadowAPI.Apply(sun.GetPrim()).CreateShadowEnableAttr(False)
    view = app_controller._stageView
    evidence = {}
    depth_by_pose = {}

    def pick(phase, position, expected):
        camera, aspect = view.resolveCamera()
        frustum = camera.frustum
        ndc = (frustum.ComputeViewMatrix() * frustum.ComputeProjectionMatrix()).Transform(position)
        viewport = (view.computeCameraViewport(aspect) if view._cropImageToCameraViewport
                    else view.computeWindowViewport())
        x = viewport[0] + (ndc[0] + 1) * viewport[2] / 2
        y = viewport[1] + (1 - ndc[1]) * viewport[3] / 2
        inside, narrowed = view.computePickFrustum(x, y)
        assert inside, (phase, position)
        hits = view.pick(narrowed)
        assert len(hits) == 1, (phase, position, hits)
        hit = hits[0]
        assert str(hit.hitPrimPath) == expected and hit.hitInstanceIndex == -1, (
            phase, position, hit.hitPrimPath, hit.hitInstanceIndex)
        assert math.isclose(hit.hitPoint[2], position[2], rel_tol=0, abs_tol=1e-4), (
            phase, position, hit.hitPoint)
        return {"prim_path": str(hit.hitPrimPath), "instance_id": hit.hitInstanceIndex,
                "world_z": hit.hitPoint[2]}

    def capture(label, caster_y=0):
        phase = "directional-shadow-" + label
        event = _render_phase(app_controller, phase)
        assert event["draw_count"] == 2 and event["validation_messages"] == 0, phase
        checksum = event["camera_depth_checksum"]
        assert checksum and checksum == depth_by_pose.setdefault(caster_y, checksum), phase
        receiver = pick(phase, Gf.Vec3d(0), "/ForwardProbe")
        caster_hit = pick(phase, Gf.Vec3d(0.6, caster_y, 0.6), "/ForwardShadowCaster")
        evidence[phase] = {"camera_depth_checksum": checksum,
                           "receiver": receiver, "caster": caster_hit}
        return pixels(phase)

    unshadowed, lit = capture("off")
    shadow_enabled.Set(True)
    shadowed, center = capture("on")
    assert lit[0] > 35 and lit[1] > 50 and lit[2] == 0, lit
    assert center == [0, lit[1], 0], (lit, center)
    assert capture("repeat")[0] == shadowed

    caster_translate.Set(Gf.Vec3d(0, 0.5, 0))
    moved, moved_center = capture("caster-moved", caster_y=0.5)
    assert moved_center == lit, (lit, moved_center)
    shadow_enabled.Set(False)
    assert capture("caster-moved-off", caster_y=0.5)[0] != moved, "moved caster lost its shadow"
    caster_translate.Set(Gf.Vec3d(0))
    shadow_enabled.Set(True)
    assert capture("caster-restored")[0] == shadowed

    sun_rotate.Set(0)
    _, rotated_center = capture("sun-rotated")
    assert rotated_center[0] > lit[0] and rotated_center[1:] == lit[1:], rotated_center
    sun_rotate.Set(45)
    assert capture("sun-restored")[0] == shadowed

    shadow_enabled.Set(False)
    assert capture("restored")[0] == unshadowed
    assert depth_by_pose[0] != depth_by_pose[0.5], "caster motion left camera depth unchanged"
    with open(root + "-directional-shadow.json", "w", encoding="utf-8") as stream:
        json.dump({"schema": "merlin-usdview-directional-shadow/v1",
                   "phases": evidence}, stream, indent=2)
        stream.write("\n")


def _check_forward_output(app_controller, shader, camera_attr, static, root, ext):
    settings = app_controller._dataModel.viewSettings
    view = app_controller._stageView
    camera_attr.Set(static)
    settings.ambientLightOnly = True
    shader.GetInput("diffuseColor").Set(Gf.Vec3f(0.4, 0.1875, 0.1))
    camera_light = 15000 * math.sin(math.radians(0.53 / 2)) ** 2
    scene = [base * camera_light for base in (0.4, 0.1875, 0.1)]

    def image(phase):
        result = QImage(f"{root}-{phase}{ext}").convertToFormat(QImage.Format.Format_RGBA8888)
        assert not result.isNull()
        color = result.pixelColor(result.width() // 2, result.height() // 2)
        return bytes(result.constBits())[:result.sizeInBytes()], [color.red(), color.green(), color.blue()]

    evidence = []
    for output, correction in (("linear", ColorCorrectionModes.DISABLED),
                               ("srgb", ColorCorrectionModes.SRGB)):
        settings.colorCorrectionMode = correction
        view.SetRendererSetting("merlin:exposureEv", 0.0)
        view.SetRendererSetting("merlin:toneMapping", "reinhard")
        baseline_phase = f"output-{output}-baseline"
        _render_phase(app_controller, baseline_phase)
        baseline = image(baseline_phase)[0]
        for tone in ("none", "reinhard"):
            view.SetRendererSetting("merlin:toneMapping", tone)
            assert view.GetRendererSetting("merlin:toneMapping") == tone
            for ev in (-2, 0, 1, 4):
                view.SetRendererSetting("merlin:exposureEv", float(ev))
                assert view.GetRendererSetting("merlin:exposureEv") == float(ev)
                phase = f"output-{output}-{tone}-ev{ev}"
                _render_phase(app_controller, phase)
                captured, center = image(phase)
                event = _render_phase(app_controller, phase)
                assert image(phase)[0] == captured, f"{phase}: output flicker"
                for field in ("points_fetch_count", "topology_fetch_count", "primvar_fetch_count",
                              "upload_bytes", "pipeline_creation_count"):
                    assert event[field] == 0, f"{phase}: unexpected {field}"
                expected = []
                for value in scene:
                    value *= 2 ** ev
                    value = value / (1 + value) if tone == "reinhard" else value
                    # The public AOV is UNorm; the host encodes that quantized value.
                    value = round(255 * max(0, min(1, value))) / 255
                    if output == "srgb":
                        value = 12.92 * value if value <= 0.0031308 else 1.055 * value ** (1 / 2.4) - 0.055
                    expected.append(round(255 * value))
                tolerance = 1 if output == "linear" else 2
                assert max(abs(a - b) for a, b in zip(center, expected)) <= tolerance, (phase, center, expected)
                evidence.append({"phase": phase, "exposure_ev": ev, "tone_mapping": tone,
                                 "output": output, "center_rgb": center, "expected_rgb": expected,
                                 "upload_bytes": event["upload_bytes"],
                                 "pipeline_creation_count": event["pipeline_creation_count"]})
        view.SetRendererSetting("merlin:exposureEv", 0.0)
        view.SetRendererSetting("merlin:toneMapping", "reinhard")
        restored = f"output-{output}-restored"
        _render_phase(app_controller, restored)
        assert image(restored)[0] == baseline, "restoring output did not restore exact host image"
    with open(root + "-forward-output.json", "w", encoding="utf-8") as stream:
        json.dump({"schema": "merlin-usdview-forward-output/v1", "phases": evidence}, stream, indent=2)
        stream.write("\n")


def _check_forward_motion(app_controller, shader, camera_attr, root, ext):
    """Compare the first render of every moving pose to a settled reference.

    No event-loop iteration or convergence wait is allowed between a camera
    edit and its screenshot. Qt's framebuffer grab renders synchronously; the
    event count below verifies that it rendered exactly once on this host.
    """
    from pxr import Trace

    settings = app_controller._dataModel.viewSettings
    view = app_controller._stageView
    poses = []
    for index in range(17):
        angle = math.radians(30 * index / 16)
        poses.append(Gf.Matrix4d(1).SetLookAt(
            Gf.Vec3d(5 * math.sin(angle), 0, 5 * math.cos(angle)),
            Gf.Vec3d(0), Gf.Vec3d(0, 1, 0)).GetInverse())

    def pixels(phase):
        image = QImage(f"{root}-{phase}{ext}").convertToFormat(
            QImage.Format.Format_RGBA8888)
        assert not image.isNull(), f"{phase}: missing image"
        center = image.pixelColor(image.width() // 2, image.height() // 2)
        return bytes(image.constBits())[:image.sizeInBytes()], [
            center.red(), center.green(), center.blue()]

    evidence = []
    for albedo, value in (("color", Gf.Vec3f(0.4, 0.1875, 0.1)),
                          ("white", Gf.Vec3f(1))):
        shader.GetInput("diffuseColor").Set(value)
        for output, correction in (
                ("linear", ColorCorrectionModes.DISABLED),
                ("srgb", ColorCorrectionModes.SRGB)):
            settings.colorCorrectionMode = correction
            for enabled in (False, True):
                settings.ambientLightOnly = enabled
                prefix = f"motion-{albedo}-{output}-{'on' if enabled else 'off'}"
                references = []
                for index, transform in enumerate(poses):
                    camera_attr.Set(transform)
                    phase = f"{prefix}-reference-{index:02d}"
                    _render_phase(app_controller, phase)
                    references.append(pixels(phase)[0])
                # Settle only the material/output/light transition and starting
                # pose. The following sweep has no convergence or idle frames.
                camera_attr.Set(poses[0])
                _render_phase(app_controller, prefix + "-warmup")
                for leg, indices in (("out", range(1, len(poses))),
                                     ("back", range(len(poses) - 2, -1, -1))):
                    for index in indices:
                        phase = f"{prefix}-{leg}-{index:02d}"
                        trace = Trace.Collector()
                        trace.BeginEvent("MerlinPhase:" + phase)
                        try:
                            os.environ["MERLIN_HYDRA2_REGRESSION_PHASE"] = phase
                            camera_attr.Set(poses[index])
                            view.SetForceRefresh(True)
                            view.updateView()
                            app_controller._takeShot(
                                f"{root}-{phase}{ext}", iterations=0,
                                waitForConvergence=False)
                        finally:
                            trace.EndEvent("MerlinPhase:" + phase)
                        events = [e for e in _read_events() if e["phase"] == phase]
                        assert len(events) == 1, (
                            f"{phase}: expected one immediate render, got {len(events)}")
                        event = events[0]
                        image, center = pixels(phase)
                        assert image == references[index], (
                            f"{phase}: first moving frame differs from settled pose")
                        assert event["camera_aspects"] & (1 << 7), (
                            f"{phase}: camera edit did not reach the renderer")
                        assert event["buffers_written"] == 4
                        assert event["covered_pixels"] > 0
                        assert event["draw_count"] == 1
                        assert event["validation_enabled"] == 1
                        assert event["validation_messages"] == 0
                        assert event["generated_material_fallback_count"] == 0
                        for field in ("points_fetch_count", "topology_fetch_count",
                                      "primvar_fetch_count", "upload_bytes",
                                      "pipeline_creation_count"):
                            assert event[field] == 0, f"{phase}: unexpected {field}"
                        check_center_headroom(center, albedo, enabled, phase)
                        evidence.append({
                            "phase": phase, "reference_phase":
                                f"{prefix}-reference-{index:02d}",
                            "pose_index": index, "yaw_degrees": 30 * index / 16,
                            "leg": leg, "albedo": albedo, "output": output,
                            "camera_light": enabled, "center_rgb": center,
                            "render_count": len(events),
                            "camera_resource_revision": event["camera_resource_revision"],
                            "upload_bytes": event["upload_bytes"],
                            "pipeline_creation_count": event["pipeline_creation_count"]})
                assert references[0] != references[-1], "motion had no image effect"
    with open(root + "-forward-motion.json", "w", encoding="utf-8") as stream:
        json.dump({"schema": "merlin-usdview-forward-motion/v1",
                   "capture_policy": "one-render-no-event-loop-no-convergence-wait",
                   "pose_count": len(poses), "maximum_yaw_degrees": 30,
                   "first_frame_reference_channel_tolerance": 0,
                   "phases": evidence}, stream, indent=2)
        stream.write("\n")


def testUsdviewInputFunction(appController):
    settings = appController._dataModel.viewSettings
    settings.showBBoxes = False
    settings.showHUD = False
    _check_forward_lighting(appController)
