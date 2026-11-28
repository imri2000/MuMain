"""Builds the Ice Angel monster model on the skeleton and animations of the Dark Knight (Monster04.bmd).

Run inside Blender (it uses bpy for the textures, the preview scene and the renders):

    blender --background --python tools/MonsterModels/iceangel.py -- <client src/bin folder> <output folder>

It writes into the output folder:
    Monster/IceAngel.bmd          the model: the Dark Knight's bones and actions, the angel's meshes
    Monster/iceangel_body.OZJ     the texture of the body (white cloth, grey armour, skin, silver hair)
    Monster/iceangel_wing.OZJ     the texture of the wings (white feathers with grey shafts)
    iceangel.blend                the meshes in the reference pose, to look at or edit in Blender
    preview_*.png                 renders of the model in some poses of its actions

The body is built from parts that follow the bones: each vertex belongs to one bone (a BMD vertex has one),
so a part on a limb moves with that limb in every action. The rapier is not part of the model: the monster
holds the game's Rapier item (group 0, number 2) on the weapon bone, see Data/Monsters/Monsters.json.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmd  # noqa: E402

# The bones of Monster04.bmd that the parts hang on.
PELVIS, L_THIGH, L_CALF, L_FOOT, L_TOE = 2, 3, 4, 5, 6
R_THIGH, R_CALF, R_FOOT, R_TOE = 8, 9, 10, 11
SPINE, SPINE1, NECK, HEAD = 13, 14, 15, 16
R_CLAVICLE, R_UPPERARM, R_FOREARM, R_HAND, R_FINGER0 = 18, 19, 20, 21, 22
L_CLAVICLE, L_UPPERARM, L_FOREARM, L_HAND, L_FINGER0 = 28, 29, 30, 31, 32

# Regions of the body texture (u0, v0, u1, v1).
CLOTH = (0.0, 0.0, 0.5, 0.5)
ARMOUR = (0.5, 0.0, 1.0, 0.5)
SKIN = (0.0, 0.5, 0.25, 0.75)
HAIR = (0.25, 0.5, 0.5, 0.75)
DARK = (0.5, 0.5, 0.75, 0.75)
HALO = (0.75, 0.5, 1.0, 0.75)
FACE = (0.0, 0.75, 0.25, 1.0)
WING = (0.0, 0.0, 1.0, 1.0)

TEXTURE_SIZE = 256


# --- Vector helpers ---

def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    length = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / length, a[1] / length, a[2] / length)


def lerp(a, b, t):
    return add(a, mul(sub(b, a), t))


def combine(*terms):
    result = (0.0, 0.0, 0.0)
    for vector, scale in terms:
        result = add(result, mul(vector, scale))
    return result


def perpendicular(axis, hint):
    """A unit vector perpendicular to axis, as close to hint as possible."""
    p = sub(hint, mul(axis, dot(hint, axis)))
    if dot(p, p) < 1e-6:
        p = cross(axis, (1.0, 0.0, 0.0) if abs(axis[0]) < 0.9 else (0.0, 1.0, 0.0))
    return norm(p)


class Builder:
    """Collects the vertices (model space, reference pose) and triangles of one mesh."""

    def __init__(self, name, texture):
        self.name = name
        self.texture = texture
        self.positions = []
        self.normals = []
        self.uvs = []
        self.bones = []
        self.triangles = []

    def vertex(self, position, normal, uv, bone):
        self.positions.append(position)
        self.normals.append(norm(normal))
        self.uvs.append(uv)
        self.bones.append(bone)
        return len(self.positions) - 1

    def triangle(self, a, b, c):
        self.triangles.append((a, b, c))

    def quad(self, a, b, c, d):
        self.triangle(a, b, c)
        self.triangle(a, c, d)


def region_uv(region, u, v):
    return (region[0] + (region[2] - region[0]) * min(max(u, 0.0), 1.0),
            region[1] + (region[3] - region[1]) * min(max(v, 0.0), 1.0))


def surface(builder, rings, segments, point, bone, region, closed_u=True):
    """A grid surface: point(i, j) gives (position, normal) for ring i (0..rings) and segment j (0..segments).

    bone is a bone index or a function of the position that picks one.
    """
    first = len(builder.positions)
    columns = segments + 1
    for i in range(rings + 1):
        for j in range(columns):
            position, normal = point(i, j % segments if closed_u else j)
            chosen = bone(position) if callable(bone) else bone
            builder.vertex(position, normal, region_uv(region, j / segments, i / rings), chosen)
    for i in range(rings):
        for j in range(segments):
            a = first + i * columns + j
            b = a + 1
            c = a + columns + 1
            d = a + columns
            builder.quad(a, d, c, b)


def tube(builder, points, radii, side, bone, region, segments=10, flatten=1.0, cap_start=True, cap_end=True):
    """A tube along points with a radius per point; side gives the direction of the cross section's long axis."""
    count = len(points)
    frames = []
    for k in range(count):
        tangent = norm(sub(points[min(k + 1, count - 1)], points[max(k - 1, 0)]))
        x_axis = perpendicular(tangent, side)
        y_axis = cross(tangent, x_axis)
        frames.append((tangent, x_axis, y_axis))

    def point(i, j):
        angle = 2.0 * math.pi * j / segments
        _, x_axis, y_axis = frames[i]
        direction = combine((x_axis, math.cos(angle)), (y_axis, math.sin(angle) * flatten))
        normal = combine((x_axis, math.cos(angle) * flatten), (y_axis, math.sin(angle)))
        return add(points[i], mul(direction, radii[i])), normal

    surface(builder, count - 1, segments, point, bone, region)
    for k, sign in ((0, -1.0), (count - 1, 1.0)):
        if (k == 0 and not cap_start) or (k == count - 1 and not cap_end) or radii[k] <= 0.01:
            continue
        tangent = frames[k][0]
        chosen = bone(points[k]) if callable(bone) else bone
        centre = builder.vertex(add(points[k], mul(tangent, sign * radii[k] * 0.3)), mul(tangent, sign),
                                region_uv(region, 0.5, 0.5), chosen)
        ring_start = len(builder.positions)
        for j in range(segments):
            position, _ = point(k, j)
            builder.vertex(position, mul(tangent, sign), region_uv(region, 0.5 + 0.5 * math.cos(2 * math.pi * j / segments),
                                                                   0.5 + 0.5 * math.sin(2 * math.pi * j / segments)), chosen)
        for j in range(segments):
            a, b = ring_start + j, ring_start + (j + 1) % segments
            if sign > 0:
                builder.triangle(centre, b, a)
            else:
                builder.triangle(centre, a, b)


def ellipsoid(builder, centre, axes, radii, bone, region, rings=8, segments=12, v_range=(0.0, 1.0)):
    """An ellipsoid with the axes (x, y, z unit vectors) and radii; v_range cuts it from the top (0) to the bottom (1)."""
    x_axis, y_axis, z_axis = axes

    def point(i, j):
        polar = math.pi * (v_range[0] + (v_range[1] - v_range[0]) * i / rings)
        angle = 2.0 * math.pi * j / segments
        s, c = math.sin(polar), math.cos(polar)
        local = (s * math.cos(angle), s * math.sin(angle), c)
        position = add(centre, combine((x_axis, local[0] * radii[0]), (y_axis, local[1] * radii[1]), (z_axis, local[2] * radii[2])))
        normal = combine((x_axis, local[0] / radii[0]), (y_axis, local[1] / radii[1]), (z_axis, local[2] / radii[2]))
        return position, normal

    surface(builder, rings, segments, point, bone, region)


def torus(builder, centre, axes, major, minor, bone, region, segments=24, sides=6):
    x_axis, y_axis, z_axis = axes

    def point(i, j):
        around = 2.0 * math.pi * j / segments
        tube_angle = 2.0 * math.pi * i / sides
        ring = combine((x_axis, math.cos(around)), (y_axis, math.sin(around)))
        normal = combine((ring, math.cos(tube_angle)), (z_axis, math.sin(tube_angle)))
        return add(centre, add(mul(ring, major), mul(normal, minor))), normal

    surface(builder, sides, segments, point, bone, region)


def double_sided_quad(builder, corners, uvs, normal, bone):
    front = [builder.vertex(p, normal, uv, bone) for p, uv in zip(corners, uvs)]
    builder.quad(*front)
    back = [builder.vertex(p, mul(normal, -1.0), uv, bone) for p, uv in zip(corners, uvs)]
    builder.quad(back[0], back[3], back[2], back[1])


# --- The angel ---

class Skeleton:
    def __init__(self, model):
        self.model = model
        self.mats = bmd.pose(model)

    def at(self, bone):
        return bmd.origin(self.mats[bone])

    def axis(self, bone, index):
        m = self.mats[bone]
        return norm((m[0][index], m[1][index], m[2][index]))


def nearest_segment(segments):
    """A bone picker: the bone of the segment (a, b, bone) nearest to a position."""

    def pick(position):
        best, best_distance = segments[0][2], float("inf")
        for a, b, bone in segments:
            ab = sub(b, a)
            t = min(max(dot(sub(position, a), ab) / (dot(ab, ab) or 1.0), 0.0), 1.0)
            d = sub(position, lerp(a, b, t))
            distance = dot(d, d)
            if distance < best_distance:
                best, best_distance = bone, distance
        return best

    return pick


def build_body(s):
    body = Builder("body", "iceangel_body.jpg")
    pelvis, spine, spine1, neck, head = s.at(PELVIS), s.at(SPINE), s.at(SPINE1), s.at(NECK), s.at(HEAD)
    left = norm(sub(s.at(L_CLAVICLE), s.at(R_CLAVICLE)))
    up = norm(sub(neck, pelvis))
    back = norm(cross(up, left))
    left = norm(cross(back, up))
    forward = mul(back, -1.0)

    # Torso: a robe from the pelvis to the neck, wider at the chest, flat front to back.
    chest = lerp(spine1, neck, 0.35)
    torso = [lerp(pelvis, spine, 0.0), spine, lerp(spine, spine1, 0.5), spine1, chest, lerp(chest, neck, 0.7)]
    radii = [12.0, 11.5, 11.0, 13.5, 14.0, 9.0]
    torso_bones = nearest_segment([(pelvis, spine, PELVIS), (spine, spine1, SPINE), (spine1, neck, SPINE1)])
    tube(body, torso, radii, left, torso_bones, CLOTH, segments=14, flatten=0.68)

    # Breastplate and belt: grey armour over the robe.
    ellipsoid(body, add(chest, mul(forward, 2.5)), (left, back, up), (14.5, 10.5, 11.0), SPINE1, ARMOUR, v_range=(0.15, 0.75))
    tube(body, [lerp(pelvis, spine, 0.2), lerp(spine, spine1, 0.15)], [12.8, 12.5], left, SPINE, DARK, segments=14, flatten=0.7)

    # Skirt: hangs from the hips over the thighs; each vertex follows the nearest of pelvis and thighs.
    l_thigh, l_calf, r_thigh, r_calf = s.at(L_THIGH), s.at(L_CALF), s.at(R_THIGH), s.at(R_CALF)
    skirt_bones = nearest_segment([(pelvis, add(pelvis, mul(up, -4.0)), PELVIS),
                                   (l_thigh, lerp(l_thigh, l_calf, 0.9), L_THIGH),
                                   (r_thigh, lerp(r_thigh, r_calf, 0.9), R_THIGH)])
    skirt_top = add(pelvis, mul(up, 6.0))
    skirt_rings = 5
    skirt_segments = 18

    def skirt_point(i, j):
        t = i / skirt_rings
        angle = 2.0 * math.pi * j / skirt_segments
        radial = combine((left, math.cos(angle)), (back, math.sin(angle) * 0.8))
        # The skirt hangs straight down from the hips; its vertices follow the nearest thigh in the actions.
        position = add(add(skirt_top, mul(up, -30.0 * t)), mul(radial, 13.0 + 8.0 * t))
        return position, add(radial, mul(up, 0.3))

    surface(body, skirt_rings, skirt_segments, skirt_point, skirt_bones, CLOTH)

    # Legs in grey greaves and boots.
    for thigh, calf, foot, toe in ((L_THIGH, L_CALF, L_FOOT, L_TOE), (R_THIGH, R_CALF, R_FOOT, R_TOE)):
        a, b, c, d = s.at(thigh), s.at(calf), s.at(foot), s.at(toe)
        tube(body, [a, lerp(a, b, 0.5), b], [7.5, 6.5, 5.5], forward, thigh, CLOTH)
        tube(body, [b, lerp(b, c, 0.5), c], [5.5, 5.0, 4.2], forward, calf, ARMOUR)
        ellipsoid(body, b, (left, back, up), (6.5, 6.5, 6.5), calf, ARMOUR, rings=6, segments=10)
        tube(body, [c, d, add(d, mul(norm(sub(d, c)), 4.0))], [4.5, 3.8, 1.5], up, foot, DARK, segments=8)

    # Arms: white sleeves, grey pauldrons and vambraces, pale hands.
    for clavicle, upper, fore, hand, finger in ((L_CLAVICLE, L_UPPERARM, L_FOREARM, L_HAND, L_FINGER0),
                                                (R_CLAVICLE, R_UPPERARM, R_FOREARM, R_HAND, R_FINGER0)):
        a, b, c = s.at(upper), s.at(fore), s.at(hand)
        f = s.at(finger)
        tube(body, [a, lerp(a, b, 0.5), b], [5.5, 4.8, 4.2], forward, upper, CLOTH)
        tube(body, [b, lerp(b, c, 0.5), c], [4.4, 4.2, 3.6], forward, fore, ARMOUR)
        ellipsoid(body, a, (left, back, up), (8.5, 8.5, 6.5), upper, ARMOUR, rings=6, segments=10, v_range=(0.0, 0.6))
        tube(body, [c, lerp(c, f, 0.6), f], [3.2, 3.0, 2.2], forward, hand, SKIN, segments=8)

    # Neck and head.
    tube(body, [neck, lerp(neck, head, 1.0)], [4.0, 4.2], forward, NECK, SKIN, segments=8)
    head_up = norm(add(up, mul(sub(head, neck), 0.02)))
    head_centre = add(head, mul(head_up, 9.0))
    head_left = perpendicular(head_up, left)
    head_back = norm(cross(head_up, head_left))
    build_face(body, head_centre, (head_left, head_back, head_up))
    # Hair: a silver cap on top and the back, and long hair down the back.
    ellipsoid(body, combine((head_centre, 1.0), (head_back, 3.0), (head_up, 1.5)), (head_left, head_back, head_up),
              (9.6, 10.0, 10.0), HEAD, HAIR, rings=8, segments=16, v_range=(0.0, 0.58))
    hair = [add(head_centre, mul(head_back, 6.0)), add(lerp(head_centre, neck, 0.8), mul(head_back, 8.0)),
            add(lerp(neck, spine1, 0.5), mul(head_back, 12.0)), add(spine1, mul(head_back, 14.0))]
    tube(body, hair, [8.0, 7.5, 6.5, 2.0], head_left, HEAD, HAIR, segments=10, flatten=0.45)

    # Halo above the head.
    torus(body, add(head_centre, mul(head_up, 16.0)), (head_left, head_back, head_up), 9.0, 1.1, HEAD, HALO)
    return body


def build_face(body, centre, axes):
    """The head: a sphere whose front uses the face region (eyes) and the rest the skin."""
    x_axis, y_axis, z_axis = axes
    rings, segments = 10, 16
    first = len(body.positions)
    for i in range(rings + 1):
        polar = math.pi * i / rings
        for j in range(segments + 1):
            angle = 2.0 * math.pi * j / segments
            local = (math.sin(polar) * math.cos(angle), math.sin(polar) * math.sin(angle), math.cos(polar))
            # The front of the face looks along -y: angle 3/2 pi. Map the front half onto the face region.
            front = -local[1]
            position = add(centre, combine((x_axis, local[0] * 8.5), (y_axis, local[1] * 9.0), (z_axis, local[2] * 9.5)))
            if front > 0.0:
                uv = region_uv(FACE, 0.5 + 0.5 * local[0], 0.5 - 0.5 * local[2])
            else:
                uv = region_uv(SKIN, j / segments, i / rings)
            body.vertex(position, combine((x_axis, local[0]), (y_axis, local[1]), (z_axis, local[2])), uv, HEAD)
    columns = segments + 1
    for i in range(rings):
        for j in range(segments):
            a = first + i * columns + j
            body.quad(a, a + columns, a + columns + 1, a + 1)


def build_wings(s):
    wings = Builder("wings", "iceangel_wing.jpg")
    pelvis, spine1, neck = s.at(PELVIS), s.at(SPINE1), s.at(NECK)
    left = norm(sub(s.at(L_CLAVICLE), s.at(R_CLAVICLE)))
    up = norm(sub(neck, pelvis))
    back = norm(cross(up, left))
    left = norm(cross(back, up))
    shoulders = lerp(spine1, neck, 0.6)
    for side in (1.0, -1.0):
        lateral = mul(left, side)
        root = combine((shoulders, 1.0), (back, 10.0), (lateral, 5.0))

        def arm(t):
            # The wing's arm rises outwards and back, then bends down to the tip.
            return combine((root, 1.0), (lateral, 95.0 * t), (up, 48.0 * math.sin(math.pi * min(t, 0.85) / 1.7) - 10.0 * t * t),
                           (back, 22.0 * t))

        # Rows of feathers, from long primaries behind to short coverts in front.
        for row, (length_root, length_tip, count, width, offset) in enumerate(
                ((40.0, 78.0, 14, 17.0, 0.0), (28.0, 52.0, 12, 18.0, -1.2), (16.0, 26.0, 10, 19.0, -2.4))):
            for k in range(count):
                t = (k + 0.5) / count
                base = arm(t * 0.98)
                tangent = norm(sub(arm(min(t + 0.02, 1.0)), arm(max(t - 0.02, 0.0))))
                hang = norm(combine((up, -1.0), (lateral, 0.15 + 0.55 * t), (back, 0.18)))
                length = length_root + (length_tip - length_root) * t
                plane_normal = norm(cross(tangent, hang))
                base = add(base, mul(plane_normal, offset - 0.15 * k))
                half = mul(tangent, width * 0.5)
                tip = add(base, mul(hang, length))
                corners = [sub(base, half), add(base, half), add(tip, mul(half, 0.25)), sub(tip, mul(half, 0.25))]
                uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
                double_sided_quad(wings, corners, uvs, plane_normal, SPINE1)
        # The arm itself: a thin white bone along the top edge.
        points = [arm(t / 8.0) for t in range(9)]
        tube(wings, points, [3.5, 3.4, 3.2, 3.0, 2.7, 2.4, 2.0, 1.6, 0.8], up, SPINE1, (0.0, 0.0, 1.0, 0.1), segments=6)
    return wings


def to_bmd_mesh(builder, skeleton, texture_index):
    vertices, normals = [], []
    for position, normal, bone in zip(builder.positions, builder.normals, builder.bones):
        m = skeleton.mats[bone]
        vertices.append((bone, bmd.inverse_transform(m, position)))
        normals.append((bone, bmd.inverse_rotate(m, normal), len(vertices) - 1))
    texcoords = list(builder.uvs)
    triangles = [((a, b, c), (a, b, c), (a, b, c)) for a, b, c in builder.triangles]
    return bmd.Mesh(vertices, normals, texcoords, triangles, texture_index, builder.texture)


def build_model(base_path):
    base = bmd.read(base_path)
    skeleton = Skeleton(base)
    builders = [build_body(skeleton), build_wings(skeleton)]
    meshes = [to_bmd_mesh(b, skeleton, i) for i, b in enumerate(builders)]
    model = bmd.Model("Data2\\Monster\\iceangel.smd", meshes, base.actions, base.bones)
    return model, builders


# --- Textures ---

def body_texture():
    import random
    rng = random.Random(7)
    size = TEXTURE_SIZE
    pixels = [[(0.0, 0.0, 0.0)] * size for _ in range(size)]

    def fill(region, colour, noise=0.03, stripes=None):
        x0, y0, x1, y1 = (int(region[0] * size), int(region[1] * size), int(region[2] * size), int(region[3] * size))
        for y in range(y0, y1):
            for x in range(x0, x1):
                n = (rng.random() - 0.5) * noise
                shade = 1.0
                if stripes:
                    period, depth = stripes
                    shade -= depth * (0.5 + 0.5 * math.sin(2 * math.pi * (x - x0) / period))
                pixels[y][x] = tuple(min(max(c * shade + n, 0.0), 1.0) for c in colour)

    fill(CLOTH, (0.95, 0.96, 0.98), 0.03, (12, 0.06))  # white robe with soft folds
    fill(ARMOUR, (0.70, 0.72, 0.75), 0.05)  # light grey metal
    fill(SKIN, (0.93, 0.90, 0.88), 0.02)  # pale skin
    fill(HAIR, (0.82, 0.83, 0.86), 0.04, (4, 0.18))  # silver hair strands
    fill(DARK, (0.42, 0.43, 0.46), 0.05)  # dark grey belt and boots
    fill(HALO, (1.0, 1.0, 1.0), 0.0)  # white halo
    fill(FACE, (0.93, 0.90, 0.88), 0.02)
    # Trims of the armour: a darker edge band.
    x0, y0, x1, y1 = (int(ARMOUR[0] * size), int(ARMOUR[1] * size), int(ARMOUR[2] * size), int(ARMOUR[3] * size))
    for y in range(y0, y1):
        for x in (x0, x0 + 1, x1 - 2, x1 - 1):
            pixels[y][x] = (0.5, 0.52, 0.55)
    # Eyes and mouth of the face: grey eyes, a faint mouth.
    fx0, fy0 = FACE[0] * size, FACE[1] * size
    fw = (FACE[2] - FACE[0]) * size
    for ex in (0.38, 0.62):
        cx, cy = fx0 + ex * fw, fy0 + 0.56 * fw
        for y in range(int(cy - 4), int(cy + 4)):
            for x in range(int(cx - 5), int(cx + 5)):
                if ((x - cx) / 4.5) ** 2 + ((y - cy) / 2.6) ** 2 <= 1.0:
                    pixels[y][x] = (0.35, 0.40, 0.48)
    cx, cy = fx0 + 0.5 * fw, fy0 + 0.76 * fw
    for x in range(int(cx - 5), int(cx + 5)):
        pixels[int(cy)][x] = (0.78, 0.66, 0.66)
    return pixels


def wing_texture():
    size = TEXTURE_SIZE
    pixels = []
    for y in range(size):
        row = []
        v = y / size
        for x in range(size):
            u = x / size
            # A feather: a grey shaft in the middle, white vanes with fine grey barbs, a grey tip.
            shaft = math.exp(-((u - 0.5) / 0.025) ** 2)
            barbs = 0.05 * (0.5 + 0.5 * math.sin(2 * math.pi * (abs(u - 0.5) * 3.0 + v * 9.0)))
            tip = max(0.0, (v - 0.75) / 0.25) * 0.25
            edge = max(0.0, (abs(u - 0.5) - 0.42) / 0.08) * 0.2
            value = 0.97 - barbs - tip - edge - 0.35 * shaft
            row.append((value, value + 0.005, min(value + 0.02, 1.0)))
        pixels.append(row)
    return pixels


def save_texture(pixels, path_jpg, path_ozj):
    import bpy
    size = len(pixels)
    image = bpy.data.images.new(os.path.basename(path_jpg), size, size)
    flat = []
    # Blender images start at the bottom row; the game reads the file top row first, v = 0 at the top.
    for y in reversed(range(size)):
        for r, g, b in pixels[y]:
            flat.extend((r, g, b, 1.0))
    image.pixels = flat
    image.filepath_raw = path_jpg
    image.file_format = "JPEG"
    bpy.context.scene.render.image_settings.quality = 95
    image.save()
    data = open(path_jpg, "rb").read()
    # An OZJ is the JPEG behind a 24 byte header, which the game skips.
    with open(path_ozj, "wb") as f:
        f.write(data[:24] + data)
    return image


# --- The Blender scene: preview and renders ---

def posed_positions(builder, model, action, key):
    mats = bmd.pose(model, action, key)
    base = bmd.pose(model)
    result = []
    for position, bone in zip(builder.positions, builder.bones):
        local = bmd.inverse_transform(base[bone], position)
        result.append(bmd.transform(mats[bone], local))
    return result


def make_object(bpy, name, builder, positions, image):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(c * 0.01 for c in p) for p in positions], [], builder.triangles)
    uv_layer = mesh.uv_layers.new(name="UVMap")
    for polygon in mesh.polygons:
        for loop_index in polygon.loop_indices:
            u, v = builder.uvs[mesh.loops[loop_index].vertex_index]
            uv_layer.data[loop_index].uv = (u, 1.0 - v)
    mesh.update()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    material = bpy.data.materials.new(name + "_material")
    material.use_nodes = True
    nodes = material.node_tree.nodes
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    texture.interpolation = "Closest" if builder.name == "body" else "Linear"
    principled = nodes["Principled BSDF"]
    material.node_tree.links.new(texture.outputs["Color"], principled.inputs["Base Color"])
    principled.inputs["Roughness"].default_value = 0.6
    mesh.materials.append(material)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    # Vertex groups name the bone of each vertex, for editing.
    groups = {}
    for index, bone in enumerate(builder.bones):
        if bone not in groups:
            groups[bone] = obj.vertex_groups.new(name=model_bone_names[bone])
        groups[bone].add([index], 1.0, "REPLACE")
    return obj


model_bone_names = {}


def setup_scene(bpy):
    scene = bpy.context.scene
    for obj in list(scene.objects):
        bpy.data.objects.remove(obj)
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 640
    scene.render.resolution_y = 720
    scene.render.film_transparent = False
    world = bpy.data.worlds.new("world") if scene.world is None else scene.world
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.16, 0.22, 0.32, 1.0)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.6
    for name, rotation, energy in (("key", (0.9, 0.0, -0.6), 4.0), ("fill", (1.1, 0.0, 2.4), 1.5)):
        light = bpy.data.lights.new(name, "SUN")
        light.energy = energy
        obj = bpy.data.objects.new(name, light)
        obj.rotation_euler = rotation
        scene.collection.objects.link(obj)
    camera = bpy.data.cameras.new("camera")
    camera.lens = 45
    obj = bpy.data.objects.new("camera", camera)
    scene.collection.objects.link(obj)
    scene.camera = obj
    return obj


def aim(camera, location, target):
    from mathutils import Vector
    camera.location = location
    direction = Vector(target) - Vector(location)
    camera.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def main():
    import bpy
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    client_bin, output = argv[0], argv[1]
    monster_out = os.path.join(output, "Monster")
    os.makedirs(monster_out, exist_ok=True)

    model, builders = build_model(os.path.join(client_bin, "Data", "Monster", "Monster04.bmd"))
    for index, bone in enumerate(model.bones):
        model_bone_names[index] = bone.name or f"dummy{index}"
    bmd.write(os.path.join(monster_out, "IceAngel.bmd"), model)
    for b in builders:
        print(f"{b.name}: {len(b.positions)} vertices, {len(b.triangles)} triangles")

    camera = setup_scene(bpy)
    images = {
        "body": save_texture(body_texture(), os.path.join(output, "iceangel_body.jpg"), os.path.join(monster_out, "iceangel_body.OZJ")),
        "wings": save_texture(wing_texture(), os.path.join(output, "iceangel_wing.jpg"), os.path.join(monster_out, "iceangel_wing.OZJ")),
    }
    for image in images.values():
        image.pack()

    head = tuple(c * 0.01 for c in bmd.origin(bmd.pose(model)[HEAD]))
    shots = [("stand_front", 0, 0, (0.4, -3.6, 1.3)), ("stand_back", 0, 0, (-1.6, 3.2, 1.6)),
             ("stand_side", 0, 0, (-3.6, -0.6, 1.2)), ("attack", 3, 6, (1.0, -3.6, 1.3)), ("walk", 2, 3, (0.4, -3.6, 1.3)),
             ("head", 0, 0, (head[0] - 0.28, head[1] - 0.62, head[2] + 0.15))]
    for shot, action, key, location in shots:
        objects = [make_object(bpy, b.name, b, posed_positions(b, model, action, key), images[b.name]) for b in builders]
        if shot == "head":
            aim(camera, location, (head[0], head[1], head[2] + 0.1))
        else:
            # Aim at the middle of the model in this pose (the walk moves it).
            points = [p for b in builders for p in posed_positions(b, model, action, key)]
            centre = tuple(sum(p[k] for p in points) / len(points) * 0.01 for k in range(3))
            aim(camera, add(location, (centre[0], centre[1], 0.0)), centre)
        bpy.context.scene.render.filepath = os.path.join(output, f"preview_{shot}.png")
        bpy.ops.render.render(write_still=True)
        for obj in objects:
            bpy.data.objects.remove(obj)
    # The .blend keeps the meshes in the reference pose.
    for b in builders:
        make_object(bpy, b.name, b, b.positions, images[b.name])
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(output, "iceangel.blend"))


if __name__ == "__main__":
    main()
