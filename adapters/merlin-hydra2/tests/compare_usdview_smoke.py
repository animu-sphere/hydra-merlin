#!/usr/bin/env python3
"""Compare Tier 0 and native Hgi usdview smoke evidence."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PySide6.QtGui import QImage


PHASES = (
    "baseline",
    "points",
    "topology",
    "primvar",
    "transform",
    "visibility",
    "camera",
    "material_parameter",
    "diagnostic",
    "recovery",
    "remove",
    "readd",
    "resize",
    "selection",
    "click-unselected",
    "click-hit",
    "click-overlay",
    "click-overlay-hidden",
    "click-miss",
    "click-moved",
    "click-resized-hit",
)
LIGHTING_PHASES = tuple(
    f"lighting-{albedo}-{output}-{light}-{pose}"
    for albedo in ("color", "white")
    for output in ("linear", "srgb")
    for light in ("off", "on")
    for pose in ("static", "moving", "restored")
)
LIGHT_SWITCH_PHASES = tuple(f"light-switches-{i:03b}" for i in range(8)) + (
    "light-switches-dome-hidden", "light-switches-dome-restored")
POINT_LIGHT_PHASES = tuple(f"point-light-{name}" for name in (
    "unlit", "area-fallback", "near", "far", "exposed", "restored", "disabled"))
SPOT_LIGHT_PHASES = tuple(f"spot-light-{name}" for name in (
    "hard-edge", "soft-edge", "invalid-angle", "rotated-away", "restored", "disabled"))
ENVIRONMENT_AREA_PHASES = tuple(f"environment-area-{name}" for name in (
    "unlit", "rect-small", "rect-large", "rect-invalid-width", "rect-back",
    "rect-restored", "rect-normalized-exposure", "uniform-mixed", "uniform-hidden", "uniform-dimmer",
    "uniform-restored", "removed", "disk-small", "disk-large", "disk-invalid-radius",
    "disk-back", "disk-restored", "exr-hdr-reference", "exr-half", "exr-float",
    "exr-hidden", "exr-invalid", "exr-removed")) + tuple(
    f"environment-area-{light}-temperature-{phase}"
    for light in ("rect", "disk", "exr")
    for phase in ("reference", "warm", "invalid", "neutral", "disabled")
)
MOTION_PHASES = tuple(
    f"motion-{albedo}-{output}-{light}-{leg}-{index:02d}"
    for albedo in ("color", "white")
    for output in ("linear", "srgb")
    for light in ("off", "on")
    for leg, indices in (("reference", range(17)), ("out", range(1, 17)),
                         ("back", range(15, -1, -1)))
    for index in indices
)
NAVIGATION_PHASES = tuple(
    f"navigation-{albedo}-{output}-{light}-{gesture}-{capture}"
    for albedo in ("color", "white")
    for output in ("linear", "srgb")
    for light in ("off", "on")
    for gesture in ("tumble", "truck", "zoom")
    for capture in (("start",) + tuple(
        f"{kind}-{index:02d}" for kind in ("reference", "immediate")
        for index in range(8)) + ("restored",))
)
NORMALS_PHASES = tuple(
    f"normals-{probe}-{view}"
    for probe in ("flat", "face-varying", "left-handed", "negative-scale",
                  "double-sided-back", "single-sided-back", "normal-map",
                  "normal-map-flipped-green", "normal-map-mirrored",
                  "normal-map-authored-tangents")
    for view in ("geometric-normal", "shading-normal-base", "normal",
                 "front-facing", "tangent", "bitangent")
)
OUTPUT_PHASES = tuple(
    f"output-{output}-{tone}-ev{ev}"
    for output in ("linear", "srgb")
    for tone in ("none", "reinhard")
    for ev in (-2, 0, 1, 4)
)
CHESS_PHASES = ("chess-dome", "chess-geometry", "chess-normal-base",
                "chess-normal", "chess-restored") + tuple(
    f"chess-{group}-{material_input}"
    for group in ("chessboard", "black", "white")
    for material_input in ("base_color", "normal", "metalness", "specular_roughness")
) + ("chess-inputs-restored", "chess-black-transmission-disabled",
     "chess-white-transmission-disabled", "chess-transmission-restored") + tuple(
    f"specular-{source}-{lighting}-{surface}"
    for source in ("camera", "distant")
    for lighting in ("direct", "dome")
    for surface in ("dielectric", "narrow", "broad")
) + ("specular-dome-only-off", "specular-dome-only-sharp", "specular-dome-only-rough") + tuple(
    f"surface-constants-{phase}"
    for phase in ("inline", "inline-edit", "connected", "connected-edit", "disconnected")
) + tuple(
    f"specular-constants-{source}-{phase}"
    for source in ("distant", "dome")
    for phase in ("default", "high-ior", "tinted", "half-weight", "zero-weight",
                  "matched-ior", "invalid-ior", "connected", "connected-tint",
                  "connected-weight", "restored")
) + tuple(
    f"emission-{phase}"
    for phase in ("default", "white", "color", "brighter", "invalid", "connected",
                  "connected-edit", "restored",
                  "image-without-uv", "image", "image-named-st", "image-dimmer",
                  "image-missing-file", "image-disconnected")
) + tuple(
    f"opacity-{phase}"
    for phase in ("opaque", "image", "no-uv", "missing-file", "disconnected")
)
CHESS_REFRACTION_PHASES = ("chess-refraction-opaque", "chess-refraction-opaque-green",
                          "chess-refraction-transmitted-green", "chess-refraction-restored")
CHESS_GENERATED_PHASES = tuple(f"chess-generated-{phase}" for phase in (
    "warm", "weight", "unsupported", "missing", "restored"))
MAX_CHANGED_PIXEL_FRACTION = 0.0025
MAX_MEAN_CHANNEL_ERROR = 0.25


def scene_phases(viewpoints: list[str]) -> tuple[str, ...]:
    return tuple(
        f"scene-{viewpoint}-authored-{output}-{light}-{gesture}-{capture}"
        for viewpoint in viewpoints
        for output in ("linear", "srgb")
        for light in ("off", "on")
        for gesture in ("tumble", "truck", "zoom")
        for capture in (("start",) + tuple(
            f"{kind}-{index:02d}" for kind in ("reference", "immediate")
            for index in range(8)) + ("restored",))
    )


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("tier0", type=Path)
    parser.add_argument("gpu_copy", type=Path)
    parser.add_argument("output", type=Path)
    fixture = parser.add_mutually_exclusive_group()
    fixture.add_argument("--forward-lighting-only", action="store_true")
    fixture.add_argument("--forward-motion-only", action="store_true")
    fixture.add_argument("--forward-navigation-only", action="store_true")
    fixture.add_argument("--forward-normals-only", action="store_true")
    fixture.add_argument("--forward-scene-only", action="store_true")
    fixture.add_argument("--forward-chess-only", action="store_true")
    parser.add_argument("--scene-viewpoints", nargs="+", default=["full", "quarter", "opposite"])
    return parser.parse_args()


def load_image(path: Path) -> QImage:
    image = QImage(str(path))
    if image.isNull():
        raise ValueError(f"could not load {path}")
    return image.convertToFormat(QImage.Format.Format_RGBA8888)


def compare_image(tier0_path: Path, gpu_copy_path: Path) -> dict:
    tier0 = load_image(tier0_path)
    gpu_copy = load_image(gpu_copy_path)
    if tier0.size() != gpu_copy.size():
        raise ValueError(
            f"image size mismatch for {tier0_path.name}: "
            f"{tier0.width()}x{tier0.height()} != "
            f"{gpu_copy.width()}x{gpu_copy.height()}"
        )

    tier0_bytes = bytes(tier0.constBits())[: tier0.sizeInBytes()]
    gpu_copy_bytes = bytes(gpu_copy.constBits())[: gpu_copy.sizeInBytes()]
    differences = [
        abs(tier0_value - gpu_copy_value)
        for tier0_value, gpu_copy_value in zip(tier0_bytes, gpu_copy_bytes)
    ]
    pixel_count = tier0.width() * tier0.height()
    changed_pixels = sum(
        any(differences[offset : offset + 4])
        for offset in range(0, len(differences), 4)
    )
    changed_fraction = changed_pixels / pixel_count
    mean_channel_error = sum(differences) / len(differences)
    if changed_fraction > MAX_CHANGED_PIXEL_FRACTION:
        raise ValueError(
            f"{tier0_path.name}: changed-pixel fraction "
            f"{changed_fraction:.6f} exceeds {MAX_CHANGED_PIXEL_FRACTION:.6f}"
        )
    if mean_channel_error > MAX_MEAN_CHANNEL_ERROR:
        raise ValueError(
            f"{tier0_path.name}: mean channel error "
            f"{mean_channel_error:.6f} exceeds {MAX_MEAN_CHANNEL_ERROR:.6f}"
        )
    return {
        "name": tier0_path.name,
        "width": tier0.width(),
        "height": tier0.height(),
        "pixel_count": pixel_count,
        "changed_pixels": changed_pixels,
        "changed_pixel_fraction": changed_fraction,
        "maximum_channel_error": max(differences, default=0),
        "mean_channel_error": mean_channel_error,
    }


def load_baseline(directory: Path) -> dict:
    report_path = directory / "merlin-hydra-performance.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    return next(phase for phase in report["phases"] if phase["name"] == "baseline")


def stage_median(phase: dict, stage: str) -> int | None:
    summary = phase["stages"][stage]["summary_ns"]
    return None if summary is None else summary["median"]


def performance_evidence(tier0: dict, gpu_copy: dict) -> dict:
    if not tier0["stages"]["render_buffer_map"]["available"]:
        raise ValueError("Tier 0 baseline has no RenderBuffer Map evidence")
    if not tier0["stages"]["host_upload"]["available"]:
        raise ValueError("Tier 0 baseline has no host-upload evidence")
    if not gpu_copy["stages"]["gpu_copy"]["available"]:
        raise ValueError("GPU-copy baseline has no copy evidence")
    if gpu_copy["stages"]["render_buffer_map"]["available"]:
        raise ValueError("GPU-copy baseline unexpectedly mapped color")
    if gpu_copy["stages"]["host_upload"]["available"]:
        raise ValueError("GPU-copy baseline unexpectedly uploaded color")

    tier0_counters = tier0["last_counters"]
    gpu_copy_counters = gpu_copy["last_counters"]
    if tier0_counters["cpu_readback_aov_count"] != 4:
        raise ValueError("Tier 0 baseline did not read back four AOVs")
    if gpu_copy_counters["cpu_readback_aov_count"] != 1:
        raise ValueError("GPU-copy regression did not read back only coverage depth")
    if gpu_copy_counters["readback_bytes"] >= tier0_counters["readback_bytes"]:
        raise ValueError("GPU-copy baseline did not reduce CPU readback bytes")

    tier0_readback = stage_median(tier0, "readback")
    tier0_upload = stage_median(tier0, "host_upload")
    gpu_readback = stage_median(gpu_copy, "readback")
    gpu_copy_time = stage_median(gpu_copy, "gpu_copy")
    return {
        "tier0": {
            "cpu_readback_aov_count": tier0_counters["cpu_readback_aov_count"],
            "readback_bytes": tier0_counters["readback_bytes"],
            "readback_median_ns": tier0_readback,
            "host_upload_median_ns": tier0_upload,
            "combined_transfer_median_ns": tier0_readback + tier0_upload,
        },
        "gpu_copy": {
            "cpu_readback_aov_count": gpu_copy_counters["cpu_readback_aov_count"],
            "readback_bytes": gpu_copy_counters["readback_bytes"],
            "readback_median_ns": gpu_readback,
            "gpu_copy_median_ns": gpu_copy_time,
            "combined_transfer_median_ns": gpu_readback + gpu_copy_time,
        },
        "delta": {
            "readback_bytes_saved": (
                tier0_counters["readback_bytes"]
                - gpu_copy_counters["readback_bytes"]
            ),
            "combined_transfer_median_ns_saved": (
                tier0_readback + tier0_upload - gpu_readback - gpu_copy_time
            ),
        },
    }


def main() -> None:
    args = parse_args()
    forward_only = (args.forward_lighting_only or args.forward_motion_only or
                    args.forward_navigation_only or args.forward_scene_only or
                    args.forward_normals_only or args.forward_chess_only)
    phases = PHASES
    forward_reports = []
    if forward_only:
        fixture = ("chess" if args.forward_chess_only else
                   "scene" if args.forward_scene_only else
                   "navigation" if args.forward_navigation_only else
                   "normals" if args.forward_normals_only else
                   "motion" if args.forward_motion_only else "lighting")
        fixture_phases = {"lighting": LIGHTING_PHASES, "motion": MOTION_PHASES,
                          "navigation": NAVIGATION_PHASES, "scene": scene_phases(args.scene_viewpoints),
                          "normals": NORMALS_PHASES,
                          "chess": CHESS_PHASES}[fixture]
        phases = ("baseline",) + fixture_phases
        for directory in (args.tier0, args.gpu_copy):
            report = json.loads((directory / f"usdview-first-frame-forward-{fixture}.json")
                                .read_text(encoding="utf-8"))
            version = 2 if fixture in ("lighting", "scene", "normals", "chess") else 1
            if report["schema"] != f"merlin-usdview-forward-{fixture}/v{version}":
                raise ValueError(f"unexpected Forward {fixture} schema in {directory}")
            if args.forward_scene_only:
                names = [view["name"] for view in report["scene"]["viewpoints"]]
                if names != args.scene_viewpoints:
                    raise ValueError(f"missing or reordered scene viewpoints in {directory}")
                if any(not phase["phase"].startswith(f"scene-{phase['viewpoint']}-")
                       for phase in report["phases"]):
                    raise ValueError(f"scene captures have inconsistent viewpoints in {directory}")
            if args.forward_motion_only or args.forward_navigation_only or args.forward_scene_only:
                if args.forward_navigation_only or args.forward_scene_only:
                    expected = [phase for phase in fixture_phases if "-immediate-" in phase]
                else:
                    expected = [phase for phase in fixture_phases if "-reference-" not in phase]
                if [phase["phase"] for phase in report["phases"]] != expected:
                    raise ValueError(f"missing or reordered {fixture} captures in {directory}")
                if any(phase["render_count"] != 1 for phase in report["phases"]):
                    raise ValueError(f"{fixture} capture rendered more than once in {directory}")
            forward_reports.append(report)
        if args.forward_normals_only:
            for report in forward_reports:
                if tuple(phase["phase"] for phase in report["phases"]) != NORMALS_PHASES:
                    raise ValueError("missing or reordered normals captures")
            # Debug views are exact renderer values; both hosts must agree on
            # every analytic center sample.
            centers = [[phase["center_rgb"] for phase in report["phases"]]
                       for report in forward_reports]
            if centers[0] != centers[1]:
                raise ValueError("normals debug views differ between presentation paths")
        if args.forward_scene_only and forward_reports[0]["scene"] != forward_reports[1]["scene"]:
            raise ValueError("external scene inputs differ between presentation paths")
        if args.forward_chess_only:
            if forward_reports[0]["root_layer_sha256"] != forward_reports[1]["root_layer_sha256"]:
                raise ValueError("Open Chess Set stages differ between presentation paths")
            if forward_reports[0]["backend"] != forward_reports[1]["backend"]:
                raise ValueError("Open Chess Set backends differ between presentation paths")
            refraction = [report["pawn_refraction_changed_pixels"] for report in forward_reports]
            if any(type(count) is not int or count <= 8 for count in refraction):
                raise ValueError("missing pawn refraction coverage")
            if refraction[0] != refraction[1]:
                raise ValueError("pawn refraction coverage differs between presentation paths")
            phases += CHESS_REFRACTION_PHASES
            if any("generated_board" in report for report in forward_reports):
                generated = [report.get("generated_board", {}).get("generated_draws", 0)
                             for report in forward_reports]
                if generated[0] <= 0 or generated[0] != generated[1]:
                    raise ValueError("generated material coverage differs between presentation paths")
                phases += CHESS_GENERATED_PHASES
        if args.forward_lighting_only:
            expected = list(LIGHTING_PHASES)
            for report in forward_reports:
                if [phase["phase"] for phase in report["phases"]] != expected:
                    raise ValueError("missing or reordered lighting captures")
            for key in ("backend", "off_policy", "white_off_policy"):
                if forward_reports[0].get(key) != forward_reports[1].get(key):
                    raise ValueError(f"lighting {key} differs between presentation paths")
    shadow_reports = []
    if args.forward_lighting_only:
        for directory in (args.tier0, args.gpu_copy):
            report = json.loads((directory / "usdview-first-frame-forward-output.json").read_text(encoding="utf-8"))
            if report["schema"] != "merlin-usdview-forward-output/v1" or tuple(
                    phase["phase"] for phase in report["phases"]) != OUTPUT_PHASES:
                raise ValueError(f"missing or reordered output transform phases in {directory}")
            for phase in report["phases"]:
                if phase["upload_bytes"] or phase["pipeline_creation_count"]:
                    raise ValueError(f"output edit rebuilt resources in {directory}")
        shadow_phases = tuple(f"directional-shadow-{label}"
                              for label in ("off", "on", "repeat", "caster-moved",
                                            "caster-moved-off", "caster-restored",
                                            "sun-rotated", "sun-restored", "restored"))
        for directory in (args.tier0, args.gpu_copy):
            report = json.loads((directory / "usdview-first-frame-directional-shadow.json")
                                .read_text(encoding="utf-8"))
            if (report["schema"] != "merlin-usdview-directional-shadow/v1" or
                    tuple(report["phases"]) != shadow_phases):
                raise ValueError(f"missing or reordered shadow phases in {directory}")
            shadow_reports.append(report)
        if shadow_reports[0] != shadow_reports[1]:
            raise ValueError("shadow camera depth or picking differs between presentation paths")
        phases += (OUTPUT_PHASES + LIGHT_SWITCH_PHASES + POINT_LIGHT_PHASES +
                   SPOT_LIGHT_PHASES + ENVIRONMENT_AREA_PHASES + shadow_phases)

    images = [
        compare_image(
            args.tier0 / f"usdview-first-frame-{phase}.png",
            args.gpu_copy / f"usdview-first-frame-{phase}.png",
        )
        for phase in phases
    ]
    evidence = {
        "schema": "merlin-hydra-presentation-comparison/v1",
        "thresholds": {
            "maximum_changed_pixel_fraction": MAX_CHANGED_PIXEL_FRACTION,
            "maximum_mean_channel_error": MAX_MEAN_CHANNEL_ERROR,
        },
        "images": images,
        "click_picking": [
            json.loads((directory / "usdview-first-frame-click-picking.json").read_text(
                encoding="utf-8"))
            for directory in (() if forward_only else (args.tier0, args.gpu_copy))
        ],
        "forward_lighting": forward_reports if args.forward_lighting_only else [],
        "directional_shadow": shadow_reports,
        "forward_motion": forward_reports if args.forward_motion_only else [],
        "forward_navigation": forward_reports if args.forward_navigation_only else [],
        "forward_scene": forward_reports if args.forward_scene_only else [],
        "forward_normals": forward_reports if args.forward_normals_only else [],
        "forward_chess": forward_reports if args.forward_chess_only else [],
        "summary": {
            "maximum_changed_pixel_fraction": max(
                image["changed_pixel_fraction"] for image in images
            ),
            "maximum_mean_channel_error": max(
                image["mean_channel_error"] for image in images
            ),
        },
        "performance": performance_evidence(
            load_baseline(args.tier0), load_baseline(args.gpu_copy)
        ),
    }
    args.output.write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
