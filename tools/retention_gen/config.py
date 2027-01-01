import os
from dataclasses import dataclass, replace

_default_game_data = os.path.join(
    os.environ.get("ProgramFiles(x86)") or os.environ.get("ProgramFiles", ""),
    "Steam", "steamapps", "common", "DoorKickers2", "data",
)
GAME_DATA = os.environ.get("DK2_GAME_DATA", _default_game_data)
MOD_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

ANIMS = [
    # 源文件(在 data_store.zip 内), 输出名, 模式(full=双手收枪, right=只改右手保持收枪指枪/左手打, right_follow=右手跟随源动画/左手打, push=左手推挡, swing=左手挥拳)
    ("pistol/idle_aim.khm", "idle_aim.khm", "full"),
    ("pistol/walk_front_aim.khm", "walk_front_aim.khm", "full"),
    ("pistol/walk_back_aim.khm", "walk_back_aim.khm", "full"),
    ("pistol/walk_left_aim.khm", "walk_left_aim.khm", "full"),
    ("pistol/walk_right_aim.khm", "walk_right_aim.khm", "full"),
    ("pistol/fire_aim.khm", "fire_aim.khm", "full"),
    # 蹲姿收枪
    ("pistol/crouch_idle.khm", "crouch_idle_aim.khm", "full"),
    ("pistol/crouch_walk.khm", "crouch_walk_aim.khm", "full"),
    ("pistol/crouch_transition-x.khm", "crouch_transition_aim.khm", "full"),
    # 开门：左手做开门动作，右手持枪收在胸前；踹门：全身收枪仅腿部踹门
    ("pistol/door_open.khm", "door_open_aim.khm", "right_follow"),
    ("pistol/door_open_left.khm", "door_open_left_aim.khm", "right_follow"),
    ("pistol/door_open_right.khm", "door_open_right_aim.khm", "right_follow"),
    ("pistol/door_kick.khm", "door_kick_aim.khm", "full"),
    # 换弹：双手跟随收枪位置，左手保留原版相对枪身的换弹动作
    ("pistol/reload_aim.khm", "reload_aim.khm", "full"),
    # 近战：以各 profile 已生成的收枪待机为基底，只重写左臂，避免带入盾牌/受击动画的躯干动作
    ("pistol/idle_aim.khm", "melee_fist_aim.khm", "push_idle"),
    ("pistol/idle_aim.khm", "melee_whip_aim.khm", "swing_idle"),
]

WHIP_REACH_SCALE = 1.2


# 左手推挡：手腕目标相对左肩，以及推挡时的左肘朝向
PUSH_WRIST_OFFSET = (-0.12, -0.46, 0.03)
PUSH_POLE = (0.60, 0.25, -0.60)
PUSH_REACH_FRAME = 7
PUSH_HOLD_FRAME = 9
PUSH_RETURN_FRAME = 14

# 左手挥拳：向身侧划弧后打到胸前偏中线
SWING_WRIST_OFFSET = (-0.20, -0.43, 0.06)
SWING_ARC_OFFSET = (0.20, 0.02, -0.02)
SWING_POLE = (0.65, 0.25, -0.50)


@dataclass(frozen=True)
class PoseProfile:
    key: str
    file_prefix: str
    r_wrist_offset: tuple
    r_pole: tuple
    l_pole: tuple
    tilt_roll_deg: float
    tilt_yaw_deg: float
    tilt_pitch_deg: float
    clavicle_protract_deg: float
    l_extra_offset: tuple
    push_wrist_offset: tuple = PUSH_WRIST_OFFSET
    push_pole: tuple = PUSH_POLE
    swing_wrist_offset: tuple = SWING_WRIST_OFFSET
    swing_arc_offset: tuple = SWING_ARC_OFFSET
    swing_pole: tuple = SWING_POLE
    tilt_melee_grip: bool = False


# 原版收枪参数（classic，保留用于回退）
LOCK_PROFILE = PoseProfile(
    key="lock",
    file_prefix="",
    r_wrist_offset=(-0.095, -0.220, 0.105),
    r_pole=(-0.30, 0.00, -0.85),
    l_pole=(0.30, 0.00, -0.85),
    tilt_roll_deg=35.0,
    tilt_yaw_deg=0.0,
    tilt_pitch_deg=0.0,
    clavicle_protract_deg=10.0,
    l_extra_offset=(0.0, 0.0, -0.012),
)

# 防夺枪护位（v2）：双肩沿用原版，手枪向正前方送出，手肘保持自然打开
LOCK_V2_PROFILE = PoseProfile(
    key="tight",
    file_prefix="v2_",
    r_wrist_offset=(-0.100, -0.330, 0.150),
    r_pole=(-0.65, -0.12, -0.75),
    l_pole=(0.70, -0.10, -0.70),
    tilt_roll_deg=32.0,
    tilt_yaw_deg=0.0,
    tilt_pitch_deg=0.0,
    clavicle_protract_deg=0.0,
    l_extra_offset=(0.0, -0.015, 0.015),
    push_wrist_offset=PUSH_WRIST_OFFSET,
    push_pole=PUSH_POLE,
    swing_wrist_offset=SWING_WRIST_OFFSET,
    swing_pole=SWING_POLE,
    tilt_melee_grip=True,
)

# 贴墙/门口收拢姿态：沿用 v2 手臂与肩膀，右手更贴肋侧、枪口略内收
LOCK_V2_COVER_PROFILE = replace(
    LOCK_V2_PROFILE,
    key="cover",
    file_prefix="v2c_",
    r_wrist_offset=(-0.125, -0.295, 0.145),
    r_pole=(-0.62, -0.10, -0.78),
    tilt_roll_deg=38.0,
)

PROFILES = (LOCK_PROFILE, LOCK_V2_PROFILE, LOCK_V2_COVER_PROFILE)

PARENT = {
    "Bip001": None,
    "Bip001 Pelvis": "Bip001",
    "Bip001 Spine": "Bip001 Pelvis",
    "Bip001 L Thigh": "Bip001 Spine",
    "Bip001 L Calf": "Bip001 L Thigh",
    "Bip001 L Foot": "Bip001 L Calf",
    "Bip001 L Toe0": "Bip001 L Foot",
    "Bip001 L Toe0Nub": "Bip001 L Toe0",
    "Bip001 R Thigh": "Bip001 Spine",
    "Bip001 R Calf": "Bip001 R Thigh",
    "Bip001 R Foot": "Bip001 R Calf",
    "Bip001 R Toe0": "Bip001 R Foot",
    "Bip001 R Toe0Nub": "Bip001 R Toe0",
    "Bip001 Spine1": "Bip001 Spine",
    "Bip001 Neck": "Bip001 Spine1",
    "Bip001 L Clavicle": "Bip001 Neck",
    "Bip001 L UpperArm": "Bip001 L Clavicle",
    "Bip001 L Forearm": "Bip001 L UpperArm",
    "Bip001 L Hand": "Bip001 L Forearm",
    "Bip001 L Finger0": "Bip001 L Hand",
    "Bip001 L Finger01": "Bip001 L Finger0",
    "Bip001 L Finger0Nub": "Bip001 L Finger01",
    "Bip001 L Finger1": "Bip001 L Hand",
    "Bip001 L Finger11": "Bip001 L Finger1",
    "Bip001 L Finger1Nub": "Bip001 L Finger11",
    "Bip001 L Finger2": "Bip001 L Hand",
    "Bip001 L Finger21": "Bip001 L Finger2",
    "Bip001 L Finger2Nub": "Bip001 L Finger21",
    "Bip001 R Clavicle": "Bip001 Neck",
    "Bip001 R UpperArm": "Bip001 R Clavicle",
    "Bip001 R Forearm": "Bip001 R UpperArm",
    "Bip001 R Hand": "Bip001 R Forearm",
    "Bip001 R Finger0": "Bip001 R Hand",
    "Bip001 R Finger01": "Bip001 R Finger0",
    "Bip001 R Finger0Nub": "Bip001 R Finger01",
    "Bip001 R Finger1": "Bip001 R Hand",
    "Bip001 R Finger11": "Bip001 R Finger1",
    "Bip001 R Finger1Nub": "Bip001 R Finger11",
    "Bip001 R Finger2": "Bip001 R Hand",
    "Bip001 R Finger21": "Bip001 R Finger2",
    "Bip001 R Finger2Nub": "Bip001 R Finger21",
    "Bip001 Head": "Bip001 Neck",
    "Bip001 HeadNub": "Bip001 Head",
    "Prop_R": "Bip001 R Hand",
}
