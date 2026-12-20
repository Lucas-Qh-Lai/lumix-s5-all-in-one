> [简体中文](./RELEASE_NOTES_V2.md) | **English**

# LUMIX S5 All-in-One V2 Release Notes (Archive)

> Historical archive for the earlier `V2` (`ABI v3`) architecture. For the current `v1.2.0` modular release, see [README.en.md](../README.en.md) and the [Install & Upgrade Guide](INSTALL_GUIDE.en.md).

## Highlights

1. **Safety & Loader Hardening** (`loader/s5_loader.c`, `loader/s5_mod_abi.h`)
   - **Cache Coherency**: Replaced clean-only D-cache ops with full `DCCIMVAC` (`c7,c14,1`) + SMP `ICIALLUIS` + `BPIALL`.
   - **Physical Key Entry**: Hooked non-leaf caller `0x06642F5C` without modifying leaf `0x066BFD22`.
   - **BootGuard (`0x07203000`)**: 2 consecutive incomplete starts of the same `S5_MOD.BIN` CRC32 trip automatic Safe Mode passthrough.
   - **Safe-Updater v2.1 Parity**: Enforces 3 pinned loaders, 54 protected `03_program.bin` regions, and 23 hard-locked partitions.
2. **Early 6-Page Control Center & `CcDiskCfg v5` (`128 B`)**
   - Unified initial Video, Photo/Computational, LUT/Film, Flash/Preview, Monitoring, and SD Power modules under a single zero-VFP runtime.
3. **Offline Verification**
   - Verified zero-VFP instructions via Capstone plus full static guards and QEMU offline gates.
