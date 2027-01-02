# Door Kickers 2 游戏内部机制记录

> 用途：汇总本项目已经查证的游戏内部接口、PDB 符号、动画机制和运行时行为，后续开发直接查本文，避免重复逆向。
>
> 维护约定：以后查实新的机制、符号或配置，直接追加到对应章节或新增章节，注明来源和日期；未经验证的推测必须明确标注“未验证”，不要写成结论。

## 环境与工具

- 主程序 / PDB：`DoorKickers2.exe`、`DoorKickers2.pdb`
- 当前 exe 文件版本：`1.0.16.0`（2026-12-31）
- 游戏数据目录：`<游戏安装目录>\data\animations\`
- 动画源压缩包：`data\animations\khm\data_store.zip`
- 模组设置：`%LOCALAPPDATA%\Packages\killhousegames.doorkickers2.sandbox\AC\KillHouseGames\DoorKickers2\dk2ml\dk2_retention\settings.ini`
- 模组日志：`%LOCALAPPDATA%\KillHouseGames\DoorKickers2\dk2ml\dk2ml.log`
- 当前上传目录：`%LOCALAPPDATA%\KillHouseGames\DoorKickers2\mods_upload\dk2_retention`
- 项目源码：`src\Plugin.cpp`、`src\game\Game.h/.cpp`、`src\gameplay\`、`src\line_of_fire\`

PDB 查询示例：

```powershell
llvm-pdbutil dump -publics '<游戏安装目录>\DoorKickers2.pdb' |
    Select-String -Pattern '关键词'
```

代码中共享的游戏绑定集中在 `src\game\Game.h`；所有游戏符号都按 PDB 名称解析，可选绑定使用 `dk2ml::Optional`，不写死偏移量。

## 已确认的 PDB 接口与字段

| 接口 / 字段 | 绑定 | 说明 |
| --- | --- | --- |
| `EquipmentHelpers::GetAnimationSet` | `EquipmentHelpers::GetAnimationSet` | 根据 `HashedString` 查找 `sAnimationSet`；插件用它查询 pistol 系和 `pistol_retention` 动画集 |
| `Entity_Client::ChangeAnimationSet` | `Entity_Client::ChangeAnimationSet` | 运行时切换实体的动画集；客户端每帧距离切换调用 |
| `Human_Client::SetAnimationSetFromEquipment` | `Human_Client::SetAnimationSetFromEquipment` | 客户端根据当前装备解析动画集；Hook 之一 |
| `Human_Client::Update` | `Fn<void(void*, int)>`（`?Update@Human_Client@@UEAAXH@Z`，VA `0x1400B8DB0`） | 每帧把 `m_sourceAimDirection` 与 `m_targetAimDirection` 插值到 `m_aimDirection`，随后调用 `Human_Client::UpdateAimDirection`；Pre Hook 覆盖瞄准方向 |
| `Human_Client.{m_aimDirection,m_sourceAimDirection,m_targetAimDirection}` | `Field<Vec3>`（偏移 824/940/952） | 水平瞄准方向，取 `x/z` 分量；`Update` 每帧把 `m_aimDirection` 向 `m_targetAimDirection` 插值，长枪 Auto 的立即方向判定优先读取 `m_targetAimDirection`；投降目标指向功能写入这三个字段 |
| `Human_Client::m_isAimingDownSights` | `Field<bool>`（Optional，偏移 1065） | ADS 状态；长枪 Auto 在 ADS 且 18m/±25° 瞄准锥内存在可通视活跃敌人时判定为交战中，回原版肩射 |
| `sAnimationSet.name` / `sAnimationSet.inherit` | `Field<HashedString>` | `sAnimationSet` 名称与继承集；结构 56 字节 |
| `Equipment_Template.name` / `animationSet` | `Field<HashedString>` | 装备模板名和动画集字符串；Hook 中临时改 `animationSet` 为 `pistol_retention`，调用后还原 |
| `Entity_Client.m_pAnimSet` | `Field<void*>` | 客户端当前动画集指针，用于判断是否处于本模组集合 |
| `Human_Client.m_pEquippedItem` | `Field<void*>` | 当前手持装备模板指针 |
| `Human_Client.{m_isSurrendered,m_isControlable}` | `Field<bool>` | 已投降或可控制的目标不再计入“周围其他敌对士兵”，但仍会像其他存活敌人一样在近距离触发收枪 |
| `Entity_Client.m_bHiddenInFOW` | `Field<bool>` | 战争迷雾中不可见的目标不计入收枪距离 |
| `GameCommon::HasLineOfSight` + `eCollisionFlags::COL_VISION_BLOCK` | `Fn<bool(const Vec3*, const Vec3*, float, const void*, uint32_t, bool)>` / `Enum` | 眼高 1.8m 到目标胸口 1.0m 的 360° 视线检查，隔墙目标不触发收枪 |
| `eHumanType::{HUMAN_GOODGUY,HUMAN_BADGUY}` | `Enum` | 仅对玩家小队生效，仅统计敌方人类；距离按水平面 `dx/dz` 计算，忽略楼层高度差 |
| `Human_Client::typeList` | `?typeList@Human_Client@@2V?$LinkedList@VHuman_Client@@@@A` | 客户端存活人类链表，配合 `LinkedList<Human_Client>::{head,next,owner}` 遍历 |
| `Entity_Common.{m_pTemplate,m_health,m_origin}` | `Field` | 读取模板、血量和位置 |
| `Human_Template::type` / `eHumanType::HUMAN_BADGUY` | `Field<int>` / `Enum` | 识别最近存活敌人（仅使用 `HUMAN_BADGUY`） |
| `HashedString` | 自定义结构 | 布局为 `{const char* m_pString; uint32_t m_hash; uint32_t pad;}`，16 字节；FNV-1a 32 位哈希；`pad` 实际语义未查证，插件构造/临时写入时统一置 0 |

## `.khm` 与动画集机制

- `.khm` 文件：header 为 `KHM\0` + u32 版本 `101`；随后 3 个空块标记字节、1 个 `has_anim` 字节，然后是 `num_nodes`（i32）、`start_t`（f32）、`end_t`（f32 位模式，按 i32 读取）、`num_frames`（i32），接着每个节点 4 字节 ID + 48 字节名字，最后是每节点每帧 10 个 float（四元数 x,y,z,w + 位置 x,y,z + 缩放/填充）。
- 生成器通过 `tools/retention_gen/khm.py` 读取/写入 `.khm`，保持 header、节点和尾部字节不变。
- `sAnimationSet`：56 字节；`CAnimationLibrary::MergeAnimationSetsXML` 解析 handle/name/inherit；`AnimSetInherit(child, parent)`（VA `0x14020d990`）先复制父级 bindings，再用子级同 handle 覆盖 `pAnimInfo`，因此子集覆盖父集有效。
- `CAnimationLibrary::MergeAnimationsXML`（VA `0x14020dd80`）解析 `<Event frame="N"/>`，写入 `sAnimationInfo+0x50`；`GetAnimationEventMsec`（VA `0x14020eec0`）按 handle 哈希查找 binding，`pAnimInfo` 为空返回 0。
- `Human_Server::SetEquippedItem` 调 `EquipmentHelpers::GetAnimationSet` 写入 `Human_Server+0x2b0`（服务端 `m_pAnimSet`）；客户端 `m_pAnimSet` 在 `Entity_Client+0x180`。
- `Human_Client::SetAnimationSetFromEquipment` 内部会内联解析动画集，不调用 `EquipmentHelpers::GetAnimationSet`；因此只 Hook `EquipmentHelpers::GetAnimationSet` 对客户端无效，需要 Hook `SetAnimationSetFromEquipment` 并临时改装备模板的 `animationSet`。
- 直接同名覆盖 `<AnimationSet name="pistol">` 无效（先到先得）；因此本模组使用新集合名 `pistol_retention`（classic）和 `pistol_retention_v2`（v2）等；2027-01-01 为避免多层 mod 内继承链导致句柄缺失，`animation_sets_retention.xml` 中所有集合均直接 `inherit="pistol"` 并显式写全全部 handle（含 `melee`），不再使用 `_base`/`_whip` 继承覆盖。`poseStyle` 仍支持 `v2`/`classic` 切换（默认 `v2`）；classic 集合与回退代码保留，v2 集合缺失时仍会回退 classic。
- 原版 `idle_low_rare_01..06` 待机/检视动画映射（`interact1..6`）在游戏内没有实际效果，已从生成器、动画 XML、动画集和资源文件中移除；这些 handle 回退继承原版 `pistol`。
- 投降目标瞄准抖动/突兀：`Human_Client::Update` 每渲染帧用 `m_sourceAimDirection`→`m_targetAimDirection` 插值到 `m_aimDirection`；只写 target 会与游戏每 tick 写入的 source 打架产生高频抖动，只写三者瞬间值又会跳变。现由插件维护每名队员的小型平滑状态，按约 0.22/帧向目标方向收敛，并把三个字段同时写成同一平滑值；退出时向捕获到的游戏自然瞄准方向平滑收敛后再释放，避免抖动和瞬间切换。
- 投降目标收枪条件：`NearestThreatDistSq` 对投降/可控制目标要求距离 `<= closeRangeSq` 且位于 `Entity_Common::m_forward` 正前方 ±20° 内，不使用退出滞回；转身或离开 2m 立即退出收枪姿态。目标类型不限 HVT：`Human_Client::m_isSurrendered` 或 `m_isControlable` 任一为真即可（Light Blind 等模组对普通士兵设置 `m_isSurrendered=true` 同样生效）。活跃敌人仍按原 2m/2.3m 滞回与不限朝向规则。
- 冲刺动画已全部移除，不再覆盖 `sprint` 句柄，也不生成任何冲刺 `.khm`，收枪集直接继承原版 `pistol` 的 `sprint`（`pistol_character_sprint_f`）。

## 原版动画资源

- 手枪动画定义在 `data\animations\animations_pistol.xml`，动画集 `pistol`（`inherit="rifle"`）定义在 `data\animations\animation_sets.xml`。
- 常用 handle：`idle/idle_low/idle_crouch/walk/walk_b/strafe_l/strafe_r/fire/fire_crouched/reload/reloadempty/sprint/opendoor/opendoor_l/opendoor_r/kickdoor/crouch_down/crouch_up/melee/interact1..6/...`。
- `pistol` 集未覆盖 `melee`，继承自 `rifle`（`rifle_character_hit` -> `rifle/hit_in_face.khm`，Event frame 7）。
- `pistol_character_reload` 使用 `pistol/reload_aim.khm`，`Event frame="0"`（弹匣掉落）；`pistol_character_doorkick` 使用 `pistol/door_kick.khm`，Event frame 22。
- 步枪/冲锋枪动画定义在 `animations_rifle.xml`，集合 `rifle` 的行走/蹲姿/冲刺等动画带 `human_lower_body.khm` 或 `human_lower_body_crouched.khm` 蒙版；长枪若生成新动画，XML 必须保留对应蒙版。

## 蹲姿相关逆向记录（功能已移除，未在游戏内验证）

- 蹲姿标志为 `Human_Server+0x1fc` 的 bit `0x20`（`ProcessCmdCrouchToggle` 切换该位；`Human_Server::m_isCrouched` 字段偏移 816/0x330 仅在少数 UI 函数读取）。
- `Human_Server::CmdQueueCrouch` VA `0x1402eb6d0`（符号 `?CmdQueueCrouch@Human_Server@@QEAAX_N@Z`，签名 this + bool）；调用点包括 `Activity_Engage::Update`（VA `0x1402bf580`，调用在 `+0xd7c/+0x146a/+0x1585`）、`BrainPlayer::Think`（VA `0x1402c84e0`，调用在 `+0x8f3`）、`ActionWP_Server::ActionCrouchToggle`、`ActionReload` 等。
- 曾尝试 Hook `CmdQueueCrouch`，仅拦截 `Activity_Engage::Update` 与 `BrainPlayer::Think` 内的 `crouch=false` 自动站起，但游戏内测试无效，且 `CmdQueueCrouch` 日志未触发；该功能已按用户要求完全移除。
- 相关函数：`AI::Human_TryShootingFirearm` VA `0x1402b5f50`；`AI::Human_GetLOS` VA `0x1402b4680`；`AI::GetTargetState` VA `0x1402b4a00`；`BrainNPC::Think` 在状态 `[brain+0x8][0x138]==2` 且蹲姿时跳过 `MoveApartFromOtherHumans` 调用，与开火限制无直接关系（未验证）。
- 结论：原版蹲姿禁枪的真正拦截路径未确认；不要再次基于未经验证的猜测做 Hook。

## 智能射界冲突处理（2026-12-31，代码保留、入口已移除，未启用）

- 2027-01-01：按要求移除该功能模块的全部运行时入口——`Hooks.cpp` 不再包含/调用 `LofInstallHook(api)`，`CMakeLists.txt` 不再编译 `src/line_of_fire/` 下源文件；源码仅保留在 `src/line_of_fire/` 备查，当前插件不包含该功能。以下记录保留供后续参考。
- 代码位置：`src/line_of_fire/`，按六层拆分：`LineOfFireBindings`（PDB 名称绑定/能力检查）、`LineOfFireSensor`（只读目标/视线/友军挡线感知）、`LineOfFirePolicy`（纯状态决策）、`LineOfFireAction`（写 waypoint）、`LineOfFireRuntime`（固定数组状态机/冷却/抢占）、`LineOfFireHook`（Hook 安装）。原接入方式为 `Hooks.cpp` 在非 `mode=off` 时调用 `LofInstallHook(api)`。
- 入口：Pre+Post Hook `Human_Server::Update`（`?Update@Human_Server@@UEAAXH@Z`），Pre 把 `this` 存入 `regs->scratch[0]`，Post 从 scratch 取 `Human_Server*`，通过 `Human_Server::m_pBrain`（`Field`）取脑对象，再通过 `AI::BrainPlayer::m_currentTarget`（`Field` 地址）取 `AI::sFirearmTarget` 的 `pHuman`；不修改原函数参数/返回值。最初使用 `AI::BrainPlayer::Think` Post Hook，但实机日志显示空闲站立的玩家单位未产生任何 line-of-fire 评估/动作日志（无法确认 `Think` 是否在无活动行为时被调用），2027-01-01 改为 `Human_Server::Update`，每 tick 对所有 server human 触发后再过滤 `HUMAN_GOODGUY`。另可选 Hook `Human_Server::OnPlayerRequestedWaypointCreation` 用于玩家新路径指令抢占时清除本模组状态（抢占路径上的降枪释放会调用 `Guard(false)`）。
- 所有游戏读写只使用 PDB 名称解析的 `dk2ml::Field/Fn/Enum/Global`：`AI::sFirearmTarget::pHuman`、`Human_Server` 的 `m_isSurrendered/m_isControlable/m_interactionEntityID/m_onActionWaypoint/m_pEquippedItem/m_waypoints`、`Entity_Common` 的 `m_pTemplate/m_health/m_origin`、`Human_Template::type`、`Equipment::m_state`、`LinkedList<Human_Server>` 的 `head/next/owner`、`Human_Server::IsMoving/CmdMovementIsStanding`、`Waypoints::Add`、`GameCommon::HasLineOfSight`、`eHumanType`/`eCollisionFlags`/`eEquipmentState` 枚举。没有使用数字结构体偏移、硬编码地址或手工布局。
- 判定逻辑：优先使用 `AI::BrainPlayer::m_currentTarget` 中的有效敌对目标（存活、`HUMAN_BADGUY`、非投降/非可控制）且 `GameCommon::HasLineOfSight` 世界视线通视时，扫描 `Human_Server::typeList` 中的非射击对象（队友、平民/人质、投降或可控制敌人）到射手—目标水平线段的投影与距离（阈值约 0.5m），命中则视为友军挡线；环境遮挡或无有效目标不触发侧移。若 `Human_TryShootingFirearm` 没有携带有效目标，则沿射手 `Entity_Common::m_forward` 水平方向扫描前方 12m、半径约 0.5m 的挡线非射击对象：若其后方仍存在通视的活跃 `HUMAN_BADGUY`，生成该目标并走 Case A；若后方不存在有效敌对目标（仅队友/不应射击对象），进入 Case B：对玩家小队队员调用 `Firearm::Guard(bool)`（`?Guard@Firearm@@QEAAX_N@Z`，PDB 公共符号）将其武器降为 Guarded；挡线清除后调用 `Guard(false)` 恢复，若武器原本已是 Guarded 则不标记为本模组修改，避免误恢复。非动作状态还通过 PDB 字段 `m_suppressionAmount`、`m_usingBlindfire` 避开压制/盲射状态；降枪请求若状态未变化需等待重试节流（约 30 think tick），不会每个评估 tick 连续调用 `Guard(true)`。
- Case A 动作：仅当射手存活、`HUMAN_GOODGUY`、未投降/可控制、非换弹（`FIREARM_STATE_READIED_TO_RELOADING/RELOADING/RELOADING_TO_READIED`）、无交互/动作 waypoint、`CmdMovementIsStanding` 且 `!IsMoving` 时触发；在目标连线两侧 0.65m/1.0m 找候选点，要求候选点对目标世界通视且连线无不应射击对象，再通过 `Waypoints::Add` 向 `Human_Server::m_waypoints` 追加一个短距离临时 waypoint。到达后重评，视线清除则交还原版开火；仍阻塞则换另一侧最多重试 1 次，之后进入约 300 个 Tick 的冷却并放弃。目标消失/环境遮挡/玩家下达新 waypoint 时立即清状态；不修改 ROE、目标优先级或强制开火。
- 性能与解耦：Runtime 仅在 `Human_Server::Update` Post 回调对 `HUMAN_GOODGUY` 评估（敌人只做一次类型过滤即返回），固定 16 槽位状态表，无动态分配/锁/每帧全体扫描；Idle 状态按约 6 次回调（每个单位独立计数）解流，较重扫描只在需要时执行；日志仅在首次评估/启动/完成/放弃/降枪/降枪跳过/绑定缺失输出。能力检查绑定在首次安装时缓存为布尔值，运行时不重复串联 `Resolved()`；挡线检测一次遍历同时计算挡线判定与避让方向。`OnFrame` 的 Auto 姿态判定已在 2027-01-01 改为每帧一次敌我快照供所有手枪队员复用，不再按队员分别遍历敌人列表（见下方“性能修复”）。
- 装备模板动画集临时改写安全性：`SetAnimationSetPre` 用有限深度栈（8 层）保存 `(模板, 原 HashedString)`，`regs->scratch[0]` 记录本次调用压栈槽位，Post 按槽位恢复；若嵌套调用导致 Post 被跳过或 Pre 异常，`OnFrame` 开头的 `HealStaleEquipAnimSets` 会恢复所有残留槽位，把模板动画集泄漏收敛到至多一帧。
- 侧移策略：候选点位于射手—目标连线左右两侧 0.65m/1.0m，需通过人体避让、射手→候选点世界视线、可选 `COL_MOVEMENT_BLOCK` 路径遮挡检查（该枚举可缺省，缺省时跳过）以及候选点→目标视线检查；主动侧移要求先观察到单位实际开始移动后才判定到达（3 次评估），从未开始移动超过 60 次评估视为超时，避免 waypoint 排队延迟导致误判到达；状态表满时先清理已不在 `Human_Server::typeList` 的旧槽位。
- 未验证/风险：`Waypoints::Add` 直接追加玩家单位 waypoint 的实际移动表现、网络同步、路径 UI 显示及玩家后续编辑行为未在游戏内验证；`Firearm::Guard(true/false)` 的 bool 语义（true=收枪、false=恢复 ready）及与原版开火状态机交互未在游戏内验证；`Human_Server::Update` Post Hook 对每 tick 的调用时机、`m_pBrain`/`m_currentTarget` 字段在运行时的有效性未在游戏内验证；友军挡线几何判定是离线替代实现，可能与原版 `Human_HasFriendliesInLOF` 的锥角/半径存在差异；候选点不做完整导航网格寻路校验，可能因地形/门/高低差导致追加的 waypoint 不可达；如实测出现不触发、移动异常或路径冲突，可先暂时移除 `Hooks.cpp` 中 `LofInstallHook(api)` 调用回退。

## 动画骨骼空间坐标（2026-12-31 从原版 `pistol/idle_aim.khm` 实测）

- 以 `Bip001 Spine1` 为原点：**+X 为角色左侧（右手侧为 -X）**，**-Y 为角色正前方**，**+Z 为上方**（不是常见的 Y-up）。
- 原版瞄准姿态佐证：`Bip001 Neck` 位于 `z=+0.307`，`Bip001 Pelvis` 位于 `z=-0.356`，`Bip001 Head` 位于 `z=+0.356`；双肩 `z≈+0.305`；原版双手向前伸出在 `y=-0.593/-0.658`，高度 `z≈+0.29`。
- 因此调整收枪手腕：往前送要减小 `y`（更负），抬高要增大 `z`；肘部 pole 向身体外侧/下方对应右手 `-X`、左手 `+X`、`z` 负方向。此前误把 `z` 当成了前后方向，导致“往外送”实际只是把手抬高。

## 已知未解决与踩坑

- **近战左手推挡 / 挥拳**：`melee` 的两个变体 `retention_melee_fist` 和 `retention_melee_whip` 不再使用 `pistol/hit_in_face.khm` 或 `pistol_shield/hit_in_face.khm`（避免代入原版受击/盾牌近战的躯干突进和额外挂点节点）；现在以各 profile 已生成的收枪待机 `idle_aim.khm` 前 21 帧为基底，只重写左臂（右上臂/前臂/手、躯干、头、腿与待机完全一致），时长沿用原版近战 0.667s，21 帧、XML Event frame 7 为命中帧。生成器重写左臂轨迹、右手保持收枪指向；2027-01-01 排查"像左手肘击"先后修正两处：① 旧参数推挡目标 `(0.02,-0.27,0.56)`、挥拳目标 `(-0.03,-0.18,0.44)` 前伸太短且过高，配以前向 pole，命中帧手腕在肘部后方约 0.15–0.19m；现改为**相对左肩**的推挡 `(-0.12,-0.46,0.03)` pole `(0.60,0.25,-0.60)`、挥拳 `(-0.20,-0.43,0.06)` 弧线 `(0.20,0.02,-0.02)` pole `(0.65,0.25,-0.50)`，命中及保持帧手腕领先肘部约 0.16–0.20m。② 旧实现命中帧直接沿用源动画左手旋转，离线检查显示手部局部 +X（拳面/指节方向）在世界空间指向侧后/上方，拳面没有朝前，视觉上仍是手腕/前臂领先；现改为将源手部旋转用最小弧旋转对齐到当前前臂方向（肘→腕），并保持起手/回握按 `tilt_roll_deg` 对齐待机握姿；命中帧拳面轴与前方夹角合理、指节领先手腕。`tools/retention_gen/validate.py` 每次生成后强制检查 6–9 帧手腕领先肘部、手部不过高、拳面朝前（`hand_axis.y <= -0.35`）且指节领先手腕 ≥2cm、并检查左右臂骨骼相邻帧四元数不发生符号翻转（负点积会让游戏插值把骨骼缩没/动画消失）；不通过则生成失败。同时 `animation_sets_retention.xml` 的所有动画集都直接 `inherit="pistol"` 并显式写全各 handle（含 `melee`），避免多层 mod 内继承链缺失 handle。
- **枪口指向投降目标**：已通过 `Human_Client::Update` Pre Hook 覆盖 `m_sourceAimDirection` / `m_targetAimDirection` / `m_aimDirection` 实现（5m 内无其他活跃敌人、2m 内有可见且通视的已投降[`m_isSurrendered`，含 Light Blind 致降的普通士兵]或可控制[`m_isControlable`，HVT 等]目标，且目标位于 `Entity_Common::m_forward` 正前方 ±20° 内时指向最近目标，水平朝向目标并叠加约 10° 向下俯仰，世界 `Y` 轴向上故 `dir.y<0`）；±20° 限制避免身体朝旧方向时只有手臂大幅扭向侧方目标，目标需接近当前身体朝向才会自动指枪。写入前先捕获游戏自身的瞄准方向作为退出回归目标，再以约 0.22/帧平滑插值，三个字段写同一值。相关字段与 `Human_Client::Update` 均声明为 optional，缺失或 Hook 安装失败时只禁用该可选功能、不阻断核心收枪姿态；未覆盖目标在身后或侧后方的场景；仍可能存在俯仰偏高/偏低或与玩家转向/射击指令、服务器同步的冲突，必要时可调整俯仰角或先移除该 Hook 回退。`.khm` 本身仍是静态动画，无法随目标方向转动。
- **长枪收枪**：已实现腰侧收枪（hip）与肩上架枪（port）离线资源与运行时接入，`rifleStyle=off|hip|port|random|auto` 默认 `off`，仅处理 `animationSet="rifle"` 的长枪；`random` 按单位固定随机选 hip 或 port。hip/port 已经游戏内观感调整；Auto 模式在 2027-01-02 多轮实测后仍在收尾，详见下方"长枪自动收枪"章节。
- `mod/mod.xml`：2027-01-01 起页面主体保持英文；顶部保留中文说明链接（指向仓库 README）与 `dk2_i18n` 汉化订阅提示，完整中英说明见仓库 README。

## 贴墙/门口收拢姿态与互动增强（2027-01-01）

- 设置项（`[retention]`）：`poseStyle=v2|classic`（恢复 classic/v2 切换）；`meleeStyle=random|fist|whip|off`；`meleeChance=0..100`（按队员稳定哈希选择自定义近战，100 为全部启用，非每次近战逐次抽签）；`postPushAim`、`wallCover`、`surrenderedAim`、`teammateClearance`、`debugLog` 布尔开关（true/false/1/0/on/off/yes/no），非法值回退默认，`mode=off` 仍为总开关。`debugLog` 默认 `false`，详细事件日志只在开启时输出，错误与警告始终输出。
- Modloader 设置页（2027-01-02 更新）：`Settings.cpp` 的 `RegisterSettingsOptions` 通过 `dk2ml` API v4 的 `AddOption` 注册全部数值/枚举/布尔设置（分组标题、模式、触发距离、退出滞回、姿态、近战、瞄准与让位、长枪收枪、Debug 日志），`onChange` 立即写回 `settings.ini` 对应键并刷新派生距离；同时提供“打开设置文件夹”和“重新加载设置文件”按钮，`excludeWeapons` 因 dk2ml 没有文本输入控件而保留在 `settings.ini` 手工编辑。插件初始化顺序为 `LoadSettings` 后、Hook 安装成功后注册；`AddOption` 缺失或单条注册失败只写日志，不影响收枪功能。
- 动画集拆分：`pistol_retention*_base` 不带 `melee` 覆盖，`pistol_retention*` 为显式覆盖 `melee` 的完整集；由于 2027-01-01 改为全部直接 `inherit="pistol"` 并写全 handle，`meleeStyle=off` 时通过 `_base` 集合继承原版 `pistol` 的近战动画而保留收枪姿态。
- 贴墙/门口收拢：新增生成 profile `LOCK_V2_COVER_PROFILE`（前缀 `v2c_`，v2 基础上右手更贴肋侧 `r_wrist_offset=(-0.125,-0.295,0.145)`、`r_pole=(-0.62,-0.10,-0.78)`、`tilt_roll_deg=38`），生成完整动画集 `pistol_retention_v2_cover` / `_cover_whip` / `_cover_base`（均为直接 `inherit="pistol"` 并显式写全 handle）。检测完全走 PDB 名称绑定：`?g_pGameCommon@@3PEAVGameCommon@@EA` 全局 -> `GameCommon::m_pPathfinder` -> `Pathfinder::LineHitsAny(?LineHitsAny@Pathfinder@@QEBA_NVVector2@@0I@Z)`，掩码用 `eCollisionFlags::COL_MOVEMENT_BLOCK`（=4），从角色水平位置向四个正交方向探测，进入半径 0.55m、退出半径 0.80m 带回差。**未验证**：`LineHitsAny` 的 mask 语义是否就是 `eCollisionFlags` 位、是否把门/家具/人计入、`Vector2` 布局（按 `{float x, y}` 传值）以及 `m_pPathfinder` 在游戏阶段中的有效性；任一绑定缺失或不适用时直接回退普通 v2/保持原版，不修改游戏状态。
- 投降目标多目标选择与队友让枪口：在原有 2m、前方 ±20°、5m 内无其他活跃敌对士兵、无退出滞回规则不变的前提下，目标评分改为 `水平距离(m) + 1.2 * 夹角(弧度)`，并保留当前目标直到新目标评分低于当前 85% 才切换，避免相近目标来回跳。瞄准时若 3m 内存在队友落在瞄准水平方向 ±22° 锥内且在前方，则通过现有 `AimBlendState` 将枪口平滑偏转 12° 远离该队友并额外下压到 -22°（保持 18 个渲染帧滞回后再恢复）；只改客户端瞄准方向，不改原版射击逻辑。
- 推开后指向：寻找过目标侧"压制"接口，PDB 中可见 `Human_Client::m_suppressionAmount`、`m_stunnedUntil`、`Human_Server::CmdQueueMeleeAttack`/`ProcessCmdMeleeAttack` 等，但没有找到可安全离线确认语义的"对敌人施加压制"动作接口，因此不直接写敌人抑制/眩晕等玩法字段（避免臆造玩法效果）。当前实现为客户端视觉/指向增强：Pre Hook `?CmdQueueMeleeAttack@Human_Server@@QEAAXI@Z`，先确认 server human 本身是 `HUMAN_GOODGUY`（避免敌人近战误触发），再用 `Entity_Common::m_id`（失败时用 0.6m 内最近玩家单位）把 server human 映射到 `Human_Client`；为避开近战动作本身（原版 `gameplay_settings\human_params.xml` 中 `meleeActionTimeMsec=490`、`meleeAttackCooldownMsec=1500`、`meleeKnockbackTimeMsec=1000`、`meleeKnockbackDistance=1.75`），按 `steady_clock` 延迟 520ms 后再开启 400ms post-push 窗口（取代此前按渲染帧计数的 30+24 帧，避免高帧率下提前覆盖近战动作），并额外通过 `Human_Client::m_currentCommand`（PDB 字段）+ `eHumanCommand::HUMAN_CMD_MELEE`（PDB 枚举）检查：若 post-push 延迟结束仍处于近战命令中则最多顺延 4 次（每次 50ms，超限则放弃该次后推瞄准）；`PostPushAimBusy` 覆盖的延迟/窗口期间暂停投降目标瞄准覆盖，并让 `OnFrame` 暂停切换动画集，避免换集打断近战动画；期间在 2.8m 内选择最近可见存活 `HUMAN_BADGUY`，用现有 `AimBlendState` 平滑把枪口指向其胸口高度，窗口结束或目标消失立即释放槽位并退回原有瞄准逻辑；`postPushAim=false` 时不安装该 Hook；若 `Human_Client::Update` 瞄准 Hook 未安装成功，则连近战排队 Hook 也不安装，避免残留半套状态。**未验证**：`m_id` 在 server/client 是否一致、`CmdQueueMeleeAttack` 是否在玩家近战排队时稳定调用、520ms/400ms 窗口与原版近战动作时长及不同游戏速度是否对齐；目标指针每帧重扫客户端列表，不保存跨帧实体指针。
- 设置项总览与旧功能兼容：默认 `poseStyle=v2`、`meleeStyle=random`、`meleeChance=100`，与旧版默认行为一致；除 `postPushAim` 外，新增强均默认开启，可通过设置逐项关闭回退。

## 性能修复：多手枪队员掉帧与动画集反复切换（2027-01-01）

- 触发场景：HRT 模组 FBI 小队 14 名队员默认全部使用手枪系动画集，只有这些单位会进入 dk2_retention 的手枪分支，因此出现“其他同人数步枪/冲锋枪队伍正常、FBI 小队明显掉帧”。旧实现每帧对每名手枪队员分别执行 `EachHuman` 全量遍历、最多 8 次 `GameCommon::HasLineOfSight` 和近身时每帧 4 次 `Pathfinder::LineHitsAny`。
- 动画集重置链（PDB/反汇编核实）：`Human_Client::OnNewStateReceived` 每个状态包调用 `Human_Client::SetAnimationSetFromEquipment`，并传入两个装备模板；原版在两者不同时会用 `%s_%s` 拼出组合动画集名（如 `pistol_shield` 一类）再查表并回退到单个集合。旧 Pre Hook 在 `eq1 && eq2 && eq1 != eq2` 时直接放行，原版会把客户端 `m_pAnimSet` 写回原版 `pistol`；随后 `OnFrame` 每帧发现 `StanceTierOfSet` 为 None，反复写 `stance none -> lock` / `stance set -> ...` 并调用 `Entity_Client::ChangeAnimationSet`。该函数在写入 `Entity_Client+0x180`（`m_pAnimSet`）后还会遍历动画绑定做重建（函数约 2.7 KB），14 名手枪队员每状态包重复调用会放大 CPU 开销。原版 `ChangeAnimationSet` 会直接保存传入的 `sAnimationSet*` 指针。
- 修复：`SetAnimationSetFromEquipment` Pre Hook 改用 OnFrame 缓存的姿态集合；当两个参数不同且 `arg1_arg2` 组合集存在（如 `pistol_shield`）时跳过；否则临时改写其中所有手枪系且未排除的装备模板的 `animationSet` 并压栈恢复，原版组合名查不到后会回退到已改写的单人集合，客户端 `m_pAnimSet` 不再被状态包重置。OnFrame 只在实际需要切换时调用 `ChangeAnimationSet`，日志按每名队员的期望姿态/集合变化输出，不再每帧刷屏。**未在游戏内实测**：新构建日志中应出现一次 `close-range retention swap active (...)`，可用于确认 Pre Hook 真正接管了状态包刷新。
- 每帧扫描优化：`RefreshFrameSnapshot` 每帧仅做一次 `EachHuman` 遍历，收集存活可见敌人（位置、投降/可控制标记）和存活友军位置到固定数组（上限 256 敌人 / 64 友军，超出截断）；`NearestThreatDistSq`、`SurrenderedAimDirection`、`PostPushAimDirection` 全部复用该快照，不再按每名手枪队员各自遍历人类链表。`SetAnimationSetPre` 不再重复做距离/视线/掩体扫描，直接读取 OnFrame 缓存的期望集合。
- 贴墙/门口检测缓存：`ShouldUseCoverStance` 记录每名队员上次检测位置，位置变化不超过 0.15m 时直接返回缓存的 `inCover`，不再静止或微小移动时每帧做 4 次 `LineHitsAny`；移动超过 0.15m 后仍按 0.55m/0.80m 滞回重新检测。**已知取舍**：静止不动时若门/掩体状态变化不会立即刷新，需要移动或重新进入姿态才更新（未在游戏内验证）。

## 长枪 CQB 收枪调研（2027-01-01，初始只读调研）

- 调研来源：`<游戏目录>\data\animations\animation_sets.xml`、`animations_rifle.xml`、`khm\data_store.zip`（`rifle/` 目录及 `animation_masks/`）以及 `data\equipment\*.xml`（只读检查）。
- 装备动画集分布：`animation_sets.xml` 中 `rifle` 继承 `default`，`pistol` 继承 `rifle`；抽查 `equipment\firearms_cia.xml` 等装备模板，长枪（步枪/冲锋枪）大多 `animationSet="rifle"`，部分霰弹枪/榴弹发射器等使用独立集（如 `shotgun_pump`、`shotgun_m1014`、`shotgun_breacher_pump`、`rpg26` 等）且大多继承 `rifle`。若做长枪收枪，需要在 `rifle` 之上新增独立 set（例如 `rifle_retention`）覆盖必要 handle，不能改名覆盖原版 `rifle`（先到先得）。
- `rifle` 集 handle 比 `pistol` 多：除 `idle/walk/walk_b/strafe_l/strafe_r/crouch/fire/reload/opendoor/opendoor_l/opendoor_r/kickdoor/kickdoor_l/kickdoor_r/melee` 外，还包含 `idle_low/walk_low/point_at_raised/point_at_lowered/raiseweapon/lowerweapon/blind_* /change_in/change_out/break_window/break_curtain/jump_over_obstacle/lean_left/lean_right` 等。
- 关键差异（`animations_rifle.xml`）：多数步枪瞄准/移动/开火/蹲姿/盲射动画带有 `<IK type="gunTwoHanded" elbowHeightAdjust="-0.12" />`（低位和部分动作为 `0.0` 或没有 IK）；走动/冲刺/横移使用 `human_lower_body.khm` 蒙版，蹲姿移动/蹲姿待机与蹲起过渡使用 `human_lower_body_crouched.khm` 蒙版；`rifle_character_reload` 没有 IK 标记；rifle 还有 `kickdoor_l/r`、`lean_left/right`、`look_left_right`、`jump_over_obstacle` 等额外动画。
- `data_store.zip` 中 `rifle/` 有 59 个条目（含目录，实际动画约 58 个，如 `rifle/idle_aim.khm`、`walk_front_aim.khm`、`walk_front_low.khm`、`crouch_idle.khm`、`crouch_walk.khm`、`door_open*.khm`、`door_kick*.khm`、`reload_aim.khm`、`fire_aim.khm`、`hit_in_face.khm`、`lower_weapon.khm`、`lean_left/right.khm`、`look_left_right.khm`、`jump_over_obstacle.khm` 等）；节点集合与手枪基本一致（44 个节点，含 `Prop_R`、`Bip001` 双臂/手指骨骼，无单独的长枪专用骨骼），武器视觉由 `Prop_R` 挂载。
- 对现有生成器的影响/风险（未验证）：当前 `tools/retention_gen/generator.py` 只重写手臂旋转并把右手腕拉到 `Spine1` 附近固定偏移，这是按单手手枪握持写的；长枪需要同时满足左手前握/护木、右手握把、枪托贴肩和枪身长度方向，且原版 `gunTwoHanded` IK 可能在运行时覆盖或混合手臂骨骼；蒙版必须按原版保留，否则下半身/上半身动画会撕裂；`Prop_R` 只有一把道具骨骼，长枪的枪口/枪托长度差异会放大穿模，不能直接套用手枪 `r_wrist_offset`；还需要处理 `lowerweapon/raiseweapon/lean/point_at` 等额外 handle 与换弹/开火事件帧。结论：需要单独设计双臂 IK/枪身姿态生成器与长枪专属 profile，并逐组处理动画集/蒙版/IK 覆盖后再实测，本次仅记录资料，不新增任何长枪资源或运行时代码。

## 长枪收枪实现：腰侧（hip）与肩上（port）（2027-01-01，离线生成、未实测）

- 设置与运行时：`[retention]` 的 `rifleStyle=off|hip|port|random`（后续新增 `auto`，见下方专节），默认 `off`；`hip` 启用 `rifle_retention_hip`，`port` 启用 `rifle_retention_port`，`random` 按单位用 `StyleBit(human, 3)` 固定选择 hip 或 port（port 集未加载时回退 hip）。总开关 `mode=off` 仍关闭所有收枪。仅对装备模板 `animationSet` 恰好为 `rifle` 的可控单位处理，复用 `RefreshFrameSnapshot` 与原有 2m 触发/0.3m 滞回；`shotgun_*`、`rpg*`、`crowbar` 等虽然继承 `rifle`，但不进入该分支。`SetAnimationSetFromEquipment` Pre Hook 按期望集合的 `rifle` 标志只临时改写同家族模板，恢复逻辑沿用现有保存栈；`AimUpdatePre` 的投降指向/推开后指向仍只作用于手枪。
- 动画集：`rifle_retention_hip` 与 `rifle_retention_port` 直接 `inherit="rifle"`。`hip` 覆盖 `idle`、`ready_weapon_hack`、`walk`、`walk_b`、`strafe_l/r`、`fire`、`idle_crouch`、`walk_crouch`、`walk_crouch_b`、`crouch_down/up`、`opendoor`、`opendoor_l/r`、`reload`、`reloadempty`。`port` 覆盖站姿/蹲姿的 `idle`、`ready_weapon_hack`、`walk`、`walk_b`、`strafe_l/r`、`fire`、`idle_crouch`、`walk_crouch`、`walk_crouch_b`、`crouch_down/up`；**不覆盖** `opendoor*` 与 `reload*`，开门时左手离枪、换弹时沿用原版抬枪动作（两者在原版就保持枪托在胸前安全位置）。`sprint`、`kickdoor*`、`melee`、`idle_low/walk_low` 等均继承原版。新动画定义在 `animations_retention.xml`，保留原版蒙版（站立 `human_lower_body.khm`，蹲姿/蹲起 `human_lower_body_crouched.khm`）、`speedSyncWithUnit`、反向 `speed` 和 `reload` Event frame 6。
- 生成器（`tools/retention_gen/rifle.py`）：以原版步枪源动画为基底，在角色空间围绕虚拟 `Prop_R` 对双手与枪械做刚体后收/下压/旋转，再解双臂 IK；手部朝向用 `set_hand_orientation` 将手腕扭转尽量分配给前臂滚转，保持双手相对 `Prop_R` 的握持关系。**刻意不写** `<IK type="gunTwoHanded" elbowHeightAdjust="-0.12" />`，因为手臂姿态已烘焙；若实测发现手臂/枪身姿态异常，优先排查是否与省略 IK 有关。
- 站姿参数：`HIP_PROFILE` Pitch 35°、Yaw 15°、偏移 `(0.02, +0.04, -0.14)`（+X 左、+Y 后、+Z 上），右肘极向量 `(-0.55, 0.55, -0.65)`、左肘 `(0.55, 0.35, -0.70)`；生成 `rifle_idle/walk_front/walk_back/walk_left/walk_right/fire`。原参数 Pitch 28° + 后收 `+0.16` 配合约 0.30m 枪托会把枪托末端推到胸骨后方（相对 Spine1 `y≈+0.06`），现已改为小幅后收并让枪口略向左偏，使枪托落在右肩前侧（`x≈-0.19, y≈-0.085, z≈+0.27`）。换弹单独用 `RELOAD_PROFILE`（Pitch 10°、Yaw 5°、偏移 `(0, +0.02, -0.06)`），避免原版抬枪过程中枪托转入右胸。开门三组只改右臂（Pitch 0°、Yaw 0°、偏移 `(-0.02, -0.03, -0.04)`），左侧原版开门动作保留，原因是原版 `door_open*` 枪口本就朝下，再下压会指地；旧偏移 `+0.10` 会把枪托推入胸口。
- 蹲姿修正：原版 `rifle/crouch_idle.khm` 与 `crouch_walk.khm` 原始数据没有 `Prop_R` 节点，且原始右手局部 +X（枪管方向）水平指向约左方 77°，并非正前；生成时按每帧右手枪管水平朝向做 Yaw 归正（转到 -Y），再套加 `CROUCH_PROFILE` Pitch 20°、Yaw 20°、偏移 `(-0.08, -0.04, +0.06)`、右肘 `(-0.50, 0.80, -0.30)`、左肘 `(0.56, 0.25, -0.72)`；枪托停在右侧腰肋外侧（`x≈-0.236`）。`crouch_transition.khm` 从站姿过渡到侧向蹲姿，生成时对 Pitch/Yaw/偏移和极向量按帧平滑混合，末端与蹲姿首帧一致，`crouch_down/up` 共用该文件。
- 肩上架枪（port）参数（按参考图跨胸高位：枪托压到右腰/右肋外侧，枪口斜向左上越过左肩，双手停在胸前，而不是把枪抬到肩上/头侧）：`PORT_PROFILE` Pitch -45°、Yaw 18°、偏移 `(0.02, -0.02, -0.04)`，右肘极向量 `(-0.60, 0.30, -0.70)`、左肘 `(0.50, 0.20, -0.75)`；相对最初跨胸版整体向右外移约 3–4cm、向前送约 4cm，使薄衣模型下枪托也脱离右肋/腋窝且枪身离开下巴（枪口约抬高 43°、向左 18°）。idle 帧枪托末端在右侧腰肋前外 `(-0.209, -0.188, +0.004)`，枪口轴 `(0.32, -0.66, +0.68)`，右手 `(-0.183, -0.362, +0.133)`、左手 `(0.018, -0.509, +0.412)`，两肘分别位于 `(-0.339, -0.156, +0.029)` 与 `(0.167, -0.415, +0.197)`；生成 `rifle_port_idle/walk_front/walk_back/walk_left/walk_right/fire`。蹲姿 `PORT_CROUCH_PROFILE` Pitch -40°、Yaw 40°、偏移 `(0.02, -0.12, +0.16)`，枪托停在 `(-0.225, -0.286, -0.185)`，枪口轴 `(0.53, -0.37, +0.76)`，右手 `(-0.143, -0.411, -0.027)`、左手 `(0.209, -0.488, +0.248)`。`port_transition` 从站姿 port 平滑混合到蹲姿 port（混合 Pitch/Yaw/偏移/极向量并叠加逐帧 Yaw 归正）。port 站姿离线残余手腕旋转约右手 68°/左手 14°，蹲姿右手约 17°/左手 33°；`opendoor*`、`reload*` 由 `rifle_retention_port` 直接继承原版。
- 离线校验：`make_retention.py` 生成后调用 `validate_rifle_files`，检查文件存在、数值有限、手臂四元数符号连续、站姿枪口朝前下、蹲姿枪口朝前不侧向、port 组枪口朝前上（`axis.z>0.45` 且 `axis.y<-0.25`）、双手间距合理，并按约 0.30m 枪托长度检查所有帧枪托末端不进入躯干包围盒（相对 Spine1：`x>-0.19` 且 `y>-0.045` 且 `-0.25<z<0.30` 判为穿模）；port 组另检查枪托/枪管线段到头部近似中心（Head 骨骼 + `(0.01, 0.01, 0.08)`）的最小距离不小于 0.12m。生成器对每帧手腕 IK 误差设 1e-3m 上限，当前全部通过（旧 hip 参数会在全部 13 个旧步枪文件上报枪托穿模）。**未验证推测**：省略 `gunTwoHanded` IK 后的实际观感、无 `Prop_R` 的蹲姿文件中武器是否按右手绑点正确跟随、实际不同长枪模型长度与枪托外形差异、高位 port 的左肘/头盔观感；以上均需游戏内实测，必要时优先用 `rifleStyle=off` 回退。

## 长枪自动收枪（rifleStyle=auto，2027-01-01 初版，2027-01-02 多轮游戏日志审查后调整，仍在收尾）

- 设置：`rifleStyle` 增加 `auto`，默认仍为 `off`；`mode=off` 仍整体关闭。仅对长枪分支生效（`IsRifleFamilyHashed` 且非手枪），手枪原有的 `mode`、`poseStyle`、`wallCover` 等逻辑不变。`hip`/`port`/`random` 旧选项保留原触发方式。
- 自动规则（2027-01-02 审查后重写，Auto 仍只作用于长枪）：**默认原版持枪**。按以下顺序取第一个命中的结果（每帧重新计算，无动作保持/无缓存惯性，条件消失立即回原版）：
  1. 正在开火/交战：`m_justFiredWeapon`、`m_usingBlindfire`、射击或压制命令、`g_closeExitSq` 内可通视活跃敌人，或 `m_isAimingDownSights` 且瞄准锥（18m、±25°）内有可通视活跃敌人 → 原版肩射。
  2. 近距离 `g_closeRangeSq`（默认 2m，已处于收枪姿态退出放宽到 `g_closeExitSq` 2.3m）内、正前方 ±20°（退出放宽到 ±30°）且可通视的已投降/可控制目标（HVT、Light Blind 致降士兵等）→ `rifle_retention_hip`（排在交战判断之后、队友/门/窗之前；ADS 本身不会阻止 HVT Hip）。
  3. 枪口方向 2m 内（退出滞回 2.2m）、横向 0.75m 走廊（退出 0.95m）内有队友：站姿 `rifle_retention_port`，蹲姿 `rifle_retention_hip`。
  4. 该单位名下有门/窗动作 waypoint（`ActionWP_Client::typeList` 中 `m_action.ownerId == Human m_id`，或 `m_action.origin` 距单位水平 ≤1.2m 且同层），且 `m_action.type` 属于门/窗/通过/等待/交互动作枚举；进入时方向以 `m_targetAimDirection` 优先（`m_aimDirection` 由 `Update` 插值会有转向延迟，再回退 `m_aimDirection`、`m_forward`）指向 marker，要求夹角 ≤90°（marker 就在脚下或已处于收枪姿态时不做朝向限制：处于收枪姿态后只要该 marker 仍存在/仍在 1.2m 内，手动转动不会取消）→ 站姿 Port，蹲姿 Hip（会被步骤 1 的开火/交战打断）。窗户类动作（`JUMP_THROUGH_WINDOW`/`WINDOW_CLEAR`）的 ActionWP 会在执行过程中短暂消失又出现（日志表现为 `stance set -> port (door-window)` 后几十毫秒 `stance clear -> vanilla (no-trigger)` 反复），因此对窗户 marker 额外记录按单位索引的位置锁存：每帧在优先级判断前刷新、只要人还在锁存位置水平 1.2m/同层内就持续刷新 `lastFrame`，marker 消失期间保持收枪（即使被开火/队友/HVT 分支打断或站桩持续很久也不会过期或被抢槽），离开范围才清除并恢复原版；门不受影响。不再用 `LineHitsAny` 四向贴墙/掩体探测，也不再因普通经过门窗或靠近墙面而切姿态。
  5. 其余原版。Auto 的蹲姿由 `Human_Client::m_isCrouched`（PDB 字段，非偏移位）区分；该字段缺失时 Auto 整体放弃并记录一次禁用日志。Auto 的方向判定统一优先使用 `Human_Client::m_targetAimDirection`（立即目标方向；`m_aimDirection` 由 `Human_Client::Update` 每帧从 source 向 target 插值，会造成转向触发延迟），缺失/零向量时回退 `m_aimDirection`、再回退 `m_forward`。Auto 切换日志（由 `debugLog` 控制）附带原因与队员信息：`stance set -> rifle_retention_port (teammate|hvt|door-window, human <id>, pos x,z)`；回原版时记录 `stance clear -> vanilla (firing/combat|no-trigger, human <id>, pos x,z)`。
- 调试日志：`debugLog` 设置项（设置页 Debug 分组，默认关闭，写入 settings.ini `[retention] debugLog`），参考 dk2-LightBlind 的 `DebugLog` 模式；关闭时只输出初始化/设置与错误警告，开启后额外输出姿态切换（含 human id、坐标、原因）、装备动画集替换、投降目标瞄准/后推瞄准激活等详细日志。
- 审查发现并移除的上一版错误（2027-01-02 游戏日志证据）：① `Human_Client::m_currentTarget`、`m_canHitTarget`、`m_isAimingManually` 在当前游戏构建中 `dk2ml` 解析失败（日志 `missing field`），相关判断已删除；② `NearCoverObstacleCached` 使用的 `Pathfinder::LineHitsAny` 语义/坐标一直未验证，实测表现为经过门窗离开范围后才切 Port、且不恢复原版，Auto 不再使用它（保留给原手枪 `wallCover` 旧功能）；③ `RifleAutoHold` 用 `m_currentCommand` 在开门/换弹/蹲起等状态跳过整帧更新，命令状态残留时会永久卡住收枪集，已整体移除；④ 原先把交战判断放在 HVT 判断前，导致瞄准 HVT 时不切 Hip、离开时状态变化才切，已调整优先级；⑤（2027-01-02 实测反馈）队友判断曾排在开火判断之前，导致枪口前有队友时即使正在开火也返回 Port/Hip、枪管朝上开火；现已把开火/交战提到第一优先级，并增加 ADS（`Human_Client::m_isAimingDownSights`，PDB 字段）且瞄准锥内存在可通视活跃敌人的交战判定，避免远距离持续交战在 `m_justFiredWeapon` 间隙被队友/门窗判定切回收枪。
- 门/窗动作标识的 PDB 名称（均为 optional，无数字偏移）：`ActionWP_Client::typeList`（`?typeList@ActionWP_Client@@2V?$LinkedList@VActionWP_Client@@@@A`）、`LinkedList<ActionWP_Client>::{head,next,owner}`、`ActionWP_Client::m_action`（按 PDB `sActionWP` 84 字节布局读取 `type/ownerId/origin`，`static_assert` 校验大小）、`eActionType::{ACTION_JUMP_OVER_OBSTACLE,ACTION_JUMP_THROUGH_WINDOW,ACTION_DOOR_KICK,ACTION_DOOR_OPEN,ACTION_DOOR_CLOSE,ACTION_CROWBAR,ACTION_DYNAMIC_HAMMER,ACTION_PICK_LOCK,ACTION_PICK_LOCK_MACHINE,ACTION_WINDOW_CLEAR,ACTION_BREACHER_SHOTGUN,ACTION_TEC_TORCH,ACTION_WAIT_FOR_GOCODE,ACTION_WAIT_FOR_SYNC,ACTION_INTERACT}`、`Entity_Common::m_id`。另使用 `Human_Client::{m_isCrouched,m_justFiredWeapon,m_usingBlindfire,m_isAimingDownSights}`、`eHumanCommand::{HUMAN_CMD_MELEE,HUMAN_CMD_SHOOT_FIREARM_PROJECTILE,HUMAN_CMD_SUPPRESSION}`；方向与友方/敌方快照复用已有绑定。
- 性能：ActionWP 链表每帧在 `RefreshFrameSnapshot` 中只遍历一次（上限 1024 节点），把所有门/窗动作 ownerId 去重存入固定 32 槽数组；Auto 每个长枪队员只做一次 ≤32 槽的 ID 匹配和 ≤64 友方的 2D 几何判断，不调用逐队友射线；交战状态先走 O(1) 字段（开火/盲射/射击命令）；需要扫描活跃敌人时合并为单次遍历，把 `g_closeExitSq` 内或（ADS 为真时）18m/±25° 瞄准锥内的活跃敌人按距离取最近最多 8 个，再统一调用 LOS（ADS 为假时不计算瞄准锥、也不增加候选）。HVT 视线只对 2m 内前向 ±20° 的已投降目标调用。无额外 `EachHuman`、无堆分配、无动作保持、无每帧日志。
- **未验证/待观察**：ActionWP 门/窗标记覆盖类型与 `ownerId`/`m_id` 对应关系已在多轮实机测试中基本可用，但非全部动作类型逐一确认；`m_isCrouched` 状态包刷新时序、2m/2.2m 与 0.75m/0.95m 走廊观感、离开后回原版的视觉衔接仍需继续观察；2027-01-02 最新的 `m_targetAimDirection` 立即方向修正、ADS 交战判定、迁到 `debugLog` 的详细日志与统一活跃敌人扫描尚未完成完整游戏内验证。异常时把 `rifleStyle` 切回 `off`/旧姿态即可回退原版。
