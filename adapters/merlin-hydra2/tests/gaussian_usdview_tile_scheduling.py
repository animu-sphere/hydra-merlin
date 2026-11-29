"""Verify the installed Metal tile selector and compare paired viewport images."""

import hashlib
import json
import math
import os
from pathlib import Path

from pxr import Vt
from pxr.Usdviewq.qt import QtWidgets


def testUsdviewInputFunction(controller):
    view = controller._stageView
    settings = controller._dataModel.viewSettings
    settings.showBBoxes = settings.showHUD = settings.showAxis = False
    controller._dataModel.selection.clearPrims()
    extent = (int(os.environ["MERLIN_GAUSSIAN_BENCHMARK_WIDTH"]),
              int(os.environ["MERLIN_GAUSSIAN_BENCHMARK_HEIGHT"]))
    view.SetPhysicalWindowSize(*extent)
    frames = int(os.environ["MERLIN_GAUSSIAN_BENCHMARK_FRAMES"])
    assert frames >= 2
    pair_capacity = int(os.environ["MERLIN_GAUSSIAN_BENCHMARK_TILE_PAIR_CAPACITY"])
    expected_schedule = os.environ["MERLIN_GAUSSIAN_EXPECT_TILE_SCHEDULE"]
    phase_key = "MERLIN_HYDRA2_REGRESSION_PHASE"
    log = Path(os.environ["MERLIN_HYDRA2_REGRESSION_LOG"])
    schedule_key = "merlin:gpuDrivenGaussian:highResolutionTiles"
    bounds_key = "merlin:gpuDrivenGaussian:adaptiveBounds"
    camera = settings.freeCamera
    assert camera is not None, "comparison requires a framed free camera"
    theta, phi = camera.rotTheta, camera.rotPhi
    view.SetRendererSetting("merlin:gpuDrivenGaussian:mode", "require")
    view.SetRendererSetting("merlin:gpuDrivenGaussian:tiled", True)
    view.SetRendererSetting("merlin:gpuDrivenGaussian:tilePairCapacity", Vt.UInt(pair_capacity))
    assert view.GetRendererSetting(schedule_key) is False

    def capture(opt_in, adaptive, frame):
        bounds = "adaptive" if adaptive else "exact"
        policy = "opt-in" if opt_in else "default"
        os.environ[phase_key] = "unmeasured"
        view.SetRendererSetting(schedule_key, opt_in)
        view.SetRendererSetting(bounds_key, adaptive)
        assert view.GetRendererSetting(schedule_key) is opt_in
        phase = f"camera-motion-{policy}-{bounds}-{frame}"
        start = log.stat().st_size if log.exists() else 0
        os.environ[phase_key] = phase
        try:
            for _ in range(5):
                view.SetForceRefresh(True)
                view.updateGL()
                QtWidgets.QApplication.processEvents()
                with log.open(encoding="utf-8") as stream:
                    stream.seek(start)
                    events = [dict(field.split("=", 1) for field in line.split())
                              for line in stream if f"phase={phase} " in line]
                if events:
                    break
            assert events, f"usdview did not draw {phase}"
            assert len(events) == 1, f"usdview redrew {phase}"
        finally:
            os.environ[phase_key] = "capture"
        event = events[0]
        schedule = expected_schedule if opt_in else "flat"
        assert event["gaussian_gpu_tile_schedule"] == schedule, event
        assert event["gaussian_gpu_tile_overflow_reason"] == "none", event
        assert event["gaussian_gpu_tile_raster_frame_count"] == "1", event
        assert event["gaussian_gpu_raster_instance_count"] == "0", event
        assert int(event["gaussian_adaptive_tile_bounds"]) == adaptive, event
        assert (int(event["gaussian_gpu_tile_child_pair_count"]) > 0) == (
            schedule == "direct-child-lists"), event
        candidates = int(event["gaussian_candidate_count"])
        expected_capacity = ((pair_capacity + 255) // 256 * 256 if pair_capacity
                             else max(65536, (candidates + 255) // 256 * 2048))
        assert int(event["gaussian_gpu_tile_pair_capacity"]) == expected_capacity, event
        assert (int(event["width"]), int(event["height"])) == extent, event
        assert event["hgi_metal_transfer_mode"] == "gpu-copy", event
        assert event["cpu_readback_aov_count"] == event["hgi_metal_cpu_download_count"] == "0", event
        image = controller.GrabViewportShot()
        assert (image.width(), image.height()) == extent
        rgba = image.convertToFormat(image.Format.Format_RGBA8888)
        return hashlib.sha256(rgba.constBits()).hexdigest()

    comparisons = []
    for frame in range(frames):
        progress = 2.0 * frame / (frames - 1) - 1.0
        camera.rotTheta = theta + 15.0 * progress
        camera.rotPhi = phi + 5.0 * math.sin(math.pi * progress / 2.0)
        for adaptive in (False, True):
            flat, opt_in = (capture(enabled, adaptive, frame) for enabled in (False, True))
            assert flat == opt_in, (frame, adaptive, flat, opt_in)
            comparisons.append({"frame": frame, "adaptive": adaptive, "rgba_sha256": flat})
    assert len({row["rgba_sha256"] for row in comparisons if not row["adaptive"]}) == frames
    (log.parent / "gaussian-tile-scheduling.json").write_text(json.dumps({
        "extent": extent, "requested_pair_capacity": pair_capacity,
        "selected_with_opt_in": expected_schedule, "images": comparisons,
    }, indent=2) + "\n", encoding="utf-8")
