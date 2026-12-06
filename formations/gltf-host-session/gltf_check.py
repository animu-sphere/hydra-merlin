from pxr import UsdGeom


def testUsdviewInputFunction(appController):
    model = appController._dataModel
    stage = model.stage
    assert stage.GetRootLayer().GetFileFormat().formatId == "gltf"
    assert str(stage.GetDefaultPrim().GetPath()) == "/Root"
    meshes = [UsdGeom.Mesh(prim) for prim in stage.Traverse() if prim.IsA(UsdGeom.Mesh)]
    assert len(meshes) == 1, "Expected one imported mesh"
    mesh = meshes[0]
    assert len(mesh.GetPointsAttr().Get()) == 3
    assert list(mesh.GetFaceVertexCountsAttr().Get()) == [3]
    assert list(mesh.GetFaceVertexIndicesAttr().Get()) == [0, 1, 2]

    view = appController._stageView
    assert str(view.GetCurrentRendererId()) == "HdMerlinRendererPlugin"
    model.viewSettings.showBBoxes = False
    model.viewSettings.showHUD = False
    model.selection.clearPrims()
    view.SetForceRefresh(True)
    view.updateView()
    appController._takeShot("gltf-triangle.png", iterations=4, waitForConvergence=True)

    image = appController.GrabViewportShot()
    assert not image.isNull(), "usdview returned an empty viewport image"
    green_pixels = 0
    for y in range(0, image.height(), 2):
        for x in range(0, image.width(), 2):
            pixel = image.pixel(x, y)
            red = (pixel >> 16) & 255
            green = (pixel >> 8) & 255
            blue = pixel & 255
            green_pixels += green > max(red, blue) + 20
    assert green_pixels > 200, f"Expected a visible green triangle, got {green_pixels} samples"
    print(f"Merlin drew the glTF triangle ({green_pixels} green samples)")
