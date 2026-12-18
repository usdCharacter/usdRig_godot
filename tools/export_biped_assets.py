#!/usr/bin/env python3
"""Export usdRig's biped body mesh as a .rigexec presentation for Godot.

Reads examples/biped/Biped.usda (the baked biped), takes its Catmull-Clark
body mesh, and writes one presentation mesh per material subset. Every mesh
reads the rig's evaluated body points through OpenSubdiv limit stencils at
the control vertices (position and both derivatives), so Godot shows the
skinned limit surface the rig deforms. Materials are the subsets' authored
UsdPreviewSurface colours on a 1x1 white texture; the body has no UVs.

    python tools/export_biped_assets.py <usdRig checkout> <out.rexp>
    rigExecBake <usdRig>/examples/biped/Biped.usda --presentation <out.rexp> -o biped.rigexec

USD, OpenSubdiv and numpy are build-only; Godot reads only the .rigexec.
"""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import zlib

import numpy as np

PLUGIN = Path(__file__).resolve().parents[1]
USD = Path(os.environ.get("USD_INSTALL_DIR", PLUGIN.parent / "usd-install"))
sys.path.insert(0, str(PLUGIN / "tools/generated"))
sys.path.insert(0, str(PLUGIN / "tools/thirdparty/flatbuffers/python"))
import flatbuffers
from rigExec.fb import (Presentation, PresentationColor, PresentationControl,
                        PresentationMaterial, PresentationMesh, PresentationUnit,
                        PresentationWrap)

# Public controls: the body controls a game or a brain drives, by the bake's
# input names. A presentation asset takes set_control(), not set_input().
CONTROLS = "/Biped/Rig/Main/Shot/Aux/Controls"
CHEST_TOP = CONTROLS + "/M_Body/M_Torso/M_Chest/M_ChestTop"
CONTROL_PRIMS = {
    "Main": ("/Biped/Rig/Main", "ry"),
    "M_Body": (CONTROLS + "/M_Body", "tx ty tz rx ry rz"),
    "M_Chest": (CONTROLS + "/M_Body/M_Torso/M_Chest", "rx ry rz"),
    "M_Head": (CHEST_TOP + "/M_Neck/M_Head", "rx ry rz"),
    "L_LegIK": (CONTROLS + "/L_LegIK", "tx ty tz rx ry rz"),
    "R_LegIK": (CONTROLS + "/R_LegIK", "tx ty tz rx ry rz"),
}
for side in "LR":
    arm = f"{CHEST_TOP}/{side}_Shldr/{side}_UpArmSwing/{side}_UpArm"
    CONTROL_PRIMS[f"{side}_UpArm"] = (arm, "rx ry rz")
    CONTROL_PRIMS[f"{side}_LoArm"] = (f"{arm}/{side}_LoArm", "rx ry rz")
    CONTROL_PRIMS[f"{side}_Hand"] = (f"{arm}/{side}_LoArm/{side}_Hand", "rx ry rz")
from pxr import Usd, UsdGeom, UsdShade


def white_png():
    """A 1x1 white RGB PNG: the presentation's texture slot, tinted by the
    material's diffuse scale."""
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))
    header = struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(b"\x00\xff\xff\xff")) + chunk(b"IEND", b""))


def limit_stencils(points, counts, indices, work):
    tool = PLUGIN / "tools" / ("biped_limit.exe" if os.name == "nt" else "biped_limit")
    source = PLUGIN / "tools/biped_limit.cpp"
    if not tool.exists() or tool.stat().st_mtime < source.stat().st_mtime:
        subprocess.run(["c++", "-std=c++17", "-O2", str(source), "-I" + str(USD / "include"),
                        "-L" + str(USD / "lib"), "-losdCPU", "-o", str(tool)], check=True)
    mesh_txt = work / "biped_body.control_mesh.txt"
    with mesh_txt.open("w") as stream:
        stream.write(f"{len(points)} {len(counts)}\n")
        stream.write(" ".join(map(str, counts)) + "\n")
        stream.write(" ".join(map(str, indices)) + "\n")
    out = work / "biped_body.stencils.bin"
    env = dict(os.environ, LD_LIBRARY_PATH=str(USD / "lib"))
    subprocess.run([str(tool), str(mesh_txt), str(out)], check=True, env=env)
    data = out.read_bytes()
    n_off, n_idx, n_w = struct.unpack_from("<III", data, 0)
    at = 12
    offsets = np.frombuffer(data, np.uint32, n_off, at); at += 4 * n_off
    idx = np.frombuffer(data, np.uint32, n_idx, at); at += 4 * n_idx
    weights = np.frombuffer(data, np.float32, n_w, at)
    assert len(offsets) == 3 * len(points) + 1
    return offsets, idx, weights


def main():
    rig, target = Path(sys.argv[1]), Path(sys.argv[2])
    stage_path = rig / "examples/biped/Biped.usda"
    stage = Usd.Stage.Open(str(stage_path))
    mesh = UsdGeom.Mesh(stage.GetPrimAtPath("/Biped/Geom/body_geo"))
    assert mesh.GetSubdivisionSchemeAttr().Get() == "catmullClark"
    assert mesh.GetOrientationAttr().Get() == "rightHanded"
    points = mesh.GetPointsAttr().Get()
    counts = list(mesh.GetFaceVertexCountsAttr().Get())
    indices = list(mesh.GetFaceVertexIndicesAttr().Get())
    assert set(counts) == {4}, "the body is all quads"
    assert not mesh.GetCreaseIndicesAttr().Get() and not mesh.GetCornerIndicesAttr().Get()
    work = target.parent
    work.mkdir(parents=True, exist_ok=True)
    offsets, stencil_idx, stencil_w = limit_stencils(points, counts, indices, work)

    png = white_png()
    builder = flatbuffers.Builder(0)
    mesh_tables, manifest_subsets = [], []
    subsets = UsdGeom.Subset.GetAllGeomSubsets(mesh)
    covered = set()
    for subset in subsets:
        faces = list(subset.GetIndicesAttr().Get())
        covered.update(faces)
        material, _ = UsdShade.MaterialBindingAPI(subset.GetPrim()).ComputeBoundMaterial()
        surface, _, _ = material.ComputeSurfaceSource()
        assert surface.GetIdAttr().Get() == "UsdPreviewSurface"
        value = lambda name, default: surface.GetInput(name).Get() if surface.GetInput(name) else default
        diffuse = value("diffuseColor", (0.18, 0.18, 0.18))
        emission = value("emissiveColor", (0, 0, 0))
        render_vertices = []
        for f in faces:
            q = indices[4 * f:4 * f + 4]
            # Godot front faces are clockwise; USD's right-handed are not.
            render_vertices += [q[0], q[2], q[1], q[0], q[3], q[2]]
        # Each mesh carries the stencils of its own vertices only.
        used = sorted(set(render_vertices))
        remap = {v: i for i, v in enumerate(used)}
        render_vertices = [remap[v] for v in render_vertices]
        sub_off, sub_idx, sub_w = [0], [], []
        for v in used:
            for g in range(3):
                a, b = offsets[3 * v + g], offsets[3 * v + g + 1]
                sub_idx.append(stencil_idx[a:b]); sub_w.append(stencil_w[a:b])
                sub_off.append(sub_off[-1] + int(b - a))
        sub_off = np.asarray(sub_off, np.uint32)
        sub_idx = np.concatenate(sub_idx)
        sub_w = np.concatenate(sub_w).astype(np.float32)
        uvs = np.zeros(2 * len(render_vertices), np.float32)
        model = builder.CreateString("UsdPreviewSurface")
        texture = builder.CreateByteVector(png)
        PresentationMaterial.PresentationMaterialStart(builder)
        PresentationMaterial.PresentationMaterialAddModel(builder, model)
        PresentationMaterial.PresentationMaterialAddTexturePng(builder, texture)
        PresentationMaterial.PresentationMaterialAddDiffuseScale(
            builder, PresentationColor.CreatePresentationColor(builder, *diffuse))
        PresentationMaterial.PresentationMaterialAddEmissionScale(
            builder, PresentationColor.CreatePresentationColor(builder, *emission))
        PresentationMaterial.PresentationMaterialAddRoughness(builder, float(value("roughness", 0.5)))
        PresentationMaterial.PresentationMaterialAddMetallic(builder, float(value("metallic", 0.0)))
        PresentationMaterial.PresentationMaterialAddSpecular(builder, 0.5)
        PresentationMaterial.PresentationMaterialAddWrapS(builder, PresentationWrap.PresentationWrap.Repeat)
        PresentationMaterial.PresentationMaterialAddWrapT(builder, PresentationWrap.PresentationWrap.Clamp)
        material_table = PresentationMaterial.PresentationMaterialEnd(builder)
        path = builder.CreateString(str(subset.GetPath()))
        points_path = builder.CreateString(str(mesh.GetPointsAttr().GetPath()))
        off_v = builder.CreateNumpyVector(sub_off)
        narrow = len(points) <= 65535
        idx_v = builder.CreateNumpyVector(sub_idx.astype(np.uint16 if narrow else np.uint32))
        w_v = builder.CreateNumpyVector(sub_w)
        vert_v = builder.CreateNumpyVector(np.asarray(render_vertices, np.uint32))
        uv_v = builder.CreateNumpyVector(uvs)
        PresentationMesh.PresentationMeshStart(builder)
        PresentationMesh.PresentationMeshAddPath(builder, path)
        PresentationMesh.PresentationMeshAddPointsPath(builder, points_path)
        PresentationMesh.PresentationMeshAddSourcePointCount(builder, len(points))
        PresentationMesh.PresentationMeshAddStencilOffsets(builder, off_v)
        if narrow:
            PresentationMesh.PresentationMeshAddStencilIndices16(builder, idx_v)
        else:
            PresentationMesh.PresentationMeshAddStencilIndices32(builder, idx_v)
        PresentationMesh.PresentationMeshAddStencilWeights(builder, w_v)
        PresentationMesh.PresentationMeshAddVertexIndices(builder, vert_v)
        PresentationMesh.PresentationMeshAddUvs(builder, uv_v)
        PresentationMesh.PresentationMeshAddMaterial(builder, material_table)
        mesh_tables.append(PresentationMesh.PresentationMeshEnd(builder))
        manifest_subsets.append(dict(subset=subset.GetPrim().GetName(), faces=len(faces),
                                     material=str(material.GetPath())))
    assert covered == set(range(len(counts))), "every face belongs to one subset"
    control_tables = []
    for public, (prim, channels) in CONTROL_PRIMS.items():
        for channel in channels.split():
            name = builder.CreateString(f"{public}.{channel}")
            inp = builder.CreateString(f"{prim}.avars:{channel}")
            PresentationControl.PresentationControlStart(builder)
            PresentationControl.PresentationControlAddName(builder, name)
            PresentationControl.PresentationControlAddInput(builder, inp)
            PresentationControl.PresentationControlAddUnit(
                builder, PresentationUnit.PresentationUnit.Degrees if channel[0] == "r"
                else PresentationUnit.PresentationUnit.AssetUnits)
            control_tables.append(PresentationControl.PresentationControlEnd(builder))
    Presentation.PresentationStartControlsVector(builder, len(control_tables))
    for table in reversed(control_tables):
        builder.PrependUOffsetTRelative(table)
    controls = builder.EndVector()
    Presentation.PresentationStartMeshesVector(builder, len(mesh_tables))
    for table in reversed(mesh_tables):
        builder.PrependUOffsetTRelative(table)
    meshes = builder.EndVector()
    manifest = dict(source="usdRig/examples/biped/Biped.usda", prim=str(mesh.GetPath()),
                    points=len(points), faces=len(counts), subsets=manifest_subsets,
                    subdivision="OpenSubdiv Catmull-Clark limit stencils at control vertices")
    source = builder.CreateString(json.dumps(manifest, separators=(",", ":")))
    Presentation.PresentationStart(builder)
    Presentation.PresentationAddVersion(builder, 1)
    Presentation.PresentationAddControls(builder, controls)
    Presentation.PresentationAddMeshes(builder, meshes)
    Presentation.PresentationAddSourceJson(builder, source)
    builder.Finish(Presentation.PresentationEnd(builder), file_identifier=b"REXP")
    data = bytes(builder.Output())
    check = Presentation.Presentation.GetRootAs(data, 0)
    assert check.MeshesLength() == len(mesh_tables)
    target.write_bytes(data)
    print(f"Wrote {target} ({len(data):,} bytes): {len(mesh_tables)} meshes over "
          f"{len(points)} points, {len(stencil_w):,} stencil weights")


if __name__ == "__main__":
    main()
