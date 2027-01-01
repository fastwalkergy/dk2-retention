# 四元数/向量工具（Blender 插件坐标系：q=(w,x,y,z)，原始文件四元数为 (x,-z,y,w)）
import math


def q_from_raw(x, y, z, w):
    return (w, x, -z, y)


def q_to_raw(q):
    w, x, y, z = q
    return (x, z, -y, w)


def t_from_raw(x, y, z):
    return (x, -z, y)


def t_to_raw(t):
    x, y, z = t
    return (x, z, -y)


def q_mul(a, b):
    aw, ax, ay, az = a
    bw, bx, by, bz = b
    return (
        aw * bw - ax * bx - ay * by - az * bz,
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
    )


def q_conj(q):
    w, x, y, z = q
    return (w, -x, -y, -z)


def q_norm(q):
    w, x, y, z = q
    n = math.sqrt(w * w + x * x + y * y + z * z)
    if n < 1e-12:
        return (1.0, 0.0, 0.0, 0.0)
    return (w / n, x / n, y / n, z / n)


def q_rot(q, v):
    w, x, y, z = q
    vx, vy, vz = v
    cx = y * vz - z * vy
    cy = z * vx - x * vz
    cz = x * vy - y * vx
    tx = cx + w * vx
    ty = cy + w * vy
    tz = cz + w * vz
    rx = y * tz - z * ty
    ry = z * tx - x * tz
    rz = x * ty - y * tx
    return (vx + 2 * rx, vy + 2 * ry, vz + 2 * rz)


def q_arc(a, b):
    ax, ay, az = a
    bx, by, bz = b
    na = math.sqrt(ax * ax + ay * ay + az * az)
    nb = math.sqrt(bx * bx + by * by + bz * bz)
    if na < 1e-9 or nb < 1e-9:
        return (1.0, 0.0, 0.0, 0.0)
    ax, ay, az = ax / na, ay / na, az / na
    bx, by, bz = bx / nb, by / nb, bz / nb
    dot = ax * bx + ay * by + az * bz
    cx = ay * bz - az * by
    cy = az * bx - ax * bz
    cz = ax * by - ay * bx
    w = 1.0 + dot
    if w < 1e-6:
        px, py, pz = (1.0, 0.0, 0.0) if abs(ax) < 0.9 else (0.0, 1.0, 0.0)
        cx = ay * pz - az * py
        cy = az * px - ax * pz
        cz = ax * py - ay * px
        w = 0.0
    return q_norm((w, cx, cy, cz))


def q_axis_angle(axis, deg):
    ax, ay, az = v_norm(axis)
    rad = math.radians(deg) * 0.5
    s = math.sin(rad)
    return (math.cos(rad), ax * s, ay * s, az * s)


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_len(a):
    return math.sqrt(v_dot(a, a))


def v_norm(a):
    n = v_len(a)
    if n < 1e-9:
        return (0.0, 0.0, 0.0)
    return (a[0] / n, a[1] / n, a[2] / n)
