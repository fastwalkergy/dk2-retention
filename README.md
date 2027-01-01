# Close Retention - CQB Pistol Stance (dk2_retention)

Door Kickers 2 模组：让队员在近距离自动切换到**近身手枪收枪站姿**，并附带收枪版换弹、随机近战招式与投降目标枪口控制。由 dk2ml 原生插件在运行时切换动画集，**不覆盖武器模板、不改枪械数据和装备 XML**。

> **需要 Door Kickers 2 Modloader（dk2ml）**：<https://github.com/gabrweu/doorkickers-modloader/releases>。未安装 Modloader 时本模组不会加载；启用后必须完全退出游戏并重新启动（Mods 菜单里的重启选项不会加载 DLL 模组）。

## 中文

### 功能

- **2m 近身收枪站姿（v2）**：附近 2m 内出现可见且通视的敌人时，手枪收回到右手侧肋前并略微内倾，手肘自然放松、不改变双肩；退出距离带 0.3m 滞回，敌人离开后恢复原版持枪。
- **贴墙/门口收拢姿态**：处于收枪站姿且附近 0.55m 内存在墙体或门框阻挡时，切换到更贴肋侧、枪口略内收的收拢动画变体；离开约 0.80m 后恢复普通 v2，带回差避免门口抖动。
- **全套动作覆盖**：站立、移动、后退、横移、蹲姿、开关门/踹门、开火、换弹和近战都使用收枪动画；收枪版换弹保留原版动画事件。冲刺保持原版动画，不做修改。
- **随机近战招式**：左手使用推挡（`fist`）或挥拳（`whip`），右手、躯干和腿部保持收枪姿态，只有左臂做动作；可在设置中固定风格、调整触发概率或完全关闭自定义近战。
- **推开后指向**：对附近敌人下达近战时，短时间内让枪口继续保持指向最近的可见敌对目标；不修改敌人压制/眩晕等玩法状态。
- **投降目标枪口控制**：2m 内存在可见且通视、且位于角色正前方约 ±20° 范围内的已投降（包括被 Light Blind 等效果致降的普通士兵）或可控制敌人（HVT 等），并且周围 5m 内没有其他敌对士兵时，手枪会自动指向综合评分（距离 + 正对角度）最优的目标并略微下压；偏角超过 20° 或目标在身后/侧后方时不扭转身体，周围出现其他威胁时恢复正常指向。正对多个目标时带切换滞回，队友经过枪口前方约 3m/22° 范围时枪口会平滑下压并偏向一侧让开，队友离开后恢复。
- **收枪目标**：已投降或可控制目标只有在角色正前方约 ±20° 内且距离 2m 内才计入收枪触发；转身背对或离开 2m 会立即退出收枪站姿（对投降目标不使用退出滞回）。
- **不修改武器数据**：插件只替换运行时解析到的动画集，不修改武器模板、数值或装备 XML；盾牌+手枪等组合集不参与替换。
- **失败即保持原版**：动画集未加载或插件初始化失败时只记录日志，保持原版动画和射击行为（fail-open）。

### 设置

首次运行自动生成 `dk2ml\dk2_retention\settings.ini`，配置位于 `[retention]` 段：

| 键 | 默认值 | 说明 |
| --- | --- | --- |
| `closeRangeMeters` | `2.0` | 进入收枪站姿的距离（米），范围 0.1–15 |
| `rangeHysteresisMeters` | `0.3` | 退出收枪时的额外滞回距离（米），避免边界反复切换 |
| `mode` | `auto` | `auto` 按距离切换；`always`（别名 `preview`/`on`）固定收枪；`off`（别名 `disabled`）关闭全部效果 |
| `poseStyle` | `v2` | `v2` 或 `classic`，切换收枪动画风格（classic 保留作回退） |
| `meleeStyle` | `random` | `random` 随机；`fist`（别名 `left`/`push`）左手推挡；`whip`（别名 `right`/`swing`）左手挥拳；`off` 使用原版近战 |
| `meleeChance` | `100` | 0–100，按队员稳定选择的近战触发概率；100 保持全部启用 |
| `postPushAim` | `true` | 推开后短暂保持枪口指向 |
| `wallCover` | `true` | 贴墙/门口收拢姿态 |
| `surrenderedAim` | `true` | 投降目标枪口指向与队友让枪口总开关 |
| `teammateClearance` | `true` | 队友经过枪口时自动让开 |
| `excludeWeapons` | 空 | 按装备名排除，多个用 `|` 或 `;` 分隔 |

### 安装

1. 安装 [Door Kickers 2 Modloader（dk2ml）](https://github.com/gabrweu/doorkickers-modloader/releases)。
2. 订阅 Steam Workshop 版本，或把 `mod\` 内容与 `native\dk2_retention.dll` 放进 `%LOCALAPPDATA%\KillHouseGames\DoorKickers2\mods_upload\dk2_retention\`。
3. 在游戏 Mods 菜单启用 **Close Retention - CQB Pistol Stance**，然后**完全退出游戏并重新启动**。
4. 进入任务后，靠近敌人会自动切换到收枪站姿；需要关闭时把 `mode` 设为 `off`。

### 已知限制

- 仅处理玩家小队（`HUMAN_GOODGUY`）的手枪系武器；步枪、冲锋枪等长枪的收枪姿态尚未实现。
- 盾牌+手枪、`pistol_shield`、`shield`、`melee` 等组合动画集不参与替换。
- 投降目标枪口指向通过客户端瞄准方向实现；如果感到转向或手感异常，可先设 `mode=off` 对比，或反馈具体场景。
- 贴墙、极近距离、掩体后方及特殊姿势下可能出现轻微穿模，这是静态动画骨架姿势的固有局限。
- 贴墙/门口收拢姿态通过 PDB 寻路障碍查询判断附近遮挡，运行时语义和与门的交互尚未在游戏内实测；绑定缺失或不适用时自动退回普通 v2。
- 推开后指向只增强客户端枪口指向，不修改敌人的压制/眩晕或伤害状态。
- 长枪 CQB 收枪仅完成了只读调研，详见 `GAME_INTERNALS.md`，尚未实现。

### 从源码构建

需要 MSVC x64、CMake、Ninja 与 Python（用于重新生成动画资源）。

```powershell
python tools\make_retention.py     # 重新生成 mod\animations\khm\retention\*.khm
.\tools\build.ps1                  # Release 构建 -> build\dk2_retention.dll
.\tools\install.ps1                # symtest dry-run + 复制 mod\ 与 DLL 到 mods_upload\dk2_retention
.\tools\package.ps1               # 构建并打包到 dist\dk2_retention（含 SHA-256）
```

如果游戏或 Steam 不在默认路径，可在运行 `make_retention.py` 时加 `--data <游戏数据目录>`，或给 `install.ps1` 传入 `-GameDir <游戏目录>`（也支持 `DK2_GAME_DATA` / `DK2_GAME_DIR` 环境变量）。

### 实现说明

- 原生插件通过 `dk2ml` 的 PDB 符号/字段绑定读取玩家小队、手枪系动画集和敌人距离/视线，在 `Human_Client::SetAnimationSetFromEquipment` 与每帧事件中切换收枪动画集。
- 动画由 `tools/retention_gen/` 基于原版 `.khm` 重写手臂/手部骨骼生成；当前启用 `pistol_retention_v2` / `pistol_retention_v2_whip`（含 v2 专用的推挡/挥拳近战动画）以及贴墙收拢动画集 `pistol_retention_v2_cover*`，旧的 classic 资源与回退路径仍保留；`sprint` 句柄不再覆盖，沿用原版手枪冲刺。`tools/retention_gen/validate.py` 会在每次生成后检查近战命中帧手部是否领先肘部。
- 投降目标枪口指向在 `Human_Client::Update` 前把 `m_sourceAimDirection` / `m_targetAimDirection` / `m_aimDirection` 同步为同一个自平滑方向（进入和退出约 0.2/帧插值），既避免原版插值逐帧抖动，也避免瞬间跳变。
- 更详细的游戏内部机制与逆向记录见 [`GAME_INTERNALS.md`](GAME_INTERNALS.md)。

## English

A Door Kickers 2 mod that switches player troopers to a **close-quarters pistol retention stance** when hostiles are nearby, with retention reload animations, randomized melee styles, and surrendered-target muzzle control. A native dk2ml plugin swaps animation sets at runtime; weapon templates, stats and equipment XML are **never modified**.

> **Requires the Door Kickers 2 Modloader (dk2ml)**: <https://github.com/gabrweu/doorkickers-modloader/releases>. The mod will not load without it. After enabling the mod, quit the game completely and start it again; the restart option in the Mods menu does not load DLL mods.

### Features

- **2m close-retention stance (v2)**: when a visible enemy with clear line of sight is within 2m, the pistol is pulled back to the right side of the ribs with a slight inward tilt, relaxed elbows and unchanged shoulders. A 0.3m hysteresis keeps the stance stable, and the vanilla aim pose returns once the enemy leaves.
- **Wall and doorway compact stance**: while in the retention stance, a wall or doorway block within about 0.55m switches to a tighter gun-side hold with a slightly inward muzzle; it returns to normal v2 beyond about 0.80m with hysteresis so doorframes do not flicker.
- **Full moveset coverage**: idle, movement, backpedal, strafing, crouch, door open/kick, fire, reload and melee all use retention animations. Retention reload keeps the original animation events. Sprint uses the vanilla animation unchanged.
- **Left-hand melee variants**: the left hand performs a push-off (`fist`) or a swing (`whip`) while the right hand, torso and legs stay in the retention stance; the style, per-trooper trigger chance and an off switch are configurable.
- **Post-push aim follow-up**: after queuing melee on a nearby enemy, the muzzle briefly stays trained on the nearest visible hostile; this is a client aim enhancement and does not change enemy suppression, stun or damage state.
- **Surrendered-target muzzle control**: when a visible, line-of-sight surrendered enemy (including regular soldiers surrendered by effects such as Light Blind) or controllable enemy (HVT, etc.) is within 2m and within a ±20° front cone, and no other hostile trooper is within 5m, the pistol points at the best-scoring target (horizontal distance plus 1.2 × angle) with a slight downward pitch and target-switch hysteresis. If a teammate passes within about 3m inside a 22° cone around the muzzle line, the muzzle smoothly eases down and turns 12° away until the teammate clears.
- **Surrendered enemies and retention**: surrendered or controllable enemies count as retention triggers only within 2m and within the ±20° front cone; turning away or moving beyond 2m exits the stance immediately (no exit hysteresis for surrendered targets).
- **No weapon data changes**: the plugin only swaps the animation set resolved at runtime; weapon templates, stats and equipment XML are untouched. Shield+pistol and similar combined sets are skipped.
- **Fail-open**: if an animation set is missing or plugin initialization fails, the mod logs the issue and leaves vanilla animations and shooting behavior intact.

### Settings

On first run the mod creates `dk2ml\dk2_retention\settings.ini` with a `[retention]` section:

| Key | Default | Description |
| --- | --- | --- |
| `closeRangeMeters` | `2.0` | Distance that triggers the retention stance in meters (0.1–15) |
| `rangeHysteresisMeters` | `0.3` | Extra distance before leaving the stance (meters), avoiding flicker at the boundary |
| `mode` | `auto` | `auto` switches by distance; `always` (aliases `preview`/`on`) locks the stance; `off` (alias `disabled`) disables all effects |
| `poseStyle` | `v2` | `v2` or `classic` retention animation style (`classic` kept as fallback) |
| `meleeStyle` | `random` | `random`; `fist` (aliases `left`/`push`) left-hand push-off; `whip` (aliases `right`/`swing`) left-hand swing; `off` uses vanilla melee |
| `meleeChance` | `100` | 0–100 per-trooper custom melee chance; 100 keeps all enabled |
| `postPushAim` | `true` | Brief post-push muzzle aim follow-up |
| `wallCover` | `true` | Wall/doorway compact stance |
| `surrenderedAim` | `true` | Master switch for surrendered-target muzzle control and clearance |
| `teammateClearance` | `true` | Ease the muzzle away when a teammate passes |
| `excludeWeapons` | empty | Exclude by equipment name; separate multiple names with `|` or `;` |

### Installation

1. Install the [Door Kickers 2 Modloader (dk2ml)](https://github.com/gabrweu/doorkickers-modloader/releases).
2. Subscribe on Steam Workshop, or copy the contents of `mod\` and `native\dk2_retention.dll` into `%LOCALAPPDATA%\KillHouseGames\DoorKickers2\mods_upload\dk2_retention\`.
3. Enable **Close Retention - CQB Pistol Stance** in the in-game Mods menu, then **quit the game completely and restart**.
4. In a mission, approaching enemies switches to the retention stance automatically; set `mode` to `off` to disable all effects.

### Known limitations

- Only player troopers (`HUMAN_GOODGUY`) with pistol-family weapons are handled; retention stances for rifles and SMGs are not implemented yet.
- Combined sets such as shield+pistol, `pistol_shield`, `shield` and `melee` are skipped.
- Surrendered-target aiming works through the client aim direction; if turning or shooting feels wrong, set `mode=off` to compare, or report the exact situation.
- Some clipping can occur against walls, at extremely close range, behind cover or in unusual poses due to the static skeletal animation.
- The wall/doorway compact stance uses a PDB pathfinder obstacle query; its runtime semantics and interaction with doors are not yet verified in game. Missing or unsuitable bindings fall back to the normal v2 stance.
- Post-push aim only enhances the client muzzle direction; it does not modify enemy suppression, stun or damage state.
- Rifle/SMG CQB retention has only received a read-only investigation; see `GAME_INTERNALS.md`. It is not implemented.

### Building from source

Requires MSVC x64, CMake, Ninja and Python (for regenerating animation assets).

```powershell
python tools\make_retention.py     # regenerate mod\animations\khm\retention\*.khm
.\tools\build.ps1                  # Release build -> build\dk2_retention.dll
.\tools\install.ps1                # symtest dry-run + copy mod\ and DLL to mods_upload\dk2_retention
.\tools\package.ps1               # build and package to dist\dk2_retention (with SHA-256)
```

If the game or Steam is installed in a non-default location, pass `--data <game data dir>` to `make_retention.py`, or `-GameDir <game dir>` to `install.ps1` (the `DK2_GAME_DATA` / `DK2_GAME_DIR` environment variables are also supported).

### How it works

- The native plugin uses `dk2ml` PDB symbol/field bindings to read player troopers, pistol-family animation sets and enemy distance/line of sight, then swaps animation sets in `Human_Client::SetAnimationSetFromEquipment` and on the per-frame event.
- Animations are generated by `tools/retention_gen/` from vanilla `.khm` files, rewriting only arm/hand bones; melee variants derive from the generated retention idle and animate only the left arm. The active sets are `pistol_retention_v2` / `pistol_retention_v2_whip` plus the wall-cover sets `pistol_retention_v2_cover*`; the older classic resources and fallback path remain in the mod, and the `sprint` handle is left to the vanilla pistol sprint. `tools/retention_gen/validate.py` checks every generated melee animation to ensure the hand leads the elbow on the hit frames.
- Low-idle/inspect overrides (`interact1..6`) were removed because they had no visible effect in game; those handles fall back to the inherited vanilla `pistol` animations.
- Surrendered-target aiming writes the same smoothed direction into `m_sourceAimDirection` / `m_targetAimDirection` / `m_aimDirection` before `Human_Client::Update` to avoid both lerp jitter and instant snapping.
- See [`GAME_INTERNALS.md`](GAME_INTERNALS.md) for detailed reverse-engineering notes.

## Repository layout

- `mod/` — mod content: `mod.xml`, animation XML definitions and generated `.khm` files.
- `src/` — native dk2ml plugin source:
  - `Plugin.cpp` — plugin entry and initialization.
  - `game/Game.h/.cpp` — game types, hashing and dk2ml symbol/field bindings.
  - `gameplay/Settings.h/.cpp` — `settings.ini` parsing and filters.
  - `gameplay/Stance.h/.cpp` — animation-set selection, distance/hysteresis, aim direction.
  - `gameplay/Hooks.h/.cpp` — SetAnimationSetFromEquipment, per-frame update and `Human_Client::Update` hooks.
- `dk2ml/` — bundled dk2ml plugin API headers.
- `tools/` — build/install/package scripts and animation generator (`tools/retention_gen/`).

## Credits

- Mod, plugin code and generated animations by GYXS (孤影).
- Door Kickers 2 Modloader (dk2ml) API by gabrweu.
- Door Kickers 2 and its original animations belong to KillHouse Games.

## License

MIT — see [`LICENSE`](LICENSE).
