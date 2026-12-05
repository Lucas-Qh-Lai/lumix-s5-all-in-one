# DC-S5 V2 资源冲突矩阵与地址隔离清单

| 子系统 / 模块 | RAM / Cave 占用范围 | Firmware Hook 点 | 互斥关系与护栏说明 |
| :--- | :--- | :--- | :--- |
| **常驻 Loader (`s5_loader.c`)** | `0x070F8000..0x070FBFFF` (代码 `~2.1 KB`)<br>`0x070FC000..0x070FCFFF` (`S5ModTable` + `S5LoaderTelem @ 0x070FC050` + DMA `0x070FC400`) | `0x064759BE`, `0x064759C6`, `0x06642F5C`, `0x066BEEA6`, `0x068596AE`, `0x0686A074`, `0x066AE7C4`, `0x064C3CDA` | 全部在 `[0x06280000, 0x064759BE)` 外；`0x06642F5C` 为非叶子调用点（禁止直接改 `0x066BFD22`） |
| **热加载区 `S5_MOD.BIN`** | `0x07100000..0x071FFFFF` (`1 MB` 窗口，V2 占 `138 KB`) | 由 `mod_hook.h` 统一快照登记与回滚（`<= 256` 槽） | 启动前经过 Capstone 零 VFP 校验，入口受 `S5BootGuard @ 0x07203000` 连续 2 次失败熔断保护 |
| **状态与持久守卫** | `0x07200000..0x07203FFF` (`CcState 128B`, `LUT[100]`, `IO`, `0xBEEF`, `BootGuard @ +0x3000`, `HeapSentinel @ +0x3040`) | 无 | 避开旧版与 `CC_IO_BUF_ADDR (0x07201A00..0x072021FF)` 的任何重叠 |
| **视频表与码率池 (`mod_video.c`)** | `0x870DD200..0x870DD510` (UI/WL)<br>`0x08A6836C` (`<= 92` 项上限) | `0x06462C34/40`, `0x066931B8/D4`, `0x068261B6`, `0x066ACC9C`, `0x0664425C`, `0x0648B6BE`, `0x067E6DD8`, `0x069C0FC4..` | **禁止 `0x00EF/0x00F0` (5.4K OG)**；`91 MiB` HEVC 池红线锁死 `0x00ED/1058/1059 <= 200M`；**CinemaScope 与 OG 隔离** |
| **实时预览 `Fn2`** | `0x86370000..0x86377FFF`, `0x8F301014..37` | `0x866B1244`, `0x86805A4C` | 与 `FLASH120 @ 0x86805A5E` 相距 18B 零冲突；`mod_heap` 严禁触碰 `0x0F000000..0x0F2F0000` |
| **TTL + FLASH120 (`mod_ttl_flash.c`)** | `0x86378000..0x863786FF` | `0x064C9034..8F6`, `0x86805A5E`, `TBL0/TBL18` | **开 HSS 高速同步时务必关 `TTL` 优化**，避免过曝 |
| **MBURST v1.4 (`mod_ttl_flash.c`)** | `0x86378700..0x863788FF` (`MBURST_STATE @ 0x86378880`) | `0x06819028`, `0x066A29B4`, `0x066A28F0`, `0x067207F4`, `0x06720C46`, `0x066D1B92`, `0x067363DE`, `0x06710F66` | 仅在 M 档外闪就绪 + `FIRE_CFG` 有效时激活，与 `TTL`/`FLASH120`/`Fn2` 洞零重叠 |
| **Custom Sounds (`mod_extras.c`)** | `0x0F000000..0x0F2EFFFF` 音效池 | `0x06E35100` | `mod_addr_is_redline()` 永久拦截对此音频池的一切代码/堆写入 |
| **Menu Background (`MBG3`)** | `0x0726102E..0x07266C5E`, `0x87C10000` (PB3) | 6 处 PB1 UI Hook + 调色板 `[420..423]` | 与 `0x879F7900 pb3_stub` (`07_postboot3`) 相距 >2MB 零重叠 |
| **计算摄影 (`mod_photo.c`)** | `S5_MOD` 代码 + `0x063029D0` (CAS) | `0x066866F8` (`HHRS 0x501`), `0x06794B3E` (`LVCND`), `0x0671051A` (`TIMELAPS`), `0x0736368A` (`CN_LANG`), `0x067E077A`, `0x07F6163E` | **`0x502` 手持路径永久禁止**；`DualISO` 仅用 `LDREX/STREX` 改 `0x063029D0` `[7:4]/[15:12]` |
| **LUT 与格式 (`src/hook.c`, `mod_lut_ext.c`)** | `0x07200100` (LUT表), `0x07202200` (`0xBEEF`), `0x879F7900` | `0x068263CE` (`FMTFAC`), `0x866AE770` (防双叠) | **`Spektr [Beta]` 与 LUT 互斥**（开 Spektr 自动关 LUT 并弹底部黄色提示） |
| **SD 修复与监看 (`mod_sd_fix.c`, `mod_monitor.c`)** | 内部静态/Bank-0 `mod_heap` | `0x064BBE6A`, `0x063CA3AE`, `0x063E5EF4`, `0x0727BEC2` (`WFM`), `0x066C0D9C/113C` (`Shutoff`) | **严禁触碰 `0x063C1982`、严禁 `SDR104` 超频**；合幕保护仅在 `Switch OFF` 且电量 `>=6.8V` 触发 |
