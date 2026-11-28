"""Reads and writes MU Online BMD models of version 10 (unencrypted), as BMD::Open2 (ZzzBMD.cpp) reads them.

The structs are laid out as MSVC packs them: Vertex_t 16 bytes, Normal_t 20, TexCoord_t 8, Triangle_t2 64.
Bone matrices follow ZzzMathLib.cpp: 3x4 rows, a bone's matrix is its parent's times its own key.
"""
import math
import struct
from dataclasses import dataclass, field


@dataclass
class Mesh:
    vertices: list  # (node, (x, y, z)) in the space of the bone
    normals: list  # (node, (x, y, z), bind_vertex)
    texcoords: list  # (u, v)
    triangles: list  # ((v0, v1, v2), (n0, n1, n2), (t0, t1, t2))
    texture_index: int
    texture_name: str


@dataclass
class Action:
    keys: int
    lock_positions: bool
    positions: list = field(default_factory=list)


@dataclass
class Bone:
    dummy: bool
    name: str = ""
    parent: int = -1
    keys: list = field(default_factory=list)  # per action: [(position, rotation)] per key


@dataclass
class Model:
    name: str
    meshes: list
    actions: list
    bones: list


def _cstr(raw):
    return raw.split(b"\0", 1)[0].decode("latin-1")


def _name32(text):
    raw = text.encode("latin-1")[:31]
    return raw + b"\0" * (32 - len(raw))


def read(path):
    data = open(path, "rb").read()
    if data[:3] != b"BMD" or data[3] != 10:
        raise ValueError(f"{path}: only unencrypted BMD version 10 is supported (version {data[3]})")
    p = 4
    name = _cstr(data[p:p + 32])
    p += 32
    num_meshes, num_bones, num_actions = struct.unpack_from("<hhh", data, p)
    p += 6
    meshes = []
    for _ in range(num_meshes):
        nv, nn, nt, ntri, tex = struct.unpack_from("<hhhhh", data, p)
        p += 10
        vertices = []
        for _ in range(nv):
            node, x, y, z = struct.unpack_from("<h2xfff", data, p)
            p += 16
            vertices.append((node, (x, y, z)))
        normals = []
        for _ in range(nn):
            node, x, y, z, bind = struct.unpack_from("<h2xfffh2x", data, p)
            p += 20
            normals.append((node, (x, y, z), bind))
        texcoords = []
        for _ in range(nt):
            texcoords.append(struct.unpack_from("<ff", data, p))
            p += 8
        triangles = []
        for _ in range(ntri):
            fields = struct.unpack_from("<bx4h4h4h", data, p)
            p += 64
            polygon = fields[0]
            triangles.append((fields[1:1 + polygon], fields[5:5 + polygon], fields[9:9 + polygon]))
        tex_name = _cstr(data[p:p + 32])
        p += 32
        meshes.append(Mesh(vertices, normals, texcoords, triangles, tex, tex_name))
    actions = []
    for _ in range(num_actions):
        keys, lock = struct.unpack_from("<h?", data, p)
        p += 3
        positions = []
        if lock and keys > 0:
            for _ in range(keys):
                positions.append(struct.unpack_from("<fff", data, p))
                p += 12
        actions.append(Action(keys, lock, positions))
    bones = []
    for _ in range(num_bones):
        dummy = data[p] != 0
        p += 1
        if dummy:
            bones.append(Bone(True))
            continue
        bname = _cstr(data[p:p + 32])
        p += 32
        (parent,) = struct.unpack_from("<h", data, p)
        p += 2
        per_action = []
        for a in actions:
            pos = [struct.unpack_from("<fff", data, p + 12 * k) for k in range(a.keys)]
            p += 12 * a.keys
            rot = [struct.unpack_from("<fff", data, p + 12 * k) for k in range(a.keys)]
            p += 12 * a.keys
            per_action.append(list(zip(pos, rot)))
        bones.append(Bone(False, bname, parent, per_action))
    return Model(name, meshes, actions, bones)


def write(path, model):
    out = bytearray(b"BMD\x0a")
    out += _name32(model.name)
    out += struct.pack("<hhh", len(model.meshes), len(model.bones), len(model.actions))
    for m in model.meshes:
        out += struct.pack("<hhhhh", len(m.vertices), len(m.normals), len(m.texcoords), len(m.triangles), m.texture_index)
        for node, (x, y, z) in m.vertices:
            out += struct.pack("<h2xfff", node, x, y, z)
        for node, (x, y, z), bind in m.normals:
            out += struct.pack("<h2xfffh2x", node, x, y, z, bind)
        for u, v in m.texcoords:
            out += struct.pack("<ff", u, v)
        for vi, ni, ti in m.triangles:
            def pad(t):
                return list(t) + [0] * (4 - len(t))
            out += struct.pack("<bx4h4h4h", len(vi), *pad(vi), *pad(ni), *pad(ti))
            out += b"\0" * (64 - 26)
        out += _name32(m.texture_name)
    for a in model.actions:
        out += struct.pack("<h?", a.keys, a.lock_positions)
        if a.lock_positions and a.keys > 0:
            for x, y, z in a.positions:
                out += struct.pack("<fff", x, y, z)
    for b in model.bones:
        out += struct.pack("<?", b.dummy)
        if b.dummy:
            continue
        out += _name32(b.name)
        out += struct.pack("<h", b.parent)
        for keys in b.keys:
            for pos, _ in keys:
                out += struct.pack("<fff", *pos)
            for _, rot in keys:
                out += struct.pack("<fff", *rot)
    with open(path, "wb") as f:
        f.write(bytes(out))


def angle_quaternion(angles):
    sy, cy = math.sin(angles[2] * 0.5), math.cos(angles[2] * 0.5)
    sp, cp = math.sin(angles[1] * 0.5), math.cos(angles[1] * 0.5)
    sr, cr = math.sin(angles[0] * 0.5), math.cos(angles[0] * 0.5)
    return (sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy)


def quaternion_matrix(q, position):
    x, y, z, w = q
    return [
        [1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * w * z, 2 * x * z + 2 * w * y, position[0]],
        [2 * x * y + 2 * w * z, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * w * x, position[1]],
        [2 * x * z - 2 * w * y, 2 * y * z + 2 * w * x, 1 - 2 * x * x - 2 * y * y, position[2]],
    ]


def concat(a, b):
    r = [[0.0] * 4 for _ in range(3)]
    for i in range(3):
        for j in range(4):
            r[i][j] = sum(a[i][k] * b[k][j] for k in range(3)) + (a[i][3] if j == 3 else 0.0)
    return r


def identity():
    return [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]]


def pose(model, action=0, key=0):
    """The bone matrices, in model space, of a key of an action."""
    mats = []
    for b in model.bones:
        if b.dummy:
            mats.append(identity())
            continue
        pos, rot = b.keys[action][key]
        local = quaternion_matrix(angle_quaternion(rot), pos)
        mats.append(concat(mats[b.parent], local) if b.parent >= 0 else local)
    return mats


def origin(m):
    return (m[0][3], m[1][3], m[2][3])


def transform(m, v):
    return tuple(m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + m[i][3] for i in range(3))


def inverse_transform(m, v):
    d = (v[0] - m[0][3], v[1] - m[1][3], v[2] - m[2][3])
    return tuple(m[0][i] * d[0] + m[1][i] * d[1] + m[2][i] * d[2] for i in range(3))


def inverse_rotate(m, v):
    return tuple(m[0][i] * v[0] + m[1][i] * v[1] + m[2][i] * v[2] for i in range(3))
