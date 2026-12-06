"""Verify USD material bindings produced from MaterialX Looks."""

from pathlib import Path
import sys
import tempfile
import xml.etree.ElementTree as ET

from pxr import Sdf, Usd, UsdGeom, UsdShade


def compose(document, look, meshes):
    stage = Usd.Stage.CreateInMemory()
    model = stage.DefinePrim("/Model")
    assert model.GetReferences().AddReference(str(document), "/ModelRoot"), document
    variants = model.GetVariantSet("LookVariant")
    assert look in variants.GetVariantNames(), (document, variants.GetVariantNames())
    assert variants.SetVariantSelection(look)
    for mesh in (*meshes, "Unassigned"):
        UsdGeom.Mesh.Define(stage, model.GetPath().AppendChild(mesh))
    return stage


def bound(stage, mesh):
    return UsdShade.MaterialBindingAPI(stage.GetPrimAtPath(f"/Model/{mesh}")).ComputeBoundMaterial()


def check_bindings(document, look, expected):
    stage = compose(document, look, expected)
    for mesh, (assignment, terminal) in expected.items():
        material, relationship = bound(stage, mesh)
        assert material and material.GetPath() == Sdf.Path(f"/Model/Materials/{assignment}"), (mesh, material)
        assert relationship.GetName() == f"material:binding:collection:{assignment}", (mesh, relationship)
        shader, _, _ = material.ComputeSurfaceSource("mtlx")
        assert shader and shader.GetPrim().GetName() == terminal, (mesh, shader)
        assert shader.GetIdAttr().Get() == "ND_standard_surface_surfaceshader", (mesh, shader)
    assert not bound(stage, "Unassigned")[0], document
    return stage


def check_examples(examples_dir):
    cases = (
        ("look_wood_tiled", "Wood_Look", {"Preview_Mesh": ("preview", "SR_wood1"),
                                         "Calibration_Mesh": ("calibration", "SR_Greysphere_Calibration")}),
        ("look_brass_tiled", "Brass_Look", {"Preview_Mesh": ("preview", "SR_brass1"),
                                             "Calibration_Mesh": ("calibration", "SR_Greysphere_Calibration")}),
        ("chess_set", "L_ChessSet", {"Chessboard": ("Chessboard", "Chessboard"),
                                      "Bishop_B": ("Bishop_B", "Bishop_B"),
                                      "King_W": ("King_W", "King_W")}),
    )
    ET.register_namespace("xi", "http://www.w3.org/2001/XInclude")
    with tempfile.TemporaryDirectory() as directory:
        for name, look_name, expected in cases:
            original = examples_dir / f"standard_surface_{name}.mtlx"
            stage = compose(original, look_name, expected)
            authored = {}
            for mesh in (*expected, "Unassigned"):
                material, _ = bound(stage, mesh)
                authored[mesh] = str(material.GetPath()) if material else None
            print(f"{original.name} authored bindings: {authored}", flush=True)

            # OpenUSD 26.08 needs explicit collections to preserve these mesh
            # selectors when the MaterialX Look composes onto a model prim.
            tree = ET.parse(original)
            root = tree.getroot()
            for include in root.findall("{http://www.w3.org/2001/XInclude}include"):
                include.set("href", (original.parent / include.attrib["href"]).as_posix())
            look = root.find(f"look[@name='{look_name}']")
            assert look is not None
            for assignment in look.findall("materialassign"):
                mesh = assignment.attrib.pop("geom")
                assert Sdf.Path.IsValidIdentifier(mesh), mesh
                collection = assignment.attrib["name"] + "_geometry"
                root.insert(list(root).index(look),
                            ET.Element("collection", name=collection, includegeom=f"/{mesh}"))
                assignment.set("collection", collection)
            normalized = Path(directory) / original.name
            tree.write(normalized, encoding="utf-8", xml_declaration=True)
            check_bindings(normalized, look_name, expected)
            print(f"{original.name} collection bindings verified", flush=True)


def main():
    if not Sdf.FileFormat.FindByExtension("mtlx"):
        print("OpenUSD usdMtlx file-format plugin is unavailable")
        return 77
    fixture = Path(sys.argv[1]).resolve()
    stage = check_bindings(fixture, "Wood_Look", {"Preview_Mesh": ("preview", "wood_surface"),
                                                  "Calibration_Mesh": ("calibration", "calibration_surface")})
    for mesh, graph, asset in (("Preview_Mesh", "NG_wood", "wood/albedo.png"),
                               ("Calibration_Mesh", "NG_calibration", "calibration/patch.png")):
        material, _ = bound(stage, mesh)
        albedo = UsdShade.Shader.Get(stage, material.GetPath().AppendPath(f"{graph}/albedo")).GetInput("file")
        assert albedo.Get().path == asset, (mesh, albedo.Get())
        assert albedo.GetAttr().GetColorSpace() == "srgb_texture", mesh
    if len(sys.argv) > 2:
        check_examples(Path(sys.argv[2]).resolve())
    return 0


if __name__ == "__main__":
    sys.exit(main())
