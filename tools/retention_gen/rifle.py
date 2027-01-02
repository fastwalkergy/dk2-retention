import math
import os
from dataclasses import dataclass

from .khm import all_world, frame_local, read_anim, write_anim
from .math3d import (
    q_axis_angle,
    q_conj,
    q_mul,
    q_rot,
    q_to_raw,
    v_add,
    v_len,
    v_sub,
)
from .pose import set_hand_orientation, solve_arm


@dataclass(frozen=True)
class RifleProfile:
    pitch_deg: float
    yaw_deg: float
    offset: tuple
    r_pole: tuple
    l_pole: tuple


# +X left, +Y back, +Z up; pivot follows Prop_R.
# Stock length is about 0.30m: shallow pitch combined with a large backward
# offset pushed the stock end into the chest, so keep the offset small and
# yaw the muzzle slightly left to swing the stock to the right-front side.
HIP_PROFILE = RifleProfile(
    pitch_deg=35.0,
    yaw_deg=15.0,
    offset=(0.02, 0.04, -0.14),
    r_pole=(-0.55, 0.55, -0.65),
    l_pole=(0.55, 0.35, -0.70),
)

# Reload raises the muzzle in vanilla; a gentle transform avoids swinging the
# stock back while the weapon is tilted up.
RELOAD_PROFILE = RifleProfile(
    pitch_deg=10.0,
    yaw_deg=5.0,
    offset=(0.00, 0.02, -0.06),
    r_pole=(-0.55, 0.55, -0.65),
    l_pole=(0.55, 0.35, -0.70),
)

CROUCH_PROFILE = RifleProfile(
    pitch_deg=20.0,
    yaw_deg=20.0,
    offset=(-0.08, -0.04, 0.06),
    r_pole=(-0.50, 0.80, -0.30),
    l_pole=(0.56, 0.25, -0.72),
)

DOOR_PROFILE = RifleProfile(
    pitch_deg=0.0,
    yaw_deg=0.0,
    offset=(-0.02, -0.03, -0.04),
    r_pole=(-0.55, 0.45, -0.70),
    l_pole=(0.0, 0.0, 0.0),
)

# Shoulder port in the reference style: stock stays low at the right waist/ribs
# while the muzzle crosses the chest diagonally up-left; both hands stay at
# chest height instead of lifting the rifle over the shoulder/head.
PORT_PROFILE = RifleProfile(
    pitch_deg=-45.0,
    yaw_deg=18.0,
    offset=(0.02, -0.02, -0.04),
    r_pole=(-0.60, 0.30, -0.70),
    l_pole=(0.50, 0.20, -0.75),
)

PORT_CROUCH_PROFILE = RifleProfile(
    pitch_deg=-40.0,
    yaw_deg=40.0,
    offset=(0.02, -0.12, 0.16),
    r_pole=(-0.60, 0.30, -0.70),
    l_pole=(0.50, 0.20, -0.75),
)

STOCK_LENGTH = 0.30

# group: hip = two-handed waist retract, crouch = raw crouch needs yaw correction,
# transition = blend standing to crouch, door = right arm only while left hand opens door.
RIFLE_ANIMS = (
    ("rifle/idle_aim.khm", "rifle_idle_aim.khm", "hip"),
    ("rifle/walk_front_aim.khm", "rifle_walk_front_aim.khm", "hip"),
    ("rifle/walk_back_aim.khm", "rifle_walk_back_aim.khm", "hip"),
    ("rifle/walk_left_aim.khm", "rifle_walk_left_aim.khm", "hip"),
    ("rifle/walk_right_aim.khm", "rifle_walk_right_aim.khm", "hip"),
    ("rifle/fire_aim.khm", "rifle_fire_aim.khm", "hip"),
    ("rifle/reload_aim.khm", "rifle_reload_aim.khm", "reload"),
    ("rifle/crouch_idle.khm", "rifle_crouch_idle_aim.khm", "crouch"),
    ("rifle/crouch_walk.khm", "rifle_crouch_walk_aim.khm", "crouch"),
    ("rifle/crouch_transition.khm", "rifle_crouch_transition_aim.khm", "transition"),
    ("rifle/door_open.khm", "rifle_door_open_aim.khm", "door"),
    ("rifle/door_open_left.khm", "rifle_door_open_left_aim.khm", "door"),
    ("rifle/door_open_right.khm", "rifle_door_open_right_aim.khm", "door"),
    ("rifle/idle_aim.khm", "rifle_port_idle_aim.khm", "port"),
    ("rifle/walk_front_aim.khm", "rifle_port_walk_front_aim.khm", "port"),
    ("rifle/walk_back_aim.khm", "rifle_port_walk_back_aim.khm", "port"),
    ("rifle/walk_left_aim.khm", "rifle_port_walk_left_aim.khm", "port"),
    ("rifle/walk_right_aim.khm", "rifle_port_walk_right_aim.khm", "port"),
    ("rifle/fire_aim.khm", "rifle_port_fire_aim.khm", "port"),
    ("rifle/crouch_idle.khm", "rifle_port_crouch_idle_aim.khm", "port_crouch"),
    ("rifle/crouch_walk.khm", "rifle_port_crouch_walk_aim.khm", "port_crouch"),
    ("rifle/crouch_transition.khm", "rifle_port_crouch_transition_aim.khm", "port_transition"),
)

def _arm_bones(side):
    return [
        "Bip001 %s UpperArm" % side,
        "Bip001 %s Forearm" % side,
        "Bip001 %s Hand" % side,
    ]


def _smoothstep(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def _blend(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def _blend_profile(a, b, t):
    return RifleProfile(
        pitch_deg=a.pitch_deg + (b.pitch_deg - a.pitch_deg) * t,
        yaw_deg=a.yaw_deg + (b.yaw_deg - a.yaw_deg) * t,
        offset=_blend(a.offset, b.offset, t),
        r_pole=_blend(a.r_pole, b.r_pole, t),
        l_pole=_blend(a.l_pole, b.l_pole, t),
    )


def _yaw_fix_deg(world):
    rq = world["Bip001 R Hand"][0]
    axis = q_rot(rq, (1.0, 0.0, 0.0))
    if abs(axis[0]) + abs(axis[1]) < 1e-6:
        return 0.0
    return -math.degrees(math.atan2(axis[0], -axis[1]))


def _virtual_prop_pos(world, ref_prop_local):
    if "Prop_R" in world:
        return world["Prop_R"][1]
    rq, rp = world["Bip001 R Hand"]
    return v_add(rp, q_rot(rq, ref_prop_local[1]))


def _load_zip_anim(z, src, tmp_path):
    with open(tmp_path, "wb") as f:
        f.write(z.read(src))
    try:
        return read_anim(tmp_path)
    finally:
        os.remove(tmp_path)


def _apply_rifle_pose(anim, group, ref_prop_local):
    idx = {n: i for i, n in enumerate(anim["node_names"])}
    nf = anim["num_frames"]
    right_only = group == "door"
    sides = ("R",) if right_only else ("R", "L")
    over_keys = []
    for side in sides:
        over_keys += _arm_bones(side)
    overrides = {n: [None] * nf for n in over_keys}
    for fr in range(nf):
        world = all_world(anim, idx, fr)
        local_q = {n: frame_local(anim, idx[n], fr) for n in over_keys}
        if group == "hip":
            profile = HIP_PROFILE
            yaw_fix = 0.0
        elif group == "reload":
            profile = RELOAD_PROFILE
            yaw_fix = 0.0
        elif group == "port":
            profile = PORT_PROFILE
            yaw_fix = 0.0
        elif group == "crouch":
            profile = CROUCH_PROFILE
            yaw_fix = _yaw_fix_deg(world)
        elif group == "port_crouch":
            profile = PORT_CROUCH_PROFILE
            yaw_fix = _yaw_fix_deg(world)
        elif group == "transition":
            t = _smoothstep(fr / max(nf - 1, 1))
            profile = _blend_profile(HIP_PROFILE, CROUCH_PROFILE, t)
            yaw_fix = _yaw_fix_deg(world) * t
        elif group == "port_transition":
            t = _smoothstep(fr / max(nf - 1, 1))
            profile = _blend_profile(PORT_PROFILE, PORT_CROUCH_PROFILE, t)
            yaw_fix = _yaw_fix_deg(world) * t
        else:
            profile = DOOR_PROFILE
            yaw_fix = 0.0
        yaw_deg = profile.yaw_deg + yaw_fix
        q_fix = q_axis_angle((0.0, 0.0, 1.0), yaw_deg) if abs(yaw_deg) > 1e-9 else (1.0, 0.0, 0.0, 0.0)
        q_pose = q_mul(q_axis_angle((1.0, 0.0, 0.0), profile.pitch_deg), q_fix)
        prop_p = _virtual_prop_pos(world, ref_prop_local)
        for side in sides:
            upper = "Bip001 %s UpperArm" % side
            forearm = "Bip001 %s Forearm" % side
            hand = "Bip001 %s Hand" % side
            hq, hp = world[hand]
            target = v_add(prop_p, v_add(profile.offset, q_rot(q_pose, v_sub(hp, prop_p))))
            pole = profile.r_pole if side == "R" else profile.l_pole
            clav_q, clav_p = world["Bip001 %s Clavicle" % side]
            qu, qf_arm, wf, wu, wrist, elbow, shoulder = solve_arm(
                clav_q, clav_p, upper, forearm, hand, target, pole, local_q
            )
            if v_len(v_sub(wrist, target)) > 1e-3:
                raise ValueError(
                    "rifle pose target unreachable: %s frame %d %s (err %.4f m)"
                    % (anim.get("source", "?"), fr, side, v_len(v_sub(wrist, target)))
                )
            local_q[upper] = (qu, local_q[upper][1])
            hand_target_q = q_mul(q_pose, hq)
            qf_local, hand_local = set_hand_orientation(
                hand_target_q, wu, wf, local_q[hand][0], local_q[hand][1]
            )
            local_q[forearm] = (qf_local, local_q[forearm][1])
            local_q[hand] = hand_local
            overrides[upper][fr] = local_q[upper][0]
            overrides[forearm][fr] = local_q[forearm][0]
            overrides[hand][fr] = local_q[hand][0]
    for n, frames in overrides.items():
        idx_n = idx[n]
        prev_q = None
        for fr in range(nf):
            q = frames[fr]
            if prev_q is not None and sum(q[i] * prev_q[i] for i in range(4)) < 0.0:
                q = tuple(-x for x in q)
            prev_q = q
            base = (idx_n * nf + fr) * 10
            rq = q_to_raw(q)
            anim["raw"][base:base + 4] = list(rq)


def generate_rifle_animations(z, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    ref_tmp = os.path.join(out_dir, "_rifle_ref.src")
    ref = _load_zip_anim(z, "rifle/idle_aim.khm", ref_tmp)
    ref_idx = {n: i for i, n in enumerate(ref["node_names"])}
    if "Prop_R" not in ref_idx:
        raise ValueError("rifle/idle_aim.khm has no Prop_R reference node")
    ref_prop_local = frame_local(ref, ref_idx["Prop_R"], 0)
    for src, dst, group in RIFLE_ANIMS:
        anim_path = os.path.join(out_dir, dst)
        anim = _load_zip_anim(z, src, anim_path + ".src")
        anim["source"] = src
        _apply_rifle_pose(anim, group, ref_prop_local)
        write_anim(anim_path, anim)
        print("wrote", anim_path)


def _prop_world(world, ref_prop_local):
    if "Prop_R" in world:
        return world["Prop_R"]
    rq, rp = world["Bip001 R Hand"]
    return q_mul(rq, ref_prop_local[0]), v_add(rp, q_rot(rq, ref_prop_local[1]))


def _point_segment_dist(p, a, b):
    ab = v_sub(b, a)
    denom = sum(x * x for x in ab)
    t = sum((p[i] - a[i]) * ab[i] for i in range(3)) / max(denom, 1e-9)
    t = max(0.0, min(1.0, t))
    q = tuple(a[i] + ab[i] * t for i in range(3))
    return v_len(v_sub(p, q))


def validate_rifle_files(out_dir):
    errors = []
    idle_name = next(dst for src, dst, group in RIFLE_ANIMS if src == "rifle/idle_aim.khm")
    idle_anim = read_anim(os.path.join(out_dir, idle_name))
    idle_idx = {n: i for i, n in enumerate(idle_anim["node_names"])}
    if "Prop_R" not in idle_idx:
        return ["%s: missing Prop_R reference node" % idle_name]
    ref_prop_local = frame_local(idle_anim, idle_idx["Prop_R"], 0)
    for src, dst, group in RIFLE_ANIMS:
        path = os.path.join(out_dir, dst)
        if not os.path.isfile(path):
            errors.append("%s: missing generated rifle animation" % dst)
            continue
        anim = read_anim(path)
        names = {n: i for i, n in enumerate(anim["node_names"])}
        nf = anim["num_frames"]
        if nf <= 0:
            errors.append("%s: no frames" % dst)
            continue
        if any(not math.isfinite(x) for x in anim["raw"]):
            errors.append("%s: non-finite raw values" % dst)
            continue
        for fr in range(nf):
            world = all_world(anim, names, fr)
            pq, pp = _prop_world(world, ref_prop_local)
            butt = v_add(pp, q_rot(pq, (-STOCK_LENGTH, 0.0, 0.0)))
            rel = v_sub(butt, world["Bip001 Spine1"][1])
            if rel[0] > -0.19 and rel[1] > -0.045 and -0.25 < rel[2] < 0.30:
                errors.append(
                    "%s frame %d: rifle stock end inside torso (%.3f, %.3f, %.3f)"
                    % (dst, fr, rel[0], rel[1], rel[2])
                )
                break
            if group in ("port", "port_crouch", "port_transition"):
                head = world["Bip001 Head"][1]
                center = (head[0] + 0.01, head[1] + 0.01, head[2] + 0.08)
                muzzle = v_add(pp, q_rot(pq, (0.55, 0.0, 0.0)))
                clearance = min(_point_segment_dist(center, butt, pp),
                                _point_segment_dist(center, pp, muzzle))
                if clearance < 0.12:
                    errors.append(
                        "%s frame %d: raised rifle too close to head (%.3f m)"
                        % (dst, fr, clearance)
                    )
                    break
        sides = ("R",) if group == "door" else ("R", "L")
        for side in sides:
            for bone in ("UpperArm", "Forearm", "Hand"):
                name = "Bip001 %s %s" % (side, bone)
                if name not in names:
                    errors.append("%s: missing bone %s" % (dst, name))
                    continue
                prev = None
                for fr in range(nf):
                    q, _ = frame_local(anim, names[name], fr)
                    if prev is not None and sum(q[i] * prev[i] for i in range(4)) < 0.0:
                        errors.append("%s: quaternion sign flip on %s at frame %d" % (dst, name, fr))
                    prev = q
        if group in ("port", "port_crouch", "port_transition"):
            frames_to_check = range(nf)
        elif group in ("door", "crouch", "transition"):
            frames_to_check = (0, nf - 1)
        else:
            frames_to_check = (0,)
        for fr in frames_to_check:
            world = all_world(anim, names, fr)
            rq = world["Bip001 R Hand"][0]
            axis = q_rot(rq, (1.0, 0.0, 0.0))
            if group == "hip":
                if axis[1] > -0.35 or axis[2] > -0.1:
                    errors.append("%s frame %d: rifle not pointing forward/down (axis %s)"
                                  % (dst, fr, tuple(round(x, 2) for x in axis)))
            if group in ("crouch", "transition"):
                if abs(axis[0]) > 0.45 or axis[1] > -0.55:
                    errors.append("%s frame %d: crouch rifle not facing forward (axis %s)"
                                  % (dst, fr, tuple(round(x, 2) for x in axis)))
            if group in ("port", "port_crouch", "port_transition"):
                if axis[2] < 0.45 or axis[1] > -0.25:
                    errors.append("%s frame %d: port rifle not raised forward/up (axis %s)"
                                  % (dst, fr, tuple(round(x, 2) for x in axis)))
            if group != "door" and group != "reload":
                gap = v_len(v_sub(world["Bip001 L Hand"][1], world["Bip001 R Hand"][1]))
                if gap < 0.15 or gap > 0.55:
                    errors.append("%s frame %d: two-hand grip distance out of range (%.3f m)"
                                  % (dst, fr, gap))
    return errors
