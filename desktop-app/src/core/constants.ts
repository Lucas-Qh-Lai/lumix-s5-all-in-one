export const OFFICIAL_S5_V29_SHA256 =
  "b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1";
export const OFFICIAL_S5_V29_SIZE = 90_238_464;

export const RESCUE_LEVELS = [
  {
    level: 1,
    titleZh: "控制中心「一键恢复原厂」",
    titleEn: "Control Center Reset-All",
    detailZh: "控制中心 第 6 页 →「恢复原厂全撤回」按 SET：纯 RAM 原子回滚所有动态钩子。",
    detailEn: "Control Center Page 6 -> Reset-All (SET): atomically restores all RAM hooks.",
  },
  {
    level: 2,
    titleZh: "无电脑物理脱卡恢复",
    titleEn: "SD Removal Safe Revert",
    detailZh: "关机拔出 SD 卡并删除/重命名 A:\\S5_MOD.BIN；系统连续 2 次异常也会自动熔断进 Safe Mode。",
    detailEn: "Remove SD card & delete S5_MOD.BIN (or trigger 2-boot Safe Mode circuit breaker).",
  },
  {
    level: 3,
    titleZh: "USB 服务模式降级恢复 (recover.py)",
    titleEn: "USB Service Downgrade (recover.py)",
    detailZh: "若无法进更新菜单，用服务模式连接后写 RAM 0x0200 与 bypass=1，不拔电池热更新官方 V2.90。",
    detailEn: "Connect in 04DA:2370 service mode, write RAM version=0x0200 + bypass=1, update V2.90.",
  },
  {
    level: 4,
    titleZh: "通道 4 冷插电池盲刷急救 (MC801.upd)",
    titleEn: "Channel-4 Cold-Battery Blind Flash (MC801.upd)",
    detailZh: "极端卡死救砖终极方案：制备根目录 MC801.upd → 拔电池 → 拨至自拍计时 → 电源先拨 ON → 按住 AF-ON+PLAY → 冷插电池自动盲刷。",
    detailEn: "Last-resort rescue: place MC801.upd on SD -> remove battery -> Self-Timer -> Power ON -> hold AF-ON+PLAY -> insert battery.",
  },
] as const;
