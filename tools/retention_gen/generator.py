import math
import os
import struct
import zipfile

from .config import (
    ANIMS,
    PROFILES,
    PUSH_HOLD_FRAME,
    PUSH_REACH_FRAME,
    PUSH_RETURN_FRAME,
    WHIP_REACH_SCALE,
)
from .khm import all_world, frame_local, read_anim, write_anim
from .math3d import (
    q_arc,
    q_axis_angle,
    q_conj,
    q_mul,
    q_norm,
    q_rot,
    q_to_raw,
    v_add,
    v_mul,
    v_sub,
)
from .pose import set_hand_orientation, set_tilted_hand, solve_arm
from .rifle import generate_rifle_animations


def _smoothstep(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def _push_weight(fr, nf):
    last = max(nf - 1, 1)
    reach = min(PUSH_REACH_FRAME, last)
    hold = min(PUSH_HOLD_FRAME, last)
    ret = min(PUSH_RETURN_FRAME, last)
    if fr <= 1:
        return 0.0
    if fr <= reach:
        return _smoothstep((fr - 1) / max(reach - 1, 1))
    if fr <= hold:
        return 1.0
    if fr <= ret:
        return 1.0 - _smoothstep((fr - hold) / max(ret - hold, 1))
    return 0.0


def _nlerp_q(a, b, t):
    if sum(x * y for x, y in zip(a, b)) < 0.0:
        b = tuple(-x for x in b)
    return q_norm(tuple(a[i] + (b[i] - a[i]) * t for i in range(4)))


def _tilt_quat(profile):
    q_tilt = (1.0, 0.0, 0.0, 0.0)
    if profile.tilt_yaw_deg:
        q_tilt = q_mul(q_axis_angle((0.0, 0.0, 1.0), profile.tilt_yaw_deg), q_tilt)
    if profile.tilt_pitch_deg:
        q_tilt = q_mul(q_axis_angle((1.0, 0.0, 0.0), profile.tilt_pitch_deg), q_tilt)
    if profile.tilt_roll_deg:
        q_tilt = q_mul(q_axis_angle((0.0, 1.0, 0.0), profile.tilt_roll_deg), q_tilt)
    return q_tilt


def _melee_duration_bits(z):
    return struct.unpack_from("<i", z.read("pistol/hit_in_face.khm"), 20)[0]


def _truncate_frames(anim, frames, end_t):
    old = anim["num_frames"]
    if old != frames:
        node_raw = []
        raw = anim["raw"]
        for node in range(anim["num_nodes"]):
            begin = node * old * 10
            node_raw.extend(raw[begin:begin + frames * 10])
        anim["raw"] = node_raw
        anim["num_frames"] = frames
    anim["end_t"] = end_t


def _generate_profile(z, out_dir, profile):
    idle_target_world = None
    idle_hand_world_q = None
    idle_lhand_world_q = None
    idle_prop_local = None
    idle_hand_vec = None
    q_tilt = _tilt_quat(profile)
    for src, dst, mode in ANIMS:
        anim_path = os.path.join(out_dir, profile.file_prefix + dst)
        base_is_idle = mode in ("push_idle", "swing_idle")
        if base_is_idle:
            anim = read_anim(os.path.join(out_dir, profile.file_prefix + "idle_aim.khm"))
            _truncate_frames(anim, min(21, anim["num_frames"]), _melee_duration_bits(z))
        else:
            tmp = anim_path + ".src"
            with open(tmp, "wb") as f:
                f.write(z.read(src))
            anim = read_anim(tmp)
            os.remove(tmp)
        name_to_idx = {n: i for i, n in enumerate(anim["node_names"])}
        nf = anim["num_frames"]
        right_only = mode in ("right", "right_follow")
        steady_gun = mode in ("right", "push", "swing", "push_idle", "swing_idle")
        push = mode in ("push", "push_idle")
        swing = mode in ("swing", "swing_idle")
        whip = mode == "whip"
        over_keys = ["Bip001 R Clavicle", "Bip001 R UpperArm", "Bip001 R Forearm", "Bip001 R Hand"]
        if right_only:
            if "Prop_R" in name_to_idx:
                over_keys.append("Prop_R")
        else:
            over_keys += ["Bip001 L Clavicle", "Bip001 L UpperArm", "Bip001 L Forearm", "Bip001 L Hand"]
        if base_is_idle:
            over_keys = ["Bip001 L UpperArm", "Bip001 L Forearm", "Bip001 L Hand"]
        overrides = {n: [None] * nf for n in over_keys}
        whip_base_local = None
        for fr in range(nf):
            world = all_world(anim, name_to_idx, fr)
            local_q = {}
            for n in overrides:
                local_q[n] = frame_local(anim, name_to_idx[n], fr)
            orig_rhand_q, orig_rhand_p = world["Bip001 R Hand"]
            spine1_q, spine1_p = world["Bip001 Spine1"]
            if fr == 0 and dst == "idle_aim.khm":
                idle_target_world = v_add(spine1_p, profile.r_wrist_offset)
                idle_hand_world_q = q_mul(q_tilt, orig_rhand_q)
                if "Prop_R" in name_to_idx:
                    idle_prop_local = frame_local(anim, name_to_idx["Prop_R"], 0)
                if not right_only:
                    _, orig_lhand_p0 = world["Bip001 L Hand"]
                    idle_hand_vec = q_rot(q_tilt, v_sub(orig_lhand_p0, orig_rhand_p))
                    idle_lhand_world_q = q_mul(q_tilt, world["Bip001 L Hand"][0])
            if right_only and idle_prop_local is not None and "Prop_R" in overrides:
                overrides["Prop_R"][fr] = idle_prop_local
            if fr == 0:
                spine1_q0, _ = world["Bip001 Spine1"]
                r_off0 = profile.r_wrist_offset
                if whip:
                    whip_base_local = q_rot(q_conj(spine1_q), v_sub(orig_rhand_p, spine1_p))
            dq_spine = q_mul(spine1_q, q_conj(spine1_q0))
            if steady_gun and idle_target_world is not None:
                r_target = (
                    v_add(spine1_p, q_rot(dq_spine, profile.r_wrist_offset)) if (push or swing) else idle_target_world
                )
                r_pole = profile.r_pole
            elif whip and whip_base_local is not None:
                cur_local = q_rot(q_conj(spine1_q), v_sub(orig_rhand_p, spine1_p))
                delta_local = v_mul(v_sub(cur_local, whip_base_local), WHIP_REACH_SCALE)
                off = v_add(profile.r_wrist_offset, delta_local)
                r_target = v_add(spine1_p, q_rot(dq_spine, off))
                r_pole = q_rot(dq_spine, profile.r_pole)
            else:
                r_target = v_add(spine1_p, q_rot(dq_spine, r_off0))
                r_pole = q_rot(dq_spine, profile.r_pole)
            l_pole = q_rot(dq_spine, profile.l_pole)

            if not right_only:
                orig_lhand_q, orig_lhand_p = world["Bip001 L Hand"]
                if base_is_idle:
                    l_grip = orig_lhand_p
                    grip_pole = q_rot(dq_spine, profile.l_pole)
                    w = _push_weight(fr, nf)
                    if push:
                        l_hit = v_add(world["Bip001 L UpperArm"][1], profile.push_wrist_offset)
                        hit_pole = profile.push_pole
                        l_target = tuple(l_grip[i] + (l_hit[i] - l_grip[i]) * w for i in range(3))
                    else:
                        l_hit = v_add(world["Bip001 L UpperArm"][1], profile.swing_wrist_offset)
                        bulge = math.sin(math.pi * w)
                        l_target = tuple(
                            l_grip[i] + (l_hit[i] - l_grip[i]) * w + profile.swing_arc_offset[i] * bulge
                            for i in range(3)
                        )
                        hit_pole = profile.swing_pole
                    l_pole = tuple(grip_pole[i] + (hit_pole[i] - grip_pole[i]) * w for i in range(3))
                else:
                    if whip and idle_hand_vec is not None:
                        hand_vec = v_add(idle_hand_vec, q_rot(dq_spine, profile.l_extra_offset))
                    else:
                        hand_vec = q_rot(q_tilt, v_sub(orig_lhand_p, orig_rhand_p))
                        hand_vec = v_add(hand_vec, q_rot(dq_spine, profile.l_extra_offset))
                    l_target = v_add(r_target, hand_vec)
                    if (push or swing) and idle_hand_vec is not None:
                        w = _push_weight(fr, nf)
                        grip_off = v_add(idle_hand_vec, profile.l_extra_offset)
                        l_grip = v_add(r_target, q_rot(dq_spine, grip_off))
                        grip_pole = q_rot(dq_spine, profile.l_pole)
                        if push:
                            l_hit = v_add(world["Bip001 L UpperArm"][1], profile.push_wrist_offset)
                            hit_pole = profile.push_pole
                            l_target = tuple(l_grip[i] + (l_hit[i] - l_grip[i]) * w for i in range(3))
                        else:
                            l_hit = v_add(world["Bip001 L UpperArm"][1], profile.swing_wrist_offset)
                            bulge = math.sin(math.pi * w)
                            l_target = tuple(
                                l_grip[i] + (l_hit[i] - l_grip[i]) * w + profile.swing_arc_offset[i] * bulge
                                for i in range(3)
                            )
                            hit_pole = profile.swing_pole
                        l_pole = tuple(grip_pole[i] + (hit_pole[i] - grip_pole[i]) * w for i in range(3))

            neck_q, _ = world["Bip001 Neck"]
            if not base_is_idle and abs(profile.clavicle_protract_deg) > 1e-6:
                q_clav_r_world = q_mul(
                    q_axis_angle((0.0, 0.0, 1.0), profile.clavicle_protract_deg),
                    world["Bip001 R Clavicle"][0],
                )
                local_q["Bip001 R Clavicle"] = (
                    q_norm(q_mul(q_conj(neck_q), q_clav_r_world)),
                    local_q["Bip001 R Clavicle"][1],
                )
                overrides["Bip001 R Clavicle"][fr] = local_q["Bip001 R Clavicle"]
            else:
                q_clav_r_world = world["Bip001 R Clavicle"][0]
            if not right_only:
                if not base_is_idle and abs(profile.clavicle_protract_deg) > 1e-6:
                    q_clav_l_world = q_mul(
                        q_axis_angle((0.0, 0.0, 1.0), -profile.clavicle_protract_deg),
                        world["Bip001 L Clavicle"][0],
                    )
                    local_q["Bip001 L Clavicle"] = (
                        q_norm(q_mul(q_conj(neck_q), q_clav_l_world)),
                        local_q["Bip001 L Clavicle"][1],
                    )
                    overrides["Bip001 L Clavicle"][fr] = local_q["Bip001 L Clavicle"]
                else:
                    q_clav_l_world = world["Bip001 L Clavicle"][0]

            if not base_is_idle:
                qu_r, qf_r, wf_r, wu_r, wrist_r, elbow_r, s_r = solve_arm(
                    q_clav_r_world,
                    world["Bip001 R Clavicle"][1],
                    "Bip001 R UpperArm",
                    "Bip001 R Forearm",
                    "Bip001 R Hand",
                    r_target,
                    r_pole,
                    local_q,
                )
                local_q["Bip001 R UpperArm"] = (qu_r, local_q["Bip001 R UpperArm"][1])
                hand_src_q = orig_rhand_q
                if (right_only or push or swing) and idle_hand_world_q is not None:
                    hand_src_q = q_mul(q_conj(q_tilt), idle_hand_world_q)
                qf_r_local, hand_r = set_tilted_hand(
                    hand_src_q,
                    q_tilt,
                    wu_r,
                    wf_r,
                    local_q["Bip001 R Hand"][0],
                    local_q["Bip001 R Hand"][1],
                )
                local_q["Bip001 R Forearm"] = (qf_r_local, local_q["Bip001 R Forearm"][1])
                local_q["Bip001 R Hand"] = hand_r
                overrides["Bip001 R UpperArm"][fr] = local_q["Bip001 R UpperArm"]
                overrides["Bip001 R Forearm"][fr] = local_q["Bip001 R Forearm"]
                overrides["Bip001 R Hand"][fr] = local_q["Bip001 R Hand"]

            if not right_only:
                qu_l, qf_l, wf_l, wu_l, wrist_l, elbow_l, s_l = solve_arm(
                    q_clav_l_world,
                    world["Bip001 L Clavicle"][1],
                    "Bip001 L UpperArm",
                    "Bip001 L Forearm",
                    "Bip001 L Hand",
                    l_target,
                    l_pole,
                    local_q,
                )
                local_q["Bip001 L UpperArm"] = (qu_l, local_q["Bip001 L UpperArm"][1])
                if (push or swing) and (base_is_idle or idle_lhand_world_q is not None):
                    grip_q = orig_lhand_q if base_is_idle else q_mul(dq_spine, idle_lhand_world_q)
                    w = _push_weight(fr, nf)
                    hit_q = orig_lhand_q
                    if w > 0.0:
                        fore = v_sub(wrist_l, elbow_l)
                        flen = math.sqrt(sum(x * x for x in fore))
                        if flen > 1e-5:
                            desired = tuple(x / flen for x in fore)
                            cur_axis = q_rot(orig_lhand_q, (1.0, 0.0, 0.0))
                            hit_q = q_mul(q_arc(cur_axis, desired), orig_lhand_q)
                    push_q = _nlerp_q(grip_q, hit_q, w)
                    qf_l_local, hand_l = set_hand_orientation(
                        push_q,
                        wu_l,
                        wf_l,
                        local_q["Bip001 L Hand"][0],
                        local_q["Bip001 L Hand"][1],
                    )
                else:
                    qf_l_local, hand_l = set_tilted_hand(
                        orig_lhand_q,
                        q_tilt,
                        wu_l,
                        wf_l,
                        local_q["Bip001 L Hand"][0],
                        local_q["Bip001 L Hand"][1],
                    )
                local_q["Bip001 L Forearm"] = (qf_l_local, local_q["Bip001 L Forearm"][1])
                local_q["Bip001 L Hand"] = hand_l
                overrides["Bip001 L UpperArm"][fr] = local_q["Bip001 L UpperArm"]
                overrides["Bip001 L Forearm"][fr] = local_q["Bip001 L Forearm"]
                overrides["Bip001 L Hand"][fr] = local_q["Bip001 L Hand"]

        for n, frames in overrides.items():
            idx = name_to_idx[n]
            prev_q = None
            for fr in range(nf):
                if frames[fr] is None:
                    continue
                q, _ = frames[fr]
                if prev_q is not None and sum(q[i] * prev_q[i] for i in range(4)) < 0.0:
                    q = tuple(-x for x in q)
                prev_q = q
                base = (idx * nf + fr) * 10
                rq = q_to_raw(q)
                anim["raw"][base:base + 4] = list(rq)
        write_anim(anim_path, anim)
        print("wrote", anim_path)


def generate_animations(zip_path, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    with zipfile.ZipFile(zip_path) as z:
        for profile in PROFILES:
            _generate_profile(z, out_dir, profile)
        generate_rifle_animations(z, out_dir)
