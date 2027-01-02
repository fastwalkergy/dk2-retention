Workshop 更新日志（新条目置顶；中文在上、英文在下；只写用户可见变化）

---

更新于：2027 年 1 月 2 日

中文

- 模组更名为 Close Retention - CQB Stance（原 Close Retention - CQB Pistol Stance），同时涵盖手枪与长枪收枪。
- 新增长枪收枪姿态：腰侧 Hip、跨胸肩上 Port、按队员随机，以及长枪 Auto 自动姿态（仅适用于原版 rifle 动画集的步枪/冲锋枪）。
- 长枪 Auto 默认保持原版持枪，按枪口前队友、近距投降/可控制目标、门/窗动作标识切换 Hip 或 Port；开火或交战时恢复原版肩射。
- 新增调试日志开关（默认关闭），开启后在 dk2ml.log 输出姿态切换、触发原因与队员信息。
- 修复交战时仍切换高持枪、窗户标识短暂消失导致状态来回切换、转向时触发高持枪延迟等问题。
- 优化多手枪队员场景下的性能开销，减少每帧重复扫描、重复切换动画集和重复日志输出。
- 修复状态同步时手枪收枪动画集可能被反复重置的问题。

English

- Renamed the mod to Close Retention - CQB Stance (formerly Close Retention - CQB Pistol Stance), covering both pistol and rifle retention.
- Added rifle retention: waist-side Hip, shoulder-high cross-chest Port, per-trooper Random, and Auto mode for rifles/SMGs using the original rifle animation set.
- Rifle Auto stays vanilla by default and switches Hip/Port for a teammate in the muzzle lane, nearby surrendered/controllable targets and door/window action markers; it returns to vanilla shoulder aim when firing or engaging.
- Added a Debug logging switch (off by default) that writes stance transitions, trigger reasons and trooper info to dk2ml.log.
- Fixed high-ready firing in combat, stance flicker from transient window markers and trigger delay when turning.
- Reduced per-frame overhead with multiple pistol troopers by avoiding repeated scans, repeated animation-set refreshes and repeated log output.
- Fixed the pistol retention animation set being repeatedly reset during state updates.

