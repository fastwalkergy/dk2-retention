import glob
import os

from .khm import all_world, frame_local, read_anim
from .math3d import q_rot, v_norm, v_sub


def validate_melee_files(out_dir):
    errors = []
    files = sorted(glob.glob(os.path.join(out_dir, "*melee_fist_aim.khm")) +
                   glob.glob(os.path.join(out_dir, "*melee_whip_aim.khm")))
    for path in files:
        anim = read_anim(path)
        names = {n: i for i, n in enumerate(anim["node_names"])}
        if anim["num_frames"] <= 9:
            errors.append("%s: too few frames (%d)" % (path, anim["num_frames"]))
            continue
        for bone in ("Bip001 L UpperArm", "Bip001 L Forearm", "Bip001 L Hand",
                     "Bip001 R UpperArm", "Bip001 R Forearm", "Bip001 R Hand"):
            if bone not in names:
                continue
            prev = None
            for fr in range(anim["num_frames"]):
                q, _ = frame_local(anim, names[bone], fr)
                if prev is not None and sum(q[i] * prev[i] for i in range(4)) < 0.0:
                    errors.append("%s: quaternion sign flip on %s at frame %d" % (path, bone, fr))
                prev = q
        for fr in (6, 7, 8, 9):
            world = all_world(anim, names, fr)
            elbow = world["Bip001 L Forearm"][1]
            wrist = world["Bip001 L Hand"][1]
            shoulder = world["Bip001 L UpperArm"][1]
            hand_q = world["Bip001 L Hand"][0]
            knuckle = world["Bip001 L Finger1"][1]
            # +X left, -Y forward, +Z up; strike hand must lead the elbow forward.
            forward_lead = elbow[1] - wrist[1]
            min_lead = 0.10 if fr == 7 else (0.03 if fr <= 8 else 0.02)
            if forward_lead < min_lead:
                errors.append("%s frame %d: wrist does not lead elbow (lead %.3f m < %.3f m)"
                              % (path, fr, forward_lead, min_lead))
            if wrist[2] - shoulder[2] > 0.22:
                errors.append("%s frame %d: wrist too high above shoulder (%.3f m)"
                              % (path, fr, wrist[2] - shoulder[2]))
            hand_axis = v_norm(q_rot(hand_q, (1.0, 0.0, 0.0)))
            knuckle_lead = wrist[1] - knuckle[1]
            if hand_axis[1] > -0.35:
                errors.append("%s frame %d: hand knuckle axis not pointing forward (dir %s)"
                              % (path, fr, tuple(round(x, 2) for x in hand_axis)))
            if knuckle_lead < 0.02:
                errors.append("%s frame %d: knuckles do not lead the wrist (lead %.3f m)"
                              % (path, fr, knuckle_lead))
    return errors
