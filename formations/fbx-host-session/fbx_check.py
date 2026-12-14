from pxr import UsdGeom


def check_stage(stage):
    assert stage.GetRootLayer().GetFileFormat().formatId == "openstrata-fbx"
    assert str(stage.GetDefaultPrim().GetPath()) == "/Root"
    mesh = UsdGeom.Mesh.Get(stage, "/Root/Scene/Triangle/Geometry/Mesh")
    assert mesh, "Expected the imported FBX triangle mesh"
    assert len(mesh.GetPointsAttr().Get()) == 3
    assert list(mesh.GetFaceVertexCountsAttr().Get()) == [3]
    assert list(mesh.GetFaceVertexIndicesAttr().Get()) == [0, 1, 2]


def testUsdviewInputFunction(appController):
    model = appController._dataModel
    check_stage(model.stage)

    view = appController._stageView
    assert str(view.GetCurrentRendererId()) == "HdMerlinRendererPlugin"
    model.viewSettings.showBBoxes = False
    model.viewSettings.showHUD = False
    model.selection.clearPrims()
    view.SetForceRefresh(True)
    view.updateView()
    appController._processEvents(iterations=4, waitForConvergence=True)
    image = appController.GrabViewportShot()
    assert not image.isNull(), "usdview returned an empty viewport image"
    assert image.save("fbx-triangle.png", "PNG"), "Could not save the FBX viewport image"
    print("Merlin opened the FBX triangle in usdview")
