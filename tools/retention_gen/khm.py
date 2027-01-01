import struct

from .config import PARENT
from .math3d import q_from_raw, q_mul, q_norm, q_rot, t_from_raw, v_add


def read_name_at(data, pos):
    chunk = data[pos:pos + 48]
    return chunk.split(b"\0")[0].decode("utf-8", "replace")


def read_anim(path):
    with open(path, "rb") as f:
        data = f.read()
    sig = data[:4]
    ver = struct.unpack_from("<I", data, 4)[0]
    if sig != b"KHM\x00" or ver != 101:
        raise ValueError("unexpected khm header: %r %d" % (sig, ver))
    pos = 8
    assert data[pos] == 0, "bones block not empty"
    pos += 1
    assert data[pos] == 0, "helpers block not empty"
    pos += 1
    assert data[pos] == 0, "meshes block not empty"
    pos += 1
    has_anim = data[pos]
    pos += 1
    assert has_anim == 1
    num_nodes, start_t, end_t, num_frames = struct.unpack_from("<ifii", data, pos)
    pos += 16
    node_ids = []
    node_names = []
    for _ in range(num_nodes):
        uid = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        node_ids.append(uid)
        node_names.append(read_name_at(data, pos))
        pos += 48
    count = num_nodes * num_frames
    raw = list(struct.unpack_from("<%df" % (count * 10), data, pos))
    pos += count * 10 * 4
    tail = data[pos:]
    return {
        "prefix": data[:8],
        "num_nodes": num_nodes,
        "start_t": start_t,
        "end_t": end_t,
        "num_frames": num_frames,
        "node_ids": node_ids,
        "node_names": node_names,
        "raw": raw,
        "tail": tail,
    }


def write_anim(path, anim):
    out = bytearray()
    out += anim["prefix"]
    out += b"\x00\x00\x00\x01"
    out += struct.pack("<ifii", anim["num_nodes"], anim["start_t"], anim["end_t"], anim["num_frames"])
    for uid, name in zip(anim["node_ids"], anim["node_names"]):
        out += struct.pack("<I", uid)
        nb = name.encode("utf-8")
        if len(nb) > 48:
            raise ValueError("bone name exceeds 48 bytes: %r" % name)
        out += nb + b"\0" * (48 - len(nb))
    out += struct.pack("<%df" % len(anim["raw"]), *anim["raw"])
    out += anim["tail"]
    with open(path, "wb") as f:
        f.write(out)


def frame_local(anim, node_index, frame):
    base = (node_index * anim["num_frames"] + frame) * 10
    raw = anim["raw"][base:base + 10]
    q = q_norm(q_from_raw(raw[0], raw[1], raw[2], raw[3]))
    t = t_from_raw(raw[4], raw[5], raw[6])
    return q, t


def world_of(anim, name_to_idx, frame, name, cache):
    if name in cache:
        return cache[name]
    idx = name_to_idx[name]
    q, t = frame_local(anim, idx, frame)
    p = PARENT.get(name)
    if p is None:
        w = (q, t)
    else:
        pq, pt = world_of(anim, name_to_idx, frame, p, cache)
        w = (q_norm(q_mul(pq, q)), v_add(pt, q_rot(pq, t)))
    cache[name] = w
    return w


def all_world(anim, name_to_idx, frame):
    cache = {}
    for n in name_to_idx:
        if n in PARENT:
            world_of(anim, name_to_idx, frame, n, cache)
    return cache
