import math

from .math3d import (
    q_arc,
    q_axis_angle,
    q_conj,
    q_mul,
    q_norm,
    q_rot,
    v_add,
    v_dot,
    v_len,
    v_mul,
    v_norm,
    v_sub,
)


def solve_arm(parent_q, parent_p, upper, forearm, hand, target, pole, local_q):
    qu0, tu0 = local_q[upper]
    qf0, tf0 = local_q[forearm]
    qh0, th0 = local_q[hand]
    s = v_add(parent_p, q_rot(parent_q, tu0))
    wu0 = q_mul(parent_q, qu0)
    e0 = v_add(s, q_rot(wu0, tf0))
    wf0 = q_mul(wu0, qf0)
    l1 = v_len(tf0)
    l2 = v_len(th0)
    st = v_sub(target, s)
    d = v_len(st)
    d = max(min(d, l1 + l2 - 1e-4), abs(l1 - l2) + 1e-4)
    u = v_norm(st)
    a = (l1 * l1 - l2 * l2 + d * d) / (2.0 * d)
    h = math.sqrt(max(l1 * l1 - a * a, 0.0))
    p_perp = v_sub(pole, v_mul(u, v_dot(pole, u)))
    if v_len(p_perp) < 1e-6:
        p_perp = (0.0, 0.0, -1.0)
    n = v_norm(p_perp)
    e = v_add(s, v_add(v_mul(u, a), v_mul(n, h)))
    d1 = q_arc(v_sub(e0, s), v_sub(e, s))
    qu = q_norm(q_mul(q_conj(parent_q), q_mul(d1, wu0)))
    wu = q_mul(parent_q, qu)
    elbow = v_add(s, q_rot(wu, tf0))
    wf_pre = q_mul(wu, qf0)
    wrist_pre = v_add(elbow, q_rot(wf_pre, th0))
    d2 = q_arc(v_sub(wrist_pre, elbow), v_sub(target, elbow))
    qf = q_norm(q_mul(q_conj(wu), q_mul(d2, wf_pre)))
    wf = q_mul(wu, qf)
    wrist = v_add(elbow, q_rot(wf, th0))
    return qu, qf, wf, wu, wrist, elbow, s


def set_hand_orientation(h_target, wu, wf, qh0, th0):
    q_base = q_mul(q_conj(wf), h_target)
    d = q_mul(q_base, q_conj(qh0))
    phi = 2.0 * math.atan2(d[1], d[0])
    roll = q_axis_angle((1.0, 0.0, 0.0), math.degrees(phi))
    wf_rolled = q_mul(wf, roll)
    qf_local = q_norm(q_mul(q_conj(wu), wf_rolled))
    qh_local = q_norm(q_mul(q_axis_angle((1.0, 0.0, 0.0), -math.degrees(phi)), q_base))
    return qf_local, (qh_local, th0)


def set_tilted_hand(orig_hand_q, q_tilt, wu, wf, qh0, th0):
    return set_hand_orientation(q_mul(q_tilt, orig_hand_q), wu, wf, qh0, th0)
