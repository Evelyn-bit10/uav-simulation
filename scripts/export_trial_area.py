#!/usr/bin/env python3
"""从 reconstructed.zip 的 PLY 瓦片按 ENU 选区导出带法线的 OBJ（Gazebo 碰撞网格）。

用法:
    python export_trial_area.py --emin 22 --emax 62 --nmin -49.3 --nmax -9.3 \
        --out D:/UAV_simulation/trial_area_world/flight_zone_big.obj

坐标保持原场景 ENU 米制（x=东, y=北, z=上），与 flight_zone_enu_m.obj 一致。
"""

import argparse
import zipfile

import numpy as np

ZIP = r"D:\UEWork\PX4Handoff\DianCiSium\SourceScenes\Presets\reconstructed.zip"


def read_ply(data):
    mark = data.index(b"end_header")
    nl = data.index(b"\n", mark) + 1
    header = data[:nl].decode("ascii", "replace")
    nv = nf = 0
    for line in header.splitlines():
        if line.startswith("element vertex"):
            nv = int(line.split()[-1])
        elif line.startswith("element face"):
            nf = int(line.split()[-1])
    vd = np.dtype([("x", "<f4"), ("y", "<f4"), ("z", "<f4"),
                   ("nx", "<f4"), ("ny", "<f4"), ("nz", "<f4")])
    verts = np.frombuffer(data, dtype=vd, count=nv, offset=nl)
    off = nl + nv * vd.itemsize
    rest = len(data) - off
    if rest != nf * 13:
        raise ValueError(f"unexpected PLY face layout: rest={rest} nf={nf}")
    fd = np.dtype([("n", "u1"), ("a", "<i4"), ("b", "<i4"), ("c", "<i4")])
    faces = np.frombuffer(data, dtype=fd, count=nf, offset=off)
    tri = np.stack([faces["a"], faces["b"], faces["c"]], 1).astype(np.int64)
    return verts, tri


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--zip", default=ZIP)
    ap.add_argument("--emin", type=float, default=22.0)
    ap.add_argument("--emax", type=float, default=62.0)
    ap.add_argument("--nmin", type=float, default=-49.3)
    ap.add_argument("--nmax", type=float, default=-9.3)
    ap.add_argument("--zmin", type=float, default=-30.0)
    ap.add_argument("--zmax", type=float, default=30.0)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    zf = zipfile.ZipFile(args.zip)
    names = sorted(n for n in zf.namelist() if n.endswith(".ply"))
    print("ply files:", len(names))

    v_out, vn_out, f_out = [], [], []
    base = 0
    for name in names:
        data = zf.read(name)
        try:
            verts, tri = read_ply(data)
        except ValueError as err:
            print(f"skip {name}: {err}")
            continue
        xyz = np.stack([verts["x"], verts["y"], verts["z"]], 1)
        nrm = np.stack([verts["nx"], verts["ny"], verts["nz"]], 1)

        pts = xyz[tri]  # (nf, 3, 3)
        tmin = pts.min(1)
        tmax = pts.max(1)
        keep = ((tmin[:, 0] <= args.emax) & (tmax[:, 0] >= args.emin)
                & (tmin[:, 1] <= args.nmax) & (tmax[:, 1] >= args.nmin)
                & (tmin[:, 2] <= args.zmax) & (tmax[:, 2] >= args.zmin))
        if not keep.any():
            continue
        tri = tri[keep]
        used = np.unique(tri)
        remap = -np.ones(len(verts), dtype=np.int64)
        remap[used] = np.arange(len(used)) + base
        v_out.append(xyz[used])
        vn_out.append(nrm[used])
        f_out.append(remap[tri])
        base += len(used)
        print(f"{name}: kept {int(keep.sum())}/{len(tri)} faces, {len(used)} verts")

    if not v_out:
        raise SystemExit("no triangles in selection")

    V = np.concatenate(v_out)
    VN = np.concatenate(vn_out)
    F = np.concatenate(f_out)
    print("TOTAL verts", len(V), "faces", len(F))
    print("bbox min", V.min(0), "max", V.max(0))

    with open(args.out, "w", encoding="ascii", newline="\n") as f:
        f.write("# trial area mesh exported from reconstructed.zip\n")
        f.write(f"# selection E[{args.emin},{args.emax}] N[{args.nmin},{args.nmax}] Z[{args.zmin},{args.zmax}]\n")
        for p in V:
            f.write(f"v {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}\n")
        for n in VN:
            f.write(f"vn {n[0]:.5f} {n[1]:.5f} {n[2]:.5f}\n")
        for t in F:
            a, b, c = t + 1
            f.write(f"f {a}//{a} {b}//{b} {c}//{c}\n")
    print("wrote", args.out)


if __name__ == "__main__":
    main()
