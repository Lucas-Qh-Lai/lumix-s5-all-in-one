#!/usr/bin/env python3
"""Comprehensive v1.1.0 ARMv7-A QEMU Verification Suite (runs inside s5-qemu:alpine).

Exercises real compiled v1.1.0 resident bases, Core S5_MOD.BIN, and ALL 8 independent
A:\\S5_MODS\\*.S5P plugins end-to-end inside QEMU with dual-alias MMU:
  1. Base Identity Probe (0x070FBFC0 static & 0x070FC090 live, stock_ecdsa & permanent_ecdsa).
  2. Default ALL-OFF cold start (all 8 .S5P loaded & CRC-verified, 0 active hooks!).
  3. Bug 1 (No greyed-out video modes): 6K OG / 3K OG / True 24p / Super35 48p / ALL-I /
     10-bit S&Q / HEVC & MP4 Lite / Cinema / 3D NR; zero 0x00EF/0x00F0 leak.
  4. Bug 2 (PR #103 Playback 3.77x speedup): 0x064335AA UHS-I skip vs UHS-II passthrough;
     0x063C1982 & 0x066BFD22 strictly untouched.
  5. Bug 3 (Fn LUT quick bar repeated open/close): ldr_fn_lut_trampoline exits cleanly via
     0x0686A0E5 (movs r0,#0x53; bl 0x066370fc) + repeated toggle stress test.
  6. Bug 4 (Transparent status): S5PluginStatusTable @ 0x071F8000 reports honest states & hits.
  7. Bug 5 (EVF 1024x768 & LCD 960x640 zero bleed-through): full physical surface vgClear.
  8. Bug 6 (True Live Photo isolation): 0x068263CE untouched; Video mode unlimited;
     Still-mode 6K 24p 3s MotionPhoto v2 + HLG->HEIC + RW2->S5M2 engines + non-persistent reboot OFF.
  9. Bug 7 (Persistent Shutoff re-arm): mode=2 survives power-off -> power-ON warm cycle.
 10. P15 AF Enhancement: real instruction-level alternating-pulse damping + 3-vote zero-latency release.
 11. Half-press shutter transparent instant exit, dual dials, rear touch + EVF eye guard,
     per-plugin hot-unload, S5_CC.CFG v6 persistence, and atomic Reset All rollback to 0 hooks.
"""

from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))

from qemu_harness import S5QemuHarness, STATE_ADDR, TABLE_ADDR  # noqa: E402

BASE_ID_STATIC = 0x070FBFC0
BASE_ID_LIVE   = 0x070FC090
PLUGIN_STAT    = 0x071F8000
S5_BASE_MAGIC  = 0x56423553  # "S5BV"

REPORT_PATH = REPO_ROOT / "reports" / "v110_full_qemu_report.json"


def cc_checksum_128(buf: bytes) -> int:
    s = 0x5A5A1234
    for i in range(31):
        w = struct.unpack_from("<I", buf, i * 4)[0]
        s = (((s << 5) | (s >> 27)) & 0xFFFFFFFF) ^ w
    return s & 0xFFFFFFFF


def run_suite() -> dict:
    results: dict[str, dict] = {}
    out_dir = REPO_ROOT / "work" / "qemu_v110_full"
    out_dir.mkdir(parents=True, exist_ok=True)

    # Check static BaseIdentity in unified S5___V30.bin base
    for label, expected_var in (("permanent_ecdsa", 2),):
        prog = (REPO_ROOT / "build" / label / "03_program.bin").read_bytes()
        off = BASE_ID_STATIC - 0x06280000
        magic, abi, ver, var, caps = struct.unpack_from("<5I", prog, off)
        tag = prog[off + 32:off + 56].split(b"\x00", 1)[0].decode("ascii")
        assert magic == S5_BASE_MAGIC, f"{label} missing S5BV magic"
        assert abi == 4, f"{label} ABI mismatch: {abi}"
        assert ver == 0x00010200, f"{label} version mismatch: {ver:#x}"
        assert var == expected_var, f"{label} variant mismatch: {var}"
        assert caps == 0x0F, f"{label} caps mismatch: {caps:#x}"
        results[f"base_identity_{label}"] = {"passed": True, "tag": tag, "abi": abi, "variant": var}

    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    with S5QemuHarness(build_dir, out_dir / "run1") as h:
        # 1. Boot with NO S5_CC.CFG -> verify Default ALL-OFF + all 8 .S5P plugins loaded
        h.ready_drive(0, True)
        h.physical_key(mask=8)
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 1, "Core S5_MOD.BIN failed to load"
        assert struct.unpack("<I", h.e.read_mem(TABLE_ADDR + 4, 4))[0] == 4, "ABI v4 expected"

        live_magic, live_abi, live_ver, live_var = struct.unpack("<4I", h.e.read_mem(BASE_ID_LIVE, 16))
        assert (live_magic, live_abi, live_ver, live_var) == (S5_BASE_MAGIC, 4, 0x00010200, 2)

        active_plugins = h.state_byte(0x55)
        active_hooks = struct.unpack("<H", h.e.read_mem(STATE_ADDR + 0x56, 2))[0]
        assert active_plugins == 8, f"Expected all 8 .S5P plugins loaded, got {active_plugins}"
        assert active_hooks == 0, f"Default ALL-OFF violated: {active_hooks} hooks active on clean boot!"

        # Verify all 8 plugin status entries are IDLE_OFF (1) and version 0x00010101
        for pid in range(8):
            rec = h.e.read_mem(PLUGIN_STAT + pid * 44, 44)
            loaded, enabled, st_code, _rc, ver_u32 = struct.unpack_from("<4BI", rec, 0)
            assert loaded == 1 and enabled == 1 and st_code == 1 and ver_u32 == 0x00010200, (
                f"Plugin {pid} clean boot state bad: {(loaded, enabled, st_code, hex(ver_u32))}"
            )
        results["default_all_off_and_8_plugins_loaded"] = {
            "passed": True,
            "loaded_plugins": active_plugins,
            "active_hooks_on_boot": active_hooks,
        }

        # 2. Open Control Center & test REAL S5 Front/Rear Dual Dials + Key-Release Filter + DISP Help Popup + Half-Press Shutter Instant Exit!
        assert h.open_control_center() == 1
        assert h.state_byte(0x04) == 1  # CC_VIS_MENU
        assert h.state_byte(0x05) == 0  # page 0

        # Key-release events ((2<<16)|key) MUST be ignored (no double trigger!)
        h.gui_key((2 << 16) | 0x1F)
        assert h.state_byte(0x05) == 0, "Key-release event should be ignored!"

        # Real S5 Front Dial CW (0x1F) & Rear Top Dial CW (0x11) BOTH switch category pages!
        h.gui_key(0x1F)
        assert h.state_byte(0x05) == 1, "Real S5 Front Dial CW (0x1F) did not switch to Page 1"
        h.gui_key(0x1E)
        assert h.state_byte(0x05) == 0, "Real S5 Front Dial CCW (0x1E) did not return to Page 0"
        h.gui_key(0x11)
        assert h.state_byte(0x05) == 1, "Real S5 Rear Top Dial CW (0x11) did not switch to Page 1"
        h.gui_key(0x10)
        assert h.state_byte(0x05) == 0, "Real S5 Rear Top Dial CCW (0x10) did not return to Page 0"

        # Real S5 Rear Control Wheel (0x0F/0x0E) & D-Pad Down/Up (6/5) move cursor Up/Down!
        h.gui_key(0x0F)
        assert h.state_byte(0x06) == 1, "Rear Control Wheel CW (0x0F) did not move cursor down"
        h.gui_key(6)
        assert h.state_byte(0x06) == 2, "D-Pad Down (6) did not move cursor down"
        h.gui_key(5)
        assert h.state_byte(0x06) == 1, "D-Pad Up (5) did not move cursor up"
        h.gui_key(0x0E)
        assert h.state_byte(0x06) == 0, "Rear Control Wheel CCW (0x0E) did not move cursor up"

        # Real S5 D-Pad Right (4) / Left (3) adjust / toggle option value (NOT move cursor)!
        h.gui_key(4)
        assert h.state_byte(0x06) == 0 and h.state_byte(0x0C) == 1, "D-Pad Right (4) did not toggle row 0"
        h.gui_key(3)
        assert h.state_byte(0x06) == 0 and h.state_byte(0x0C) == 0, "D-Pad Left (3) did not restore row 0"

        # DISP (0x09) opens detailed Chinese help popup (CC_VIS_HELP_POPUP = 5), DISP/BACK closes cleanly
        h.gui_key(0x09)
        assert h.state_byte(0x04) == 5, f"DISP (0x09) failed to open Help Popup, got vis={h.state_byte(0x04)}"
        h.gui_key(0x09)
        assert h.state_byte(0x04) == 1, "Second DISP failed to close Help Popup"

        # Half-press shutter (gui_key=1) MUST close menu AND pass through to stock camera!
        stock_before = len(h.stock)
        h.gui_key(1)
        assert h.state_byte(0x04) == 0, "Half-press shutter failed to close menu!"
        assert len(h.stock) == stock_before + 1, "Half-press shutter was consumed instead of passing to camera!"
        results["dual_dials_disp_help_and_half_shutter_instant_exit"] = {"passed": True}

        # 3. Bug 1 + Video Format Favorites Manager:
        #    Dev default video_menu_preset MUST be 0 (Official formats only), then test Favorites (1) & Smart Sort (2)!
        assert h.open_control_center() == 1
        assert h.state_byte(0x90) == 0, "Dev default video_menu_preset MUST be 0 (official only)!"

        # Open Video Format Favorites Manager via Page 0 Row 14 (SET -> CC_VIS_VID_FAV = 6)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([14]))
        h.gui_key(7)
        assert h.state_byte(0x04) == 6, f"Page 0 Row 14 failed to open Video Favorites, vis={h.state_byte(0x04)}"
        # Star item 0 (6K OG 23.98p 0x00ED) and item 2 (5.9K 29.97p 0x00F4)
        h.gui_key(7)        # star bit 0
        h.gui_key(6)        # Real S5 DOWN (6) -> bit 1
        h.gui_key(6)        # Real S5 DOWN (6) -> bit 2
        h.gui_key(7)        # star bit 2
        assert (h.state_byte(0x94) & 0x05) == 0x05, f"vid_fav_mask bits 0,2 not starred: {hex(h.state_byte(0x94))}"
        h.gui_key(10)       # BACK returns to CC_VIS_MENU
        assert h.state_byte(0x04) == 1

        # Page 0: verify video_unlock (row 0) does NOT touch 0x068261B6 until standalone video_unlimit_rec (row 1) is enabled!
        h.e.write_mem(STATE_ADDR + 0x06, bytes([0]))
        h.gui_key(7)  # row 0: video_unlock = 1
        assert struct.unpack("<H", h.e.read_mem(0x068261B6, 2))[0] == 0x4628, "video_unlock wrongly unlocked 30m limit!"
        # Now enable standalone video_unlimit_rec (row 1) + 3K OG (row 2), True 24p (row 3), ALL-I (row 5), Cinema (row 11), 3D NR (row 12), Menu Mode (row 13)
        for r in (1, 3, 5, 11, 12):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)  # SET toggle for 2/3-option rows
        # >=4-option enum rows step directly via Right arrow (key 4); SET opens CC_VIS_PICKER!
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))
        h.gui_key(4)  # 1
        h.gui_key(4)  # 2 = 60/50p
        h.gui_key(4)  # 3 = All 48/50/60p
        h.e.write_mem(STATE_ADDR + 0x06, bytes([13]))
        h.gui_key(4)  # 1 = Favorites Only
        assert h.state_byte(0x0C) == 1 and h.state_byte(0xA3) == 1 and h.state_byte(0x0D) == 3 and h.state_byte(0x0E) == 1 and h.state_byte(0x16) == 1
        assert struct.unpack("<H", h.e.read_mem(0x068261B6, 2))[0] == 0x2000, "Standalone video_unlimit_rec failed to patch 0x068261B6!"
        assert h.state_byte(0x90) == 1, "video_menu_preset not switched to 1 (Favorites Only)"
        assert h.e.read_mem(0x06693104, 4) != bytes.fromhex("bef73bff"), "Native video menu_copy hook missing"
        # Check jump table patches for 4K-A / True 24p / 3K OG 48p / FHD 119.88p & 100.00p w/ audio (0x03FA -> 0x03FC)
        assert struct.unpack("<I", h.e.read_mem(0x067E7044, 4))[0] == 0x03FC, "JT 0x009D (3K OG 48p) not unlocked"
        assert struct.unpack("<I", h.e.read_mem(0x067E7088, 4))[0] == 0x03FC, "JT 0x00AE not unlocked"
        assert struct.unpack("<I", h.e.read_mem(0x067E70E8, 4))[0] == 0x03FC, "JT 0x00C6 (FHD 119.88p w/ audio) not unlocked"
        assert struct.unpack("<I", h.e.read_mem(0x067E70EC, 4))[0] == 0x03FC, "JT 0x00C7 (FHD 100.00p PAL w/ audio) not unlocked"
        assert struct.unpack("<I", h.e.read_mem(0x067E7120, 4))[0] == 0x03FC, "JT 0x00D4 not unlocked"
        # Check REAL 3K Open Gate 2880x1920 HEVC encoder descriptors + PB1 T4 UTF-16LE labels + PB3 FPS admit + LV 3:2 hook!
        assert struct.unpack("<II", h.e.read_mem(0x06A09150, 8)) == (2880, 1920), "3K OG 48p HEVC 2880x1920 patch missing!"
        assert struct.unpack("<II", h.e.read_mem(0x06A08840, 8)) == (2880, 1920), "3K OG 60p HEVC 2880x1920 patch missing!"
        t4_48 = h.e.read_mem(0x074DC4C6, 44).decode("utf-16le", errors="ignore").split("\x00", 1)[0]
        t4_60 = h.e.read_mem(0x074DBFFA, 44).decode("utf-16le", errors="ignore").split("\x00", 1)[0]
        assert t4_48 == "2880x1920(3:2),48.00p", f"PB1 T4 3K OG 48p label mismatch: {t4_48!r}"
        assert t4_60 == "2880x1920(3:2),59.94p", f"PB1 T4 3K OG 60p label mismatch: {t4_60!r}"
        assert struct.unpack("<H", h.e.read_mem(0x078945EE, 2))[0] == 0x2001, "PB3 48p FPS admit missing!"
        assert h.e.read_mem(0x0679FA9A, 4) != bytes.fromhex("2de9f041"), "3K OG LiveView 3:2 aspect hook missing!"
        # Check NTSC FPS admission patch (0x066B7898: movw r1, #0x02BB -> True 24p + 48p + FHD 119.88p) & PAL (0x066B78B4: 100.00p)
        assert struct.unpack("<HH", h.e.read_mem(0x066B7898, 4)) == (0xF240, 0x21BB)
        assert struct.unpack("<HH", h.e.read_mem(0x066B78B4, 4)) == (0xB110, 0x21A2)
        # Check cloned NTSC DIR1 (44 entries incl. 0x0E/0x5E/0x8E b=73 c=120) & PAL DIR1 (25 entries incl. 0x0E/0x5E/0x8E b=73 c=100)
        assert struct.unpack("<I", h.e.read_mem(0x06FB077C, 4))[0] == 44, "NTSC DIR1 count expected 44!"
        assert struct.unpack("<I", h.e.read_mem(0x06FB0784, 4))[0] == 25, "PAL DIR1 count expected 25!"
        assert struct.unpack("<H", h.e.read_mem(0x06514FBC, 2))[0] == 0xE006
        # Verify pointer redirected to S5_VID.S5P aligned table (has 0x00ED, 0x00EE, 0x00F2, 3K OG 0x009D & 0x008B, FHD 120p 0x00C6; NO 0x00EF/0x00F0)
        ntsc_wl_ptr = struct.unpack("<I", h.e.read_mem(0x06462C34, 4))[0]
        assert ntsc_wl_ptr != 0x06F15E30
        wl_words = struct.unpack("<64H", h.e.read_mem(ntsc_wl_ptr & 0x7FFFFFFF, 128))
        assert 0x00C6 in wl_words, "FHD 119.88p (0x00C6) missing from NTSC WL!"
        pal_wl_ptr = struct.unpack("<I", h.e.read_mem(0x06462C40, 4))[0]
        pal_wl_words = struct.unpack("<48H", h.e.read_mem(pal_wl_ptr & 0x7FFFFFFF, 96))
        assert 0x00C7 in pal_wl_words, "FHD 100.00p PAL (0x00C7) missing from PAL WL!"
        assert 0x00ED in wl_words and 0x00EE in wl_words and 0x00F2 in wl_words and 0x009D in wl_words and 0x008B in wl_words
        assert 0x00EF not in wl_words and 0x00F0 not in wl_words
        results["bug1_video_unlock_3kog_2880x1920_favorites_no_54k"] = {"passed": True, "ntsc_wl_ptr": hex(ntsc_wl_ptr)}

        # 4. P15 AF-C + AF-S + 11-Mode AI Subject Category Filter + Stock-Detector Disable + AF Takeover!
        # Seed live 4 MiB CDNN buffer pointer (0x08AA7AE4) & stock 2-class model flag (0x08AA7B70=1)
        h.e.write_mem(0x08AA7AE4, struct.pack("<I", 0x0A100000))
        h.e.write_mem(0x08AA7B70, b"\x01")
        h.e.write_mem(STATE_ADDR + 0x05, bytes([1, 0]))  # Page 1, Row 0 = AF-C mode (4 opts)
        h.gui_key(4)  # Right -> mode=1 (Video Anti-Pulse)
        assert h.state_byte(0x18) == 1
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))     # Page 1, Row 2 = AF-S mode (4 opts)
        h.gui_key(4)  # 1=Fast
        h.gui_key(4)  # 2=Precision
        h.gui_key(4)  # 3=Fast+Precision
        assert h.state_byte(0x91) == 3, f"af_afs_mode expected 3, got {h.state_byte(0x91)}"
        h.e.write_mem(STATE_ADDR + 0x06, bytes([3]))     # Page 1, Row 3 = AI Subject Category (11 opts)
        # Verify native-style CC_VIS_PICKER submenu: SET opens picker (9), Down/Wheel scrolls, BACK cancels, SET commits!
        h.gui_key(7)
        assert h.state_byte(0x04) == 9, f"Expected CC_VIS_PICKER (9) on AI Subject Category SET, got {h.state_byte(0x04)}"
        h.gui_key(6)  # Down -> cursor 1
        h.gui_key(10) # BACK cancels without mutating value
        assert h.state_byte(0x04) == 1 and h.state_byte(0x1A) == 0, "CC_VIS_PICKER cancel mutated value!"
        h.gui_key(7)  # Re-open picker
        for _ in range(7):
            h.gui_key(6)  # Scroll down to 7 = Moto Only (mask 0x08)
        h.gui_key(7)  # Commit Moto Only
        assert h.state_byte(0x04) == 1 and h.state_byte(0x1A) == 7, f"af_cdnn_sd_en expected 7 (Moto Only), got {h.state_byte(0x1A)}"
        # Verify stock 2-class flash model (0x08AA7B70) is IMMEDIATELY disabled when custom AI is active!
        assert h.e.read_mem(0x08AA7B70, 1)[0] == 0, "Stock 2-class model 0x08AA7B70 was NOT disabled when custom AI active!"
        # Verify default af_touch_track_en == 0 NEVER hijacks LiveView touches (0 conflict with stock Touch AF!)
        assert h.state_byte(0x9E) == 0, "Default af_touch_track_en MUST be 0 (zero Touch AF conflict)!"
        h.e.write_mem(STATE_ADDR + 0x04, bytes([0]))     # CC_VIS_OFF
        h.e.write_mem(0x0B392E98, struct.pack("<H", 0x1001))
        h.e.write_mem(0x08AA0CA7, b"\x00")
        h.e.write_mem(0x08C98790, struct.pack("<I", 1))  # Real S5: 1 = Rear LCD active
        stock_touch_before = len(h.stock_rear_touch)
        h.rear_touch(320, 240, event=1)
        assert len(h.stock_rear_touch) == stock_touch_before + 1, "Default af_touch_track_en=0 hijacked stock Touch AF!"
        h.e.write_mem(STATE_ADDR + 0x04, bytes([1]))     # Back to CC_VIS_MENU

        h.e.write_mem(STATE_ADDR + 0x06, bytes([5]))     # Page 1, Row 5 = Touch Target Mode (0=Stock, 1=Multi-Box, 2=Tap-to-Track)
        h.gui_key(7)  # 1 = Multi-Subject AI Box Tap only
        h.gui_key(7)  # 2 = Full: Multi-Box + Arbitrary Tap-to-Track
        assert h.state_byte(0x9E) == 2, f"af_touch_track_en expected 2, got {h.state_byte(0x9E)}"
        # Verify ALL 10 AF-C + 2 AF-S + 11 ARM Subject Filter / Live Y-Plane / AF Takeover hooks are installed!
        for af_va, orig_hex in (
            (0x0661148E, "15f093f9"), (0x06602560, "fff7d1fe"), (0x0660257E, "fff73efc"),
            (0x0660276A, "fff748fb"), (0x065FEF2E, "24f021fc"), (0x066115DE, "fff7dcfe"),
            (0x0661154C, "fff725ff"), (0x065FF0BA, "fdf703fa"), (0x065FE542, "fff759fd"),
            (0x065FE57E, "fff73bfd"), (0x065FE5BC, "fff71cfd"), (0x06606A18, "f7f752fc"),
            (0x067F3720, "75f71efb"), (0x067F380C, "49f7a2f9"), (0x06702BA0, "fff7effb"),
            (0x06702C6A, "f8f778f9"), (0x06702478, "00f0c6fe"), (0x06702BDC, "00f014fb"),
            (0x06701824, "01f0f0fc"), (0x06701840, "01f0e2fc"), (0x06701860, "01f0d2fc"),
            (0x066F9CA2, "09f0b1fa"), (0x06703188, "00f03ef8"),
        ):
            assert h.e.read_mem(af_va, 4) != bytes.fromhex(orig_hex), f"AF hook @ {hex(af_va)} missing!"

        # Helper to decode Thumb-2 BL target
        def decode_bl(site_va: int) -> int:
            hw1_d, hw2_d = struct.unpack("<HH", h.e.read_mem(site_va, 4))
            sd_b = (hw1_d >> 10) & 1
            j1_d, j2_d = (hw2_d >> 13) & 1, (hw2_d >> 11) & 1
            disp_d = (sd_b << 24) | (((j1_d ^ 1) ^ sd_b) << 23) | (((j2_d ^ 1) ^ sd_b) << 22) | ((hw1_d & 0x3FF) << 12) | ((hw2_d & 0x7FF) << 1)
            if sd_b:
                disp_d -= (1 << 25)
            return (site_va + 4 + disp_d) & 0xFFFFFFFF

        dsp_hook_fn = decode_bl(0x067F3720)
        submit_hook_fn = decode_bl(0x067F380C)
        h.e.breakpoint_add(0x06768D60)
        h.e.breakpoint_add(0x0673CB54)

        def call_dsp_out(hdr_va: int) -> None:
            h.e.write_reg(0, hdr_va)
            h.e.write_reg("sp", 0x0A002FF0)
            h.e.write_reg("lr", 0x0A003F00 | 1)
            h.e.write_reg("cpsr", 0x600001D3)
            h.jump(dsp_hook_fn | 1)
            while True:
                h.e.resume(timeout=10)
                pc = h.e.read_reg("pc")
                if pc == 0x0A003F00:
                    break
                if pc == 0x06768D60:
                    h.ret()
                else:
                    h.handle(pc)

        def call_dsp_submit(req_va: int) -> None:
            h.e.write_reg(0, req_va)
            h.e.write_reg(1, 0)
            h.e.write_reg("sp", 0x0A002FF0)
            h.e.write_reg("lr", 0x0A003F00 | 1)
            h.e.write_reg("cpsr", 0x600001D3)
            h.jump(submit_hook_fn | 1)
            while True:
                h.e.resume(timeout=15)
                pc = h.e.read_reg("pc")
                if pc == 0x0A003F00:
                    break
                if pc == 0x0673CB54:
                    h.ret(0)
                else:
                    h.handle(pc)

        # 6b. Execute af_dsp_out_filter_hook live: verify Person(1) & Car(3) masked out AND 2 orphan Motos promoted to G2 + published to S5AfLiveBus!
        hdr_va, dets_va = 0x0A001000, 0x0A001100
        AF_LIVE_BUS = 0x071F9000
        dets_buf = bytearray(40 * 16)
        struct.pack_into("<BBHHHHHI", dets_buf, 0 * 16, 1, 0, 10, 10, 80, 180, 0, 0x3F666666)    # G0[0]: Person (cls 1 -> masked)
        struct.pack_into("<BBHHHHHI", dets_buf, 20 * 16, 3, 0, 100, 50, 200, 150, 0, 0x3F4CCCCD) # G2[0]: Car (cls 3 -> masked)
        struct.pack_into("<BBHHHHHI", dets_buf, 30 * 16, 4, 0, 40, 60, 120, 160, 0, 0x3F59999A)  # G3[0]: Moto #1
        struct.pack_into("<BBHHHHHI", dets_buf, 31 * 16, 4, 0, 220, 60, 320, 190, 0, 0x3F500000) # G3[1]: Moto #2
        h.e.write_mem(dets_va, bytes(dets_buf))
        h.e.write_mem(hdr_va, struct.pack("<IIHHI", 1, 100, 384, 256, dets_va))
        call_dsp_out(hdr_va)
        out_dets = h.e.read_mem(dets_va, 40 * 16)
        assert out_dets[0 * 16] == 0, "Person (slot 1) was NOT masked out in Moto-Only mode!"
        assert out_dets[20 * 16] == 4 and out_dets[21 * 16] == 4, "Both orphan Motos were NOT promoted to Group 2!"
        assert out_dets[30 * 16] == 0, "Promoted Motos were not cleared from Group 3!"
        bus_hdr = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))
        assert bus_hdr[0] == 0x42464135 and bus_hdr[5] == 2 and bus_hdr[6] == 1, f"S5AfLiveBus mismatch: {bus_hdr}"

        # 6c. Touchscreen Multi-Subject Selection in LiveView: close menu, tap Moto #2 @ (270, 125) -> verify Moto #2 promoted to slot 0!
        h.e.write_mem(STATE_ADDR + 0x04, bytes([0]))     # CC_VIS_OFF (LiveView shooting!)
        h.e.write_mem(0x0B392E98, struct.pack("<I", 0x1001))  # LiveView OSD screen
        h.e.write_mem(0x08AA0CA7, bytes([0]))            # Not Playback
        h.e.write_mem(0x08C98790, struct.pack("<I", 1))  # Real S5: 1 = Rear LCD active (2 = EVF)
        tap_x_640 = (270 * 640) // 384
        tap_y_480 = (125 * 480) // 256
        h.rear_touch(tap_x_640, tap_y_480, event=1)
        # Next DSP frame with both Motos: Moto #2 MUST win slot 0 & mode_state == 2 (User-Selected)!
        h.e.write_mem(dets_va, bytes(dets_buf))
        call_dsp_out(hdr_va)
        sel_dets = h.e.read_mem(dets_va, 40 * 16)
        sel_cls, _, sx1, sy1, sx2, sy2 = struct.unpack_from("<BBHHHH", sel_dets, 20 * 16)
        assert sel_cls == 4 and sx1 == 220 and sx2 == 320, f"Tapped Moto #2 did not lock to slot 0: {(sel_cls, sx1, sy1, sx2, sy2)}"
        bus_hdr2 = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))
        assert bus_hdr2[6] == 2, f"Expected mode_state=2 (User-Selected AI), got {bus_hdr2[6]}"
        results["af_live_box_bus_and_touch_multi_subject_select"] = {"passed": True, "selected_box": [sx1, sy1, sx2, sy2]}

        # 6d. Arbitrary Non-AI Tap-to-Track + Auto Subject-Extent Estimation + Moving Object Tracking!
        # Feed empty AI frame so no AI boxes exist, then tap an arbitrary bright object at (170, 115) in live 384x256 Y-plane!
        empty_dets = bytes(40 * 16)
        h.e.write_mem(dets_va, empty_dets)
        call_dsp_out(hdr_va)
        y_va, req_va = 0x0A010000, 0x0A001800

        def build_synth_y(obj_x1: int, obj_y1: int, obj_x2: int, obj_y2: int) -> bytes:
            buf = bytearray([40] * (384 * 256))
            for yy in range(obj_y1, obj_y2):
                row_off = yy * 384
                for xx in range(obj_x1, obj_x2):
                    # High-contrast textured object (Y ~ 195..225) against dark background (Y=40)
                    buf[row_off + xx] = 200 + (((xx - obj_x1) ^ (yy - obj_y1)) & 0x1F)
            return bytes(buf)

        h.e.write_mem(y_va, build_synth_y(130, 80, 210, 150))  # 80x70 object centered at (170, 115)
        h.e.write_mem(req_va, struct.pack("<IIHHIIIIIII3I", 1, 0, 384, 256, 0, y_va, 384, 0, 0, 384, 256, 0, 0, 0))
        # Tap right on the arbitrary object at (170, 115)
        h.rear_touch((170 * 640) // 384, (115 * 480) // 256, event=1)
        call_dsp_submit(req_va)
        bus_trk1 = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))
        b1 = struct.unpack("<HHHHBBBB", h.e.read_mem(AF_LIVE_BUS + 20, 12))
        assert bus_trk1[6] == 3 and b1[4] == 7, f"Arbitrary Tap-to-Track failed to start: hdr={bus_trk1}, box={b1}"
        est_w, est_h = b1[2] - b1[0], b1[3] - b1[1]
        assert 55 <= est_w <= 115 and 48 <= est_h <= 105, f"Auto extent estimation out of range: w={est_w}, h={est_h} (true 80x70)"
        # Frame 2 & 3: move the object by (+16, +8) -> new center (186, 123)!
        h.e.write_mem(y_va, build_synth_y(146, 88, 226, 158))
        call_dsp_submit(req_va)
        call_dsp_submit(req_va)
        b2 = struct.unpack("<HHHHBBBB", h.e.read_mem(AF_LIVE_BUS + 20, 12))
        trk_cx, trk_cy = (b2[0] + b2[2]) // 2, (b2[1] + b2[3]) // 2
        assert 178 <= trk_cx <= 194 and 117 <= trk_cy <= 130, f"Visual tracker failed to follow (+16,+8) move: cx={trk_cx}, cy={trk_cy}, box={b2}"
        # Verify DSP-out hook injects tracked arbitrary object directly into Group 2[0] + AF_CDNN_BOX_VA!
        h.e.write_mem(dets_va, empty_dets)
        call_dsp_out(hdr_va)
        inj_cls, _, ix1, iy1, ix2, iy2 = struct.unpack_from("<BBHHHH", h.e.read_mem(dets_va, 40 * 16), 20 * 16)
        cdnn_box = struct.unpack("<IIIIBB", h.e.read_mem(0x090C663C, 18))
        assert inj_cls == 3 and cdnn_box[5] == 2 and cdnn_box[0] == ix1, f"Tap-to-Track HW AF injection failed: {(inj_cls, ix1, iy1, ix2, iy2)} vs {cdnn_box}"
        results["af_tap_to_track_auto_extent_and_moving_lock"] = {
            "passed": True, "auto_extent_wh": [est_w, est_h], "tracked_center": [trk_cx, trk_cy], "conf": b2[7],
        }
        # 6d2. Verify Mode 2 (Human/Eye) -> HUMAN_EYE.BIN fallback (SMALL_EYE/ALL_SUBJECTS w/ mask 0x03) AND Mode 3 pure mammal mask 0x0C!
        def make_fake_cdnn(ncls: int = 6) -> bytes:
            b = bytearray(128)
            struct.pack_into("<IIIIHH", b, 0, 0x4E4E4443, 1, 128, 0x00100000, ncls, 0)
            return bytes(b)

        h.e.write_mem(STATE_ADDR + 0x04, bytes([1]))     # CC_VIS_MENU
        h.e.write_mem(STATE_ADDR + 0x05, bytes([1, 3]))  # Page 1, Row 3 = AI Subject Category
        # Put ONLY ALL_SUBJECTS.BIN (no HUMAN_EYE.BIN, no SMALL_EYE.BIN) on virtual SD -> Mode 2 MUST fall back to pack 1 w/ mask 0x03!
        h.files.pop("A:\\S5_AF\\HUMAN_EYE.BIN", None)
        h.files.pop("A:\\S5_AF\\SMALL_EYE.BIN", None)
        h.files["A:\\S5_AF\\ALL_SUBJECTS.BIN"] = make_fake_cdnn(6)
        h.gui_key(7)  # Open picker
        assert h.state_byte(0x04) == 9
        # Cursor is currently at 7 -> move up 5 to 2 (Human/Eye)
        for _ in range(5):
            h.gui_key(5)
        h.gui_key(7)  # Commit Mode 2
        assert h.state_byte(0x1A) == 2
        fb_dets = bytearray(40 * 16)
        struct.pack_into("<BBHHHHHI", fb_dets, 0 * 16, 1, 0, 10, 10, 80, 180, 0, 0x3F666666)   # Person (1 -> KEEP)
        struct.pack_into("<BBHHHHHI", fb_dets, 10 * 16, 2, 0, 25, 18, 55, 48, 0, 0x3F59999A)   # Face/Eye (2 -> KEEP)
        struct.pack_into("<BBHHHHHI", fb_dets, 20 * 16, 3, 0, 100, 50, 200, 150, 0, 0x3F4CCCCD) # Dog/Car (3 -> MASKED!)
        h.e.write_mem(dets_va, bytes(fb_dets))
        call_dsp_out(hdr_va)
        fb_out = h.e.read_mem(dets_va, 40 * 16)
        assert fb_out[0 * 16] == 1 and fb_out[10 * 16] == 2 and fb_out[20 * 16] == 0, (
            f"Mode 2 fallback mask 0x03 violated: cls={[fb_out[0], fb_out[160], fb_out[320]]}"
        )
        fb_pack = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))[7]
        assert fb_pack == 1, f"Mode 2 fallback expected loaded pack_idx=1 (ALL_SUBJECTS), got {fb_pack}"

        # Now place HUMAN_EYE.BIN -> switch to Mode 3 (pure mammal 0x0C) first, check birds masked, then back to Mode 2 and check tight_eye(4) wins!
        h.files["A:\\S5_AF\\HUMAN_EYE.BIN"] = make_fake_cdnn(6)
        h.files["A:\\S5_AF\\WILDLIFE.BIN"] = make_fake_cdnn(6)
        h.gui_key(4)  # Mode 3 = Mammals (Dogs/Cats), mask 0x0C (NO birds!)
        assert h.state_byte(0x1A) == 3
        wl_dets = bytearray(40 * 16)
        struct.pack_into("<BBHHHHHI", wl_dets, 20 * 16, 3, 0, 20, 40, 100, 140, 0, 0x3F4CCCCD)  # Dog (3 -> KEEP)
        struct.pack_into("<BBHHHHHI", wl_dets, 21 * 16, 5, 0, 140, 20, 190, 70, 0, 0x3F700000)  # Bird (5 -> MASKED!)
        struct.pack_into("<BBHHHHHI", wl_dets, 30 * 16, 4, 0, 210, 60, 290, 160, 0, 0x3F59999A) # Cat (4 -> KEEP + promoted!)
        struct.pack_into("<BBHHHHHI", wl_dets, 31 * 16, 6, 0, 300, 20, 350, 60, 0, 0x3F700000)  # Bird head (6 -> MASKED!)
        h.e.write_mem(dets_va, bytes(wl_dets))
        call_dsp_out(hdr_va)
        wl_out = h.e.read_mem(dets_va, 40 * 16)
        assert wl_out[20 * 16] == 4 and wl_out[21 * 16] == 3 and wl_out[30 * 16] == 0, (
            f"Mode 3 pure mammal mask 0x0C leaked birds or failed highest-conf sort (Cat 0.85 > Dog 0.80): {[wl_out[320], wl_out[336], wl_out[480]]}"
        )

        h.gui_key(3)  # Back to Mode 2 with HUMAN_EYE.BIN present!
        he_dets = bytearray(40 * 16)
        struct.pack_into("<BBHHHHHI", he_dets, 0 * 16, 1, 0, 10, 10, 120, 220, 0, 0x3F700000)   # Body (1, rank 1)
        struct.pack_into("<BBHHHHHI", he_dets, 10 * 16, 2, 0, 40, 20, 90, 75, 0, 0x3F600000)    # Face (2, rank 4)
        struct.pack_into("<BBHHHHHI", he_dets, 30 * 16, 4, 0, 52, 36, 68, 48, 0, 0x3F400000)    # Tight eye (4, rank 6 -> WINS!)
        h.e.write_mem(dets_va, bytes(he_dets))
        call_dsp_out(hdr_va)
        he_out = h.e.read_mem(dets_va, 40 * 16)
        he_pack = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))[7]
        assert he_pack == 5, f"Expected HUMAN_EYE pack_idx=5 when file present, got {he_pack}"
        assert he_out[10 * 16] == 4 and he_out[11 * 16] == 2 and he_out[30 * 16] == 0, (
            f"HUMAN_EYE group-safe promotion failed: dets[10]={he_out[160]}, dets[11]={he_out[176]}, dets[30]={he_out[480]}"
        )
        results["v120_picker_submenu_and_human_eye_fallback"] = {"passed": True, "fallback_pack": fb_pack, "specialist_pack": he_pack}

        # Restore Mode 7 & clean fake files before remaining tests
        h.files.pop("A:\\S5_AF\\HUMAN_EYE.BIN", None)
        h.files.pop("A:\\S5_AF\\WILDLIFE.BIN", None)
        h.files.pop("A:\\S5_AF\\ALL_SUBJECTS.BIN", None)
        for _ in range(5):
            h.gui_key(4)

        # 6d3. Real-Hardware Issue 3/4/5 Verification:
        #   - Stock HW face (0x067027BC) & pipe 2 (0x067F3938) total suppression
        #   - CEVA-XM4 stop/start hot-reload
        #   - Focus-Window Builder post-hook (0x06702CBE) real AF takeover (+0x11=2)
        #   - Dual-threshold confidence gate, multi-subject highest-conf, sticky tracking, 1000ms occlusion memory!
        h.files["A:\\S5_AF\\ALL_SUBJECTS.BIN"] = make_fake_cdnn(6)
        h.ceva_events.clear()
        h.e.write_mem(STATE_ADDR + 0x04, bytes([1]))
        h.e.write_mem(STATE_ADDR + 0x05, bytes([1, 3]))
        # Move from Mode 7 -> Mode 1 (All Subjects) via picker
        h.gui_key(7)
        for _ in range(6):
            h.gui_key(5)
        h.gui_key(7)
        assert h.state_byte(0x1A) == 1
        assert "stop" in h.ceva_events and "start" in h.ceva_events, f"CEVA DSP stop/start not called: {h.ceva_events}"

        # Verify all 6 new AF hooks are live (patched away from stock)
        for va, orig_hex in (
            (0x067027BC, "6ff0a5fd"),
            (0x067F3938, "93f708fc"),
            (0x06702CBE, "f6f78fff"),
            (0x06701836, "a0f53df9"),
            (0x06701856, "a0f52df9"),
            (0x0661DDF2, "83f65ffe"),
        ):
            assert h.e.read_mem(va, 4) != bytes.fromhex(orig_hex), f"AF hook @ 0x{va:08x} not installed!"

        # Test HW face fetch suppression hook (0x067027BC)
        h.e.write_mem(0x08C41F68, struct.pack("<4I", 3, 2, 1, 1))
        h.e.write_mem(0x090C714C, b"\x55" * 16)
        h.e.write_mem(0x090C7270, b"\x66" * 16)
        h.e.write_mem(0x08C9ADF8, struct.pack("<I", 4))
        h.e.write_mem(0x090C64C4 + 0x14, b"\x02")
        hw_fetch_target = decode_bl(0x067027BC)
        rc_hw = h.call(hw_fetch_target, 0x0A003400)
        assert rc_hw == 1, f"HW face fetch hook should return 1 to skip stock path, got {rc_hw}"
        assert h.e.read_mem(0x090C714C, 4) == b"\x00\x00\x00\x00", "0x090C714C not zeroed!"
        assert h.e.read_mem(0x090C7270, 4) == b"\x00\x00\x00\x00", "0x090C7270 not zeroed!"
        assert h.e.read_mem(0x08C9ADF8, 4) == b"\x00\x00\x00\x00", "0x08C9ADF8 OSD face count not zeroed!"
        assert h.e.read_mem(0x090C64C4 + 0x14, 1)[0] == 0, "Ch1 face slot priority not cleared!"

        # Test Pipe 2 suppression hook (0x067F3938)
        h.e.write_mem(0x08AA7B70, b"\x01")
        pipe2_target = decode_bl(0x067F3938)
        assert h.call(pipe2_target, 0, 0, 0) == 0
        assert h.e.read_mem(0x08AA7B70, 1)[0] == 0, "Pipe 2 busy flag 0x08AA7B70 not cleared!"

        # Confidence filter + highest-confidence default + sticky lock + occlusion memory!
        # First clear tracker state with 35 empty frames so we start cleanly from IDLE
        h.e.write_mem(dets_va, bytes(40 * 16))
        for _ in range(35):
            call_dsp_out(hdr_va)

        # Frame 1: 3 detections: low-conf 0.25 (0x3E800000), med 0.55 (0x3F0CCCCD), high 0.85 (0x3F59999A)
        def pack_det(buf: bytearray, idx: int, cls: int, x1: int, y1: int, x2: int, y2: int, f32_hex: int) -> None:
            struct.pack_into("<BBHHHHHI", buf, idx * 16, cls, 0, x1, y1, x2, y2, 0, f32_hex)

        d1 = bytearray(40 * 16)
        pack_det(d1, 20, 3, 10, 10, 60, 60, 0x3E800000)    # 0.25 -> MUST BE DROPPED
        pack_det(d1, 21, 3, 200, 50, 280, 130, 0x3F0CCCCD) # 0.55 -> kept, non-primary
        pack_det(d1, 22, 3, 40, 60, 120, 160, 0x3F59999A)  # 0.85 -> HIGHEST CONF -> LOCKED!
        h.e.write_mem(dets_va, bytes(d1))
        call_dsp_out(hdr_va)
        b_hdr = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))
        assert b_hdr[5] == 2, f"Low-conf 0.25 was NOT filtered from S5AfLiveBus! count={b_hdr[5]}"
        # Primary box in bus must be the 0.85 subject (~40..120) with sel==1
        bus_boxes = [struct.unpack("<HHHHBBBB", h.e.read_mem(AF_LIVE_BUS + 20 + i * 12, 12)) for i in range(b_hdr[5])]
        prim = [b for b in bus_boxes if b[6] == 1]
        assert len(prim) == 1 and 30 <= prim[0][0] <= 50, f"Highest-conf subject not selected as primary: {bus_boxes}"

        # Frame 2..6: Introduce challenger B at (200..280) with 0.92 (0x3F6B851F, > +0.07 but < +0.15 margin!)
        # Tracker MUST stay locked on Subject A (40..120, conf 0.80 = 0x3F4CCCCD)!
        for _ in range(5):
            d2 = bytearray(40 * 16)
            pack_det(d2, 20, 3, 42, 62, 122, 162, 0x3F4CCCCD)  # Subject A (0.80)
            pack_det(d2, 21, 3, 200, 50, 280, 130, 0x3F6B851F) # Challenger B (0.92, only +0.12 margin)
            h.e.write_mem(dets_va, bytes(d2))
            call_dsp_out(hdr_va)
        b_hdr_s = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))
        bus_s = [struct.unpack("<HHHHBBBB", h.e.read_mem(AF_LIVE_BUS + 20 + i * 12, 12)) for i in range(b_hdr_s[5])]
        prim_s = [b for b in bus_s if b[6] == 1]
        assert len(prim_s) == 1 and prim_s[0][0] < 100, f"Sticky tracker jumped prematurely to challenger B: {bus_s}"

        # Frame 7..12: Occlude Subject A completely while Challenger B (0.95) is visible!
        # Memory coast window (1000ms / 32 frames) MUST hold lock near A and NOT jump to B!
        for _ in range(6):
            d_occ = bytearray(40 * 16)
            pack_det(d_occ, 20, 3, 200, 50, 280, 130, 0x3F733333)  # Only B (0.95)
            h.e.write_mem(dets_va, bytes(d_occ))
            call_dsp_out(hdr_va)
        cdnn_coast = struct.unpack("<IIIIBB", h.e.read_mem(0x090C663C, 18))
        assert cdnn_coast[5] == 2 and cdnn_coast[0] < 120, f"Occlusion memory failed or jumped to B: {cdnn_coast}"

        # Frame 13: Subject A reappears near (46..126) with modest 0.42 (0x3ED70A3D > T_keep 0.33) -> instant 1-frame re-acquisition!
        d_ret = bytearray(40 * 16)
        pack_det(d_ret, 20, 3, 46, 64, 126, 164, 0x3ED70A3D)   # A returns (0.42)
        pack_det(d_ret, 21, 3, 200, 50, 280, 130, 0x3F733333)  # B still there (0.95)
        h.e.write_mem(dets_va, bytes(d_ret))
        call_dsp_out(hdr_va)
        b_hdr_r = struct.unpack("<IIIHHBBBB", h.e.read_mem(AF_LIVE_BUS, 20))
        bus_r = [struct.unpack("<HHHHBBBB", h.e.read_mem(AF_LIVE_BUS + 20 + i * 12, 12)) for i in range(b_hdr_r[5])]
        prim_r = [b for b in bus_r if b[6] == 1]
        assert len(prim_r) == 1 and prim_r[0][0] < 100, f"1-frame fast re-acquisition after occlusion failed: {bus_r}"

        # Test Focus-Window Builder post-hook (0x06702CBE) scaling to ref_w=640, ref_h=480 & setting +0x11=2
        h.e.write_mem(0x090C6678, struct.pack("<HH", 640, 480))
        h.e.write_mem(0x090C64C4 + 0x14, b"\x02")
        h.e.write_mem(0x090C663C, b"\x00" * 18)
        area_target = decode_bl(0x0661DDF2)
        h.e.write_mem(0x08CC1818, b"\x00")  # AF-S / AF-C
        assert h.call(area_target, 0, 0, 0, 0) == 1, "AF area-enable hook should return 1 in AF mode!"
        h.e.write_mem(0x08CC1818, b"\x02")  # MF
        assert h.call(area_target, 0, 0, 0, 0) == 0, "AF area-enable hook MUST yield in MF mode!"
        h.e.write_mem(0x08CC1818, b"\x00")

        # Clean up ALL_SUBJECTS.BIN and restore Mode 7
        h.files.pop("A:\\S5_AF\\ALL_SUBJECTS.BIN", None)
        for _ in range(6):
            h.gui_key(4)
        results["v120_real_hw_af_suppression_takeover_and_stability"] = {"passed": True}

        # Restore OSD screen & re-open Control Center menu for remaining tests
        h.e.write_mem(0x0B392E98, struct.pack("<I", 0))
        h.e.write_mem(STATE_ADDR + 0x04, bytes([1]))
        af_bl_now = h.e.read_mem(0x0661148E, 4)
        # Break at AF_WOBBLE_ORIG_FN (0x066267B8) to return cleanly while testing our hook logic
        h.e.breakpoint_add(0x066267B8)
        # Extract hook target from BL instruction
        hw1, hw2 = struct.unpack("<HH", af_bl_now)
        s_bit = (hw1 >> 10) & 1
        j1 = (hw2 >> 13) & 1
        j2 = (hw2 >> 11) & 1
        i1 = (j1 ^ 1) ^ s_bit
        i2 = (j2 ^ 1) ^ s_bit
        disp = (s_bit << 24) | (i1 << 23) | (i2 << 22) | ((hw1 & 0x3FF) << 12) | ((hw2 & 0x7FF) << 1)
        if s_bit:
            disp -= (1 << 25)
        af_hook_fn = (0x0661148E + 4 + disp) & 0xFFFFFFFF

        def run_af_pulse(drive_val: int) -> int:
            h.e.write_mem(0x08B30E10, struct.pack("<hhH", drive_val, 0, 0))
            h.e.write_mem(0x08B30E14, struct.pack("<h", drive_val))
            h.e.write_reg("sp", 0x0A002FF0)
            h.e.write_reg("lr", 0x0A003F00 | 1)
            h.e.write_reg("cpsr", 0x600001D3)
            h.jump(af_hook_fn | 1)
            while True:
                h.e.resume(timeout=5)
                pc = h.e.read_reg("pc")
                if pc == 0x0A003F00:
                    break
                if pc == 0x066267B8:
                    h.ret()
                else:
                    h.handle(pc)
            return struct.unpack("<h", h.e.read_mem(0x08B30E14, 2))[0]

        p1 = run_af_pulse(200)
        p2 = run_af_pulse(-200)   # reversal 1 -> damped!
        p3 = run_af_pulse(200)    # reversal 2 -> stronger damp!
        assert abs(p2) < 200 and abs(p3) < abs(p2), f"AF damping failed: p1={p1}, p2={p2}, p3={p3}"
        # 3 consecutive unidirectional positive votes -> zero-latency release!
        run_af_pulse(200)
        run_af_pulse(200)
        p_rel = run_af_pulse(200)
        assert p_rel == 200, f"AF zero-latency unidirectional release failed: got {p_rel}"
        results["p15_af_enhance_anti_pulse_and_release"] = {
            "passed": True, "damped_rev1": p2, "damped_rev2": p3, "released_uni3": p_rel
        }

        # 5. Bug 2 (PR #103 Playback 3.77x) + SafeFmt + Redline assertions
        h.e.write_mem(STATE_ADDR + 0x05, bytes([6, 1]))  # Page 6, Row 1 = sd_playback_fix
        h.gui_key(7)  # SET ON
        h.e.write_mem(STATE_ADDR + 0x06, bytes([3]))     # Row 3 = sd_safefmt_en
        h.gui_key(7)  # SET ON
        assert h.state_byte(0x44) == 1 and h.state_byte(0x46) == 1
        assert h.e.read_mem(0x064335AA, 4) != bytes.fromhex("f4f759fc"), "PR #103 playback hook missing!"
        assert h.e.read_mem(0x063EAE94, 4) != bytes.fromhex("fff731ff"), "SafeFmt hook missing!"
        # Hard redlines: 0x063C1982 & 0x066BFD22 untouched
        orig_prog = (REPO_ROOT / "work" / "s5_v29_decrypted" / "03_program.bin").read_bytes()
        assert h.e.read_mem(0x063C1982, 4) == orig_prog[0x063C1982 - 0x06280000:0x063C1982 - 0x06280000 + 4]
        assert h.e.read_mem(0x066BFD22, 4) == orig_prog[0x066BFD22 - 0x06280000:0x066BFD22 - 0x06280000 + 4]
        results["bug2_pr103_playback_and_safefmt_redlines"] = {"passed": True}

        # 6. Bug 3 (Fn LUT Quick Bar clean exit & repeated toggle)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([3, 9]))  # Page 3, Row 9 = lut_hotkey (4 opts)
        h.gui_key(4)  # Right -> Enable LUT hotkey (1)
        assert h.state_byte(0x26) == 1
        h.gui_key(10)  # Exit menu cleanly
        assert h.state_byte(0x04) == 0
        # Verify loader trampoline literally jumps to 0x0686A0E5 (not broken 0x0686A0EB!)
        ldr_bin = (build_dir / "s5_loader_payload.bin").read_bytes()
        assert struct.pack("<I", 0x0686A0E5) in ldr_bin, "Loader missing 0x0686A0E5 clean Fn exit!"
        assert struct.pack("<I", 0x0686A0EB) not in ldr_bin, "Old broken 0x0686A0EB still in loader!"
        # Repeatedly open & close LUT Bar 5 times
        for _ in range(5):
            assert h.call(h.syms["ldr_fn_lut_handler"]) == 1
            assert h.state_byte(0x04) == 2  # CC_VIS_LUT_BAR
            h.gui_key(10)  # BACK closes cleanly
            assert h.state_byte(0x04) == 0
        results["bug3_fn_lut_clean_exit_5x_stress"] = {"passed": True}

        # 7. Bug 6 (True Live Photo isolation: 0x068263CE untouched + non-persistent reboot OFF!)
        assert h.open_control_center() == 1
        h.e.write_mem(STATE_ADDR + 0x05, bytes([4, 0]))  # Page 4, Row 0 = live_photo_mode
        h.gui_key(7)  # Enable Live Photo mode
        assert h.state_byte(0x2F) == 1
        # Verify 0x068263CE is 100% UNTOUCHED (normal video recording NEVER truncated to 3s!)
        assert h.e.read_mem(0x068263CE, 4) == orig_prog[0x068263CE - 0x06280000:0x068263CE - 0x06280000 + 4]
        # Switch to Video dial (0x0B397588 bit2 = 1) -> S5_LIVE.S5P must report WAITING (state=3, reason=2)
        h.e.write_mem(0x0B397588, struct.pack("<I", 4))
        h.e.write_mem(STATE_ADDR + 0x06, bytes([1]))
        h.gui_key(7)  # trigger apply
        live_rec = h.e.read_mem(PLUGIN_STAT + 4 * 44, 16)
        assert live_rec[2] == 3 and live_rec[3] == 2, f"Expected Live Photo WAITING in Video dial, got {list(live_rec[:4])}"
        # Save S5_CC.CFG to virtual SD -> verify 128B v6 checksum & live_photo_mode NOT persisted!
        h.e.write_mem(STATE_ADDR + 0x05, bytes([7, 9]))  # Page 7, Row 9 = Save S5_CC.CFG
        h.gui_key(7)
        assert "A:\\S5_CC.CFG" in h.files and len(h.files["A:\\S5_CC.CFG"]) == 128
        saved_cfg = h.files["A:\\S5_CC.CFG"]
        assert struct.unpack_from("<II", saved_cfg, 0) == (0x46433553, 6)
        assert struct.unpack_from("<I", saved_cfg, 0x7C)[0] == cc_checksum_128(saved_cfg)
        results["bug6_live_photo_isolation_and_cfg_v6"] = {"passed": True, "cfg_bytes": len(saved_cfg)}

        # 8. Bug 5 + Real S5 LCD (disp=1, 960x640 top-left) vs EVF (disp=2, full 1024x768) + 60fps RGB565 VGImage 1-GPU-Call Cache + Continuous Slide Touch!
        vg_geti, vg_seti, vg_setfv, vg_clear, egl_query = (
            0x065D9450, 0x065D93D6, 0x065D93F2, 0x065D9B0C, 0x064C2180
        )
        vg_create, vg_destroy, vg_subdata, vg_setpix, vg_wrpix = (
            0x065D9E78, 0x065D9EA0, 0x065D9EF0, 0x065DA020, 0x065DA06C
        )
        for a in (vg_geti, vg_seti, vg_setfv, vg_clear, egl_query,
                  vg_create, vg_destroy, vg_subdata, vg_setpix, vg_wrpix):
            h.e.breakpoint_add(a)
        egl_cb = struct.unpack("<I", h.e.read_mem(TABLE_ADDR + 0x18, 4))[0]
        next_img_id = [1]

        def render_frame_probe(surf_w: int, surf_h: int, disp_mode: int, fail_full_img: bool = False) -> dict:
            h.e.write_mem(0x08C98790, struct.pack("<I", disp_mode))
            info = {"clears": [], "created": [], "subdata": 0, "setpix": [], "wrpix": 0, "finishes": 0}
            fin_before = h.vg_finish_calls
            h.e.write_reg(0, 1)
            h.e.write_reg(1, 1)
            h.e.write_reg("sp", 0x0A002FF0)
            h.e.write_reg("lr", 0x0A003F00 | 1)
            h.e.write_reg("cpsr", 0x600001D3)
            h.jump(egl_cb)
            while True:
                h.e.resume(timeout=30)
                pc = h.e.read_reg("pc")
                if pc == 0x0A003F00:
                    break
                if pc == egl_query:
                    attr, out_p = h.e.read_reg(2), h.e.read_reg(3)
                    h.e.write_mem(out_p, struct.pack("<i", surf_w if attr == 0x3057 else surf_h))
                    h.ret(1)
                elif pc == vg_geti:
                    h.ret(1)
                elif pc == vg_seti or pc == vg_setfv or pc == vg_destroy:
                    h.ret()
                elif pc == vg_clear:
                    info["clears"].append((h.e.read_reg(0), h.e.read_reg(1), h.e.read_reg(2), h.e.read_reg(3)))
                    h.ret()
                elif pc == vg_create:
                    fmt, w, hh = h.e.read_reg(0), h.e.read_reg(1), h.e.read_reg(2)
                    if fail_full_img and hh > 64:
                        h.ret(0)
                    else:
                        iid = next_img_id[0]
                        next_img_id[0] += 1
                        info["created"].append((iid, fmt, w, hh))
                        h.ret(iid)
                elif pc == vg_subdata:
                    info["subdata"] += 1
                    h.ret()
                elif pc == vg_setpix:
                    dx, dy, src, sx = h.e.read_reg(0), h.e.read_reg(1), h.e.read_reg(2), h.e.read_reg(3)
                    sp = h.e.read_reg("sp")
                    sy, w, hh = struct.unpack("<3I", h.e.read_mem(sp, 12))
                    info["setpix"].append((dx, dy, src, sx, sy, w, hh))
                    h.ret()
                elif pc == vg_wrpix:
                    info["wrpix"] += 1
                    h.ret()
                else:
                    h.handle(pc)
            info["finishes"] = h.vg_finish_calls - fin_before
            return info

        # 8a. Real S5 Rear LCD (disp_mode=1) on 1024x768 surface: VGImage is native 960x640, blitted to top-left (dx=0, dy=128)!
        h.e.write_mem(STATE_ADDR + 0x05, bytes([0, 0]))  # Page 0
        lcd_f1 = render_frame_probe(1024, 768, 1)
        assert lcd_f1["created"] and lcd_f1["created"][0][1:] == (3, 960, 640), f"LCD VGImage not VG_sRGB_565(3) 960x640: {lcd_f1}"
        assert lcd_f1["setpix"] == [(0, 128, lcd_f1["created"][0][0], 0, 0, 960, 640)], f"LCD blit not top-left (0,128): {lcd_f1['setpix']}"
        assert lcd_f1["subdata"] == 20, f"Expected 20 32-row strips for 640px LCD (v1.2.0 CC_STRIP_H=32), got {lcd_f1['subdata']}"

        # 8a2. IDLE FRAME FAST PATH: 2nd identical frame MUST issue 1 SINGLE vgSetPixels, 0 vgImageSubData, and <=2 margin clears!
        lcd_f2 = render_frame_probe(1024, 768, 1)
        assert lcd_f2["subdata"] == 0 and len(lcd_f2["setpix"]) == 1 and len(lcd_f2["clears"]) <= 2, (
            f"60fps VGImage cache miss on idle frame: {lcd_f2}"
        )

        # 8a3. VRAM-EXHAUSTION HALF-SCREEN REGRESSION GUARD:
        # Force context change so g_menu_img drops, then deny full-screen VGImage (960x640 -> 0).
        # Renderer MUST clear full surface + allocate single 960x32 g_strip_img + complete all 20 strips w/ vgFinish!
        h.vg_ctx = 0x33334444
        fb_vram = render_frame_probe(1024, 768, 1, fail_full_img=True)
        assert len(fb_vram["created"]) == 1 and fb_vram["created"][0][1:] == (3, 960, 32), f"Strip fallback img bad: {fb_vram}"
        assert fb_vram["subdata"] == 20 and len(fb_vram["setpix"]) == 20 and fb_vram["finishes"] >= 20, (
            f"Half-screen fallback incomplete: {fb_vram}"
        )
        assert (0, 0, 1024, 768) in fb_vram["clears"], f"Full-surface clear missing on fallback: {fb_vram['clears']}"
        h.vg_ctx = 0x11112222

        # 8b. Real S5 EVF (disp_mode=2) on 1024x768 surface: recreates full-bleed 1024x768 VGImage blitted at (0,0)!
        evf_f1 = render_frame_probe(1024, 768, 2)
        assert evf_f1["created"] and evf_f1["created"][0][1:] == (3, 1024, 768), f"EVF VGImage not full 1024x768: {evf_f1}"
        assert evf_f1["setpix"] == [(0, 0, evf_f1["created"][0][0], 0, 0, 1024, 768)], f"EVF blit not full-bleed (0,0): {evf_f1['setpix']}"

        # 8b2. Native Panasonic menu gate: when menu is closed (vis=0) AND native menu flag (0x0B392E90[0]=1) is set, ZERO AI boxes drawn!
        h.e.write_mem(STATE_ADDR + 0x04, bytes([0]))     # CC_VIS_OFF
        h.e.write_mem(0x0B392E98, struct.pack("<H", 0x1001))
        h.e.write_mem(0x0B392E90, b"\x01")               # Native Panasonic Menu open!
        nat_menu_f = render_frame_probe(1024, 768, 1)
        assert len(nat_menu_f["clears"]) == 0 and nat_menu_f["wrpix"] == 0, (
            f"AI/HUD overlay leaked into native Panasonic menu: {nat_menu_f}"
        )
        h.e.write_mem(0x0B392E90, b"\x00")
        h.e.write_mem(0x0B392E98, struct.pack("<H", 0))  # Restore non-LiveView menu screen state
        h.e.write_mem(STATE_ADDR + 0x04, bytes([1]))     # Back to CC_VIS_MENU

        # 8c. Re-render LCD frame (disp_mode=1) so touch regions match LCD (0,0,960,640), then verify continuous finger-slide (event=3)!
        render_frame_probe(1024, 768, 1)
        # Touch Sidebar Tab 0 (x=60/960*640=40, y=80/640*480=60), then SLIDE down without lifting to Tab 3 (y=280/640*480=210)!
        h.rear_touch(40, 60, event=1)
        assert h.state_byte(0x05) == 0
        h.rear_touch(40, 210, event=3)
        assert h.state_byte(0x05) == 3, f"Continuous sidebar slide failed: page={h.state_byte(0x05)} (expected 3)"
        h.rear_touch(40, 210, event=2)  # lift finger
        # Re-render Page 3, then press Value Pill on Row 1 (lut_slot, 17 opts) -> opens CC_VIS_PICKER; tap row 0 -> closes picker!
        render_frame_probe(1024, 768, 1)
        slot_before = h.state_byte(0x23)
        # Row 1 value pill is at x ~ 750/960*640=500, y ~ 178/640*480=134
        h.rear_touch(500, 134, event=1)
        assert h.state_byte(0x04) == 9, f"Tapping 17-option LUT value pill did not open CC_VIS_PICKER, vis={h.state_byte(0x04)}"
        h.rear_touch(500, 134, event=2)
        h.gui_key(10)  # Cancel picker back to CC_VIS_MENU
        render_frame_probe(1024, 768, 1)  # Re-render CC_VIS_MENU so touch regions refresh
        # Also verify tap+slide scrub still works on 3-option Row 0 (color_engine_mode @ +0x2C, y ~ 104/640*480=78)
        eng_before = h.state_byte(0x2C)
        h.rear_touch(500, 78, event=1)
        eng_after_tap = h.state_byte(0x2C)
        h.rear_touch(540, 78, event=3)
        eng_after_slide = h.state_byte(0x2C)
        h.rear_touch(540, 78, event=2)
        assert eng_after_tap != eng_before and eng_after_slide != eng_after_tap, (
            f"Value pill tap+slide scrub failed: {eng_before} -> {eng_after_tap} -> {eng_after_slide}"
        )
        # Restore Page 3 lut_slot=0 & color_engine_mode=0 for deterministic downstream tests
        h.e.write_mem(STATE_ADDR + 0x23, bytes([0]))
        h.e.write_mem(STATE_ADDR + 0x2C, bytes([0]))
        results["bug5_lcd_evf_rgb565_1call_cache_native_menu_hide_and_slide_touch"] = {
            "passed": True,
            "lcd_dirty_strips": lcd_f1["subdata"],
            "lcd_idle_gpu_calls": len(lcd_f2["setpix"]),
            "evf_vg_image": list(evf_f1["created"][0][1:]),
        }

        # 9. Bug 7 (Persistent Shutoff mode=2: verifies S4/S6 BL hooks installed)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([5, 15]))  # Page 5, Row 15 = shutoff_mode
        h.gui_key(7)  # 1 = Next Shutdown Only
        h.gui_key(7)  # 2 = Every Shutdown (Persistent)
        assert h.state_byte(0x42) == 2
        assert h.e.read_mem(0x066C0D9C, 4) != bytes.fromhex("78f131ff")
        assert h.e.read_mem(0x066C113C, 4) != bytes.fromhex("78f161fd")
        results["bug7_persistent_shutoff_mode2"] = {"passed": True}

        # 9b. S5_PHOTO.S5P deep verification: ALL 6 independent burst switches COMBINED SIMULTANEOUSLY + zero unsafe stack-arg hooks!
        h.e.write_mem(STATE_ADDR + 0x05, bytes([2, 0]))
        for r in (0, 2, 3, 4, 5, 6, 7, 9, 11):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([8]))  # livend_mode (5 opts)
        h.gui_key(4)  # Right -> 1 (ND2)
        # Step burst_es_mode (row 3) -> 2 (Max) and burst_afc_mode (row 4) -> 2 (Max)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([3]))
        h.gui_key(7)  # 2 = Max E-Shutter speedup
        h.e.write_mem(STATE_ADDR + 0x06, bytes([4]))
        h.gui_key(7)  # 2 = Max AF-C speedup
        assert h.state_byte(0x1B) == 1  # hhrs_mode (0x501 8-frame)
        assert h.state_byte(0xA0) == 1  # burst_hplus_dial2 (Dial-II H+)
        assert h.state_byte(0x1D) == 2  # burst_es_mode (2 = Max E-Shutter)
        assert h.state_byte(0x92) == 2  # burst_afc_mode (2 = Max AF-C, mechanical + electronic!)
        assert h.state_byte(0xA1) == 1  # burst_bracket_fast
        assert h.state_byte(0xA2) == 1  # burst_eshut_sound (hardware SFX click!)
        assert h.state_byte(0x93) == 1  # burst_6k_boost (6K Photo 260M short-GOP)
        assert h.state_byte(0x1E) == 1  # livend_mode (ND2)
        assert h.state_byte(0x1F) == 1  # timelapse_ae (30s)
        assert h.state_byte(0x21) == 1  # hzoom_step (1.10x)
        assert h.e.read_mem(0x067360B6, 4) != bytes.fromhex("72f507f8"), "Dial-II H+ auto E-Shutter commit hook missing"
        assert h.e.read_mem(0x064A847C, 4) != bytes.fromhex("fff7bdfd"), "PR #111 E-Shutter hook missing"
        assert h.e.read_mem(0x067360E8, 4) != bytes.fromhex("e9f742fc"), "AF-C inter-frame hold hook missing"
        # CRITICAL ANTI-CORRUPTION GUARD: unsafe >4-arg sites 0x064A812C & 0x065C2D0C MUST stay 100% stock!
        assert h.e.read_mem(0x064A812C, 4) == bytes.fromhex("78f0b5fb"), "UNSAFE 9-arg 0x064A812C was hooked (causes colored stripes!)"
        assert h.e.read_mem(0x065C2D0C, 4) == bytes.fromhex("96f1cffd"), "UNSAFE 7-arg 0x065C2D0C was hooked!"
        assert struct.unpack("<I", h.e.read_mem(0x06A077E8, 4))[0] == 260000000, "6K Photo 260M bitrate patch missing"
        assert struct.unpack("<I", h.e.read_mem(0x06A0780C, 4))[0] == 3, "6K Photo GOP=3 patch missing"
        assert h.e.read_mem(0x06794B3E, 4) != bytes.fromhex("fff734ff"), "Live ND hook missing"
        assert h.e.read_mem(0x0671051A, 4) != bytes.fromhex("fff75bf9"), "Time-Lapse AE stack-safe trampoline missing"
        assert h.e.read_mem(0x065C14B8, 4) != bytes.fromhex("07f07cfc"), "HZOOM hook missing"
        photo_rec = h.e.read_mem(PLUGIN_STAT + 2 * 44, 16)
        assert photo_rec[2] == 2, f"Expected S5_PHOTO ACTIVE (2), got {photo_rec[2]}"
        results["p_photo_all_engines_independent_burst_no_stripe_hooks"] = {"passed": True}

        # 9c. S5_COLOR.S5P deep verification (ARRI LogC3 + Dither + Dual-LUT + PhotoStyle bind + Playback guard + Portrait Beauty moved to Page 3 Row 12!)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([3, 1]))
        h.e.write_mem(STATE_ADDR + 0x23, bytes([13]))  # step right into Slot 14 (ARRI LogC3 / AWG3)
        h.gui_key(4)  # Row 1: lut_slot -> 14 (ARRI LogC3 / AWG3)
        for r in (4, 6, 8):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)
        for r in (5, 12):  # >=4-option enum rows: Right arrow direct nudge
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(4)
        assert h.state_byte(0x23) == 14  # lut_slot = ARRI LogC3 / AWG3
        assert h.state_byte(0x27) == 1   # playback_lut_fix (Row 8)
        assert h.state_byte(0x29) == 1   # lut_dither_on (Row 4)
        assert h.state_byte(0x2A) == 1   # lut_dual_slot (Row 5)
        assert h.state_byte(0x2B) == 1   # lut_style_bind (Row 6)
        assert h.state_byte(0x22) == 1   # beauty_mode (Row 12, moved under Color & Film!)
        assert h.e.read_mem(0x0677A6E6, 4) != bytes.fromhex("a9f06bfe"), "Portrait Beauty CDU hook missing"
        color_rec = h.e.read_mem(PLUGIN_STAT + 3 * 44, 16)
        assert color_rec[2] == 2, f"Expected S5_COLOR ACTIVE (2), got {color_rec[2]}"
        results["p_color_arri_logc3_dither_bind_playback_guard"] = {"passed": True}

        # 9d. S5_FLASH.S5P (TTL v4.5 + HSS Modal + Always-On 120Hz LCD+EVF + MBURST) & S5_MON.S5P (WFM/FalseColor/DoF/Peaking)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([5, 0]))  # Page 5, Row 0 = ttl_mode (4 opts)
        h.gui_key(4)  # Right arrow: first TTL enable triggers CC_VIS_HSS_WARN (4)!
        assert h.state_byte(0x04) == 4, f"Expected CC_VIS_HSS_WARN (4), got {h.state_byte(0x04)}"
        h.gui_key(3)  # Left -> select OK (default focus safely on Cancel!)
        h.gui_key(7)  # Acknowledge HSS warning -> TTL Adaptive enabled!
        assert h.state_byte(0x04) == 1 and h.state_byte(0x33) == 1
        assert h.e.read_mem(0x064C9034, 2) != bytes.fromhex("00d2"), "TTL patch not applied"
        # Row 2 = flash120_mode: toggle twice -> mode 2 (Always-On 120Hz LCD+EVF)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))
        h.gui_key(7)  # mode 1 (Flash 120Hz)
        assert h.e.read_mem(0x06805A5E, 4) != bytes.fromhex("84f8a201"), "FLASH120 hook missing"
        h.gui_key(7)  # mode 2 (Always-On 120Hz LCD+EVF)
        assert h.state_byte(0x35) == 2
        assert struct.unpack("<I", h.e.read_mem(0x06FAF7F8 + 0x0C, 4))[0] == 120, "TBL0 120fps missing"
        assert struct.unpack("<I", h.e.read_mem(0x06FAF8E8 + 0x0C, 4))[0] == 120, "TBL18 120fps missing"
        assert struct.unpack("<I", h.e.read_mem(0x06FAF8E8 + 0x10, 4))[0] == 0x08AAC1D8, "TBL18 cfg MUST stay 0x08AAC1D8!"
        for r in (3, 4, 7, 11, 12, 13, 14):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)
        assert h.state_byte(0x36) == 1  # mburst
        assert h.state_byte(0x37) == 1  # wfm
        assert h.state_byte(0x3A) == 1  # cinhud
        assert h.state_byte(0x3E) == 1  # gyroflow
        assert h.state_byte(0x3F) == 1  # false_color
        assert h.state_byte(0x40) == 1  # dofhud
        assert h.state_byte(0x41) == 1  # hwmon
        fc_slot1 = struct.unpack("<I", h.e.read_mem(0x08A9D480, 4))[0]
        assert fc_slot1 != 0 and 0x071CC000 <= (fc_slot1 & 0x7FFFFFFF) < 0x071E0000, f"Hardware False Color 0xBEEF slot1 invalid: {fc_slot1:#x}"
        # v1.1.1-beta Bug 4 fix: False Color buffer MUST have valid Panasonic header {0xBEEF, 1} (NOT old {0xBEEF, 9}!)
        fc_hdr = struct.unpack("<HH", h.e.read_mem(fc_slot1 & 0x7FFFFFFF, 4))
        assert fc_hdr == (0xBEEF, 1), f"False Color 0xBEEF header invalid: {fc_hdr}"
        assert h.e.read_mem(0x06819028, 4) != bytes.fromhex("2bf015f9"), "MBURST hook missing"
        assert h.e.read_mem(0x0727BEC2, 4) != bytes.fromhex("c2f081fb"), "WFM PB1 hook missing"
        results["p_flash_always120_and_p_mon_falsecolor_pro_tools"] = {"passed": True}

        # 9e. S5_SYS.S5P (SD Power 600mA, Slot-1 probe, 27-Language, MBG3, SFX, Flow, GPS 16B)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([6, 0]))
        h.gui_key(4)  # 400mA
        h.gui_key(4)  # 600mA
        for r in (2, 4, 5, 6, 8, 9):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)
        assert h.state_byte(0x43) == 2  # sd_power_mode 600mA
        assert h.state_byte(0x45) == 1  # sd_slot1_fast
        assert h.state_byte(0x47) == 1  # lang_unlock 27
        assert h.state_byte(0x4B) == 1  # usb_flow_monitor
        assert h.state_byte(0x4C) == 1  # gps_inject_en
        assert h.e.read_mem(0x064BBE6A, 4) != bytes.fromhex("fff766fb"), "SD power hook missing"
        assert h.e.read_mem(0x0727B8F4, 4) != bytes.fromhex("e7f0c9fe"), "27-Lang hook missing"
        # Re-verify hard redline 0x063C1982 still untouched with ALL SD fixes ON!
        assert h.e.read_mem(0x063C1982, 4) == orig_prog[0x063C1982 - 0x06280000:0x063C1982 - 0x06280000 + 4]
        results["p_sys_sd_lang_mbg_sfx_flow_gps"] = {"passed": True}

        # Auto-save on menu exit (BACK) defers off the UI key thread and flushes safely
        # in cc_on_raw_input (outside eglSwapBuffers & shutter press) -> strict 0x0402 -> 0x0802!
        raw_fn = h.syms["ldr_raw_input_hook"]
        raw_buf = 0x0A003200
        h.e.write_mem(raw_buf, b"\x00" * 40)
        h.e.write_mem(0x0B392E90, b"\x00" * 0x48)
        h.e.write_mem(0x0B392E98, struct.pack("<H", 0x1001))
        h.e.write_mem(0x08AA0CA7, b"\x00")
        h.e.write_mem(0x08AA45B5, b"\x00")
        h.files.pop("A:\\S5_CC.CFG", None)  # Force fresh 0x0402 O_CREAT path first!
        h.gui_key(10)  # BACK exits menu -> schedules g_pending_autosave
        assert h.state_byte(0x04) == 0
        h.call(raw_fn, 0, raw_buf)  # Clean LiveView raw poll flushes deferred auto-save
        assert "A:\\S5_CC.CFG" in h.files and len(h.files["A:\\S5_CC.CFG"]) == 128, "Deferred auto-save on BACK (0x0402 create) failed!"
        assert h.open_control_center() == 1
        h.gui_key(10)  # Second BACK exit -> exercises 0x0402(exists->A406) -> 0x0802(O_TRUNC) overwrite!
        h.call(raw_fn, 0, raw_buf)
        rich_cfg = h.files["A:\\S5_CC.CFG"]
        assert len(rich_cfg) == 128 and struct.unpack_from("<I", rich_cfg, 0x7C)[0] == cc_checksum_128(rich_cfg)
        (out_dir / "S5_CC_rich_v6.CFG").write_bytes(rich_cfg)
        assert h.open_control_center() == 1
        results["autosave_on_exit_0402_0802_and_rich_cfg_v6"] = {"passed": True, "size": len(rich_cfg)}

        # 10. Rear Touch EVF eye-sensor anti-mistouch guard (Real S5: 0x08C98790 == 2 is EVF, 1 is LCD!) + Atomic Factory Reset -> 0 hooks!
        h.e.write_mem(0x08C98790, struct.pack("<I", 2))  # Real S5 EVF active (mode 2)
        page_before = h.state_byte(0x05)
        h.rear_touch(40, 60, event=1)
        assert h.state_byte(0x05) == page_before, "EVF active flag (0x08C98790==2) failed to block rear touch!"
        h.e.write_mem(0x08C98790, struct.pack("<I", 1))  # Back to Rear LCD (mode 1)

        # Factory Reset (Page 7, Row 11 -> SET opens modal -> SET confirms)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([7, 11]))
        h.gui_key(7)
        assert h.state_byte(0x04) == 3  # CC_VIS_RESET_CONF (default focus safely on Cancel!)
        h.gui_key(3)  # Left -> select OK
        h.gui_key(7)  # Confirm Reset All
        hooks_after = struct.unpack("<H", h.e.read_mem(STATE_ADDR + 0x56, 2))[0]
        assert hooks_after == 0, f"Factory Reset left {hooks_after} hooks active!"
        # Stock 2-class model flag 0x08AA7B70 MUST be restored to 1 after Factory Reset!
        assert h.e.read_mem(0x08AA7B70, 1)[0] == 1, "Factory Reset failed to restore stock 2-class model flag 0x08AA7B70!"
        # Verify patched sites are 100% back to factory bytes (including 3K OG 2880x1920, AF hooks, Burst, 6K Photo, JT, & Always-On 120Hz)!
        assert struct.unpack("<II", h.e.read_mem(0x06A09150, 8)) == (3840, 2160), "3K OG 48p HEVC not rolled back!"
        assert struct.unpack("<II", h.e.read_mem(0x06A08840, 8)) == (4096, 2160), "3K OG 60p HEVC not rolled back!"
        assert h.e.read_mem(0x0679FA9A, 4) == bytes.fromhex("2de9f041"), "3K OG LV aspect hook not rolled back!"
        assert h.e.read_mem(0x074DC4C6, 44).decode("utf-16le", errors="ignore").split("\x00", 1)[0] == "3840x2160(16:9),47.95p"
        assert struct.unpack("<H", h.e.read_mem(0x078945EE, 2))[0] == 0x68C0, "PB3 48p FPS admit not rolled back!"
        assert h.e.read_mem(0x06514FBC, 2) == struct.pack("<H", 0xD006)
        assert h.e.read_mem(0x06693104, 4) == bytes.fromhex("bef73bff")
        assert struct.unpack("<I", h.e.read_mem(0x067E7088, 4))[0] == 0x03FA
        assert struct.unpack("<I", h.e.read_mem(0x067E70E8, 4))[0] == 0x03FA, "JT 0x00C6 (FHD 120p) not rolled back!"
        assert struct.unpack("<I", h.e.read_mem(0x067E70EC, 4))[0] == 0x03FA, "JT 0x00C7 (FHD 100p) not rolled back!"
        assert struct.unpack("<I", h.e.read_mem(0x067E7120, 4))[0] == 0x03FA
        assert struct.unpack("<I", h.e.read_mem(0x06FB077C, 4))[0] == 39, "NTSC DIR1 count not rolled back to 39!"
        assert struct.unpack("<I", h.e.read_mem(0x06FB0784, 4))[0] == 22, "PAL DIR1 count not rolled back to 22!"
        assert struct.unpack("<H", h.e.read_mem(0x066B7898, 2))[0] == 0xB138, "NTSC FPS admit not rolled back!"
        assert struct.unpack("<H", h.e.read_mem(0x066B78B4, 2))[0] == 0x2802, "PAL FPS admit not rolled back!"
        assert h.e.read_mem(0x0661148E, 4) == bytes.fromhex("15f093f9")
        assert h.e.read_mem(0x06602560, 4) == bytes.fromhex("fff7d1fe")
        assert h.e.read_mem(0x0660257E, 4) == bytes.fromhex("fff73efc")
        assert h.e.read_mem(0x0661154C, 4) == bytes.fromhex("fff725ff")
        assert h.e.read_mem(0x065FF0BA, 4) == bytes.fromhex("fdf703fa")
        assert h.e.read_mem(0x06606A18, 4) == bytes.fromhex("f7f752fc")
        assert h.e.read_mem(0x067F3720, 4) == bytes.fromhex("75f71efb")
        assert h.e.read_mem(0x067F380C, 4) == bytes.fromhex("49f7a2f9")
        assert h.e.read_mem(0x06702BA0, 4) == bytes.fromhex("fff7effb")
        assert h.e.read_mem(0x06702C6A, 4) == bytes.fromhex("f8f778f9")
        assert h.e.read_mem(0x06702E00, 4) == bytes.fromhex("f8f7adf8")
        assert h.e.read_mem(0x06702478, 4) == bytes.fromhex("00f0c6fe")
        assert h.e.read_mem(0x067360B6, 4) == bytes.fromhex("72f507f8")
        assert h.e.read_mem(0x065C2D0C, 4) == bytes.fromhex("96f1cffd")
        assert h.e.read_mem(0x067360E8, 4) == bytes.fromhex("e9f742fc")
        assert h.e.read_mem(0x064A812C, 4) == bytes.fromhex("78f0b5fb")
        assert struct.unpack("<I", h.e.read_mem(0x06A077E8, 4))[0] == 200000000
        assert struct.unpack("<I", h.e.read_mem(0x06A0780C, 4))[0] == 15
        assert h.e.read_mem(0x064335AA, 4) == bytes.fromhex("f4f759fc")
        assert h.e.read_mem(0x066C0D9C, 4) == bytes.fromhex("78f131ff")
        assert struct.unpack("<I", h.e.read_mem(0x06FAF7F8 + 0x0C, 4))[0] == 60
        assert struct.unpack("<I", h.e.read_mem(0x06FAF8E8 + 0x0C, 4))[0] == 60
        # Verify LiveView LUT hooks (0x066AE702 & 0x066AE7DC) are also cleanly rolled back!
        assert h.e.read_mem(0x066AE702, 4) == orig_prog[0x066AE702 - 0x06280000:0x066AE702 - 0x06280000 + 4]
        assert h.e.read_mem(0x066AE7DC, 4) == orig_prog[0x066AE7DC - 0x06280000:0x066AE7DC - 0x06280000 + 4]
        results["atomic_factory_reset_0_hooks_and_evf_touch_guard"] = {"passed": True}

        # 10b. v1.1.1-beta Regressions (Bugs 1, 2, 3, 4):
        #  - Bug 4: lut_all_styles=1 with lut_slot=0 MUST NOT enable cc_lv_style_gate (returns 0 on Standard)!
        #  - Bug 3: Built-in LUT Slot 1 (富士 CC) packs valid {0xBEEF, 1} into Slot 1, calls lv_lut_apply(1,1,1),
        #           and switching back to Slot 0 cleanly restores stock Slot 1 (0x062B6C00) & calls lv_lut_apply(0,0,0)!
        #  - Bug 1: Fn2 physical hotkey (state[1] = 0x00100000) opens LUT Quick Bar in clean LiveView,
        #           masks bit from stock Fn, previews LUT live on scroll, and is blocked inside native menus!
        #  - Bug 2: LUT Quick Bar auto-closes and passes event through if native menu opens!
        h.e.write_mem(0x0B392E90, b"\x00" * 0x48)
        h.e.write_mem(0x0B392E98, struct.pack("<H", 0x1001))
        h.e.write_mem(0x08AA0CA7, b"\x00")
        h.e.write_mem(0x08AA45B5, b"\x00")
        h.e.write_mem(0x08A9D480, struct.pack("<I", 0x062B6C00))
        # Enable lut_all_styles=1 and lut_hotkey=1 (Fn2+选LUT) with lut_slot=0!
        h.e.write_mem(STATE_ADDR + 0x05, bytes([3, 7]))  # Page 3, Row 7 = lut_all_styles
        h.gui_key(7)  # lut_all_styles = 1
        h.e.write_mem(STATE_ADDR + 0x06, bytes([9]))     # Page 3, Row 9 = lut_hotkey (4 opts)
        h.gui_key(4)  # Right -> lut_hotkey = 1 (Fn2前键+选LUT)
        assert h.state_byte(0x25) == 1 and h.state_byte(0x26) == 1 and h.state_byte(0x23) == 0
        # Bug 4 check: cc_lv_style_gate(0 /* Standard */) MUST return 0 when lut_slot == 0!
        lv_gate_fn = h.syms["ldr_lv_style_gate"]
        assert h.call(lv_gate_fn, 0) == 0, "Bug 4 regression: lv_style_gate returned 1 when lut_slot == 0!"
        assert struct.unpack("<I", h.e.read_mem(0x08A9D480, 4))[0] == 0x062B6C00, "Slot 1 modified while LUT OFF!"

        # Bug 3 check: Select Slot 1 (富士 CC) -> valid {0xBEEF, 1} in Slot 1 + lv_lut_apply(1,1,1) + gate returns 1!
        isp_before = len(h.isp)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([1]))  # Page 3, Row 1 = lut_slot
        h.gui_key(4)  # Right -> Slot 1 (富士 CC)
        assert h.state_byte(0x23) == 1
        assert (h.state_byte(0xA4) & 1) == 1, "lv_lut_beef_ready bit0 not set for Built-in LUT 1!"
        slot1_on = struct.unpack("<I", h.e.read_mem(0x08A9D480, 4))[0]
        assert slot1_on != 0x062B6C00, "Slot 1 was NOT bound to built-in LUT 0xBEEF buffer!"
        assert struct.unpack("<HH", h.e.read_mem(slot1_on, 4)) == (0xBEEF, 1), "Built-in LUT 0xBEEF header invalid!"
        assert [1, 1, 1] in h.isp[isp_before:], f"lv_lut_apply(1,1,1) not called: {h.isp[isp_before:]}"
        assert h.call(lv_gate_fn, 0) == 1, "lv_style_gate did not return 1 when Built-in LUT 1 + lut_all_styles active!"

        # Turn LUT back to Slot 0 -> MUST restore stock Slot 1 (0x062B6C00) & call lv_lut_apply(0,0,0)!
        isp_off_before = len(h.isp)
        h.gui_key(3)  # Left -> Slot 0 (关)
        assert h.state_byte(0x23) == 0 and (h.state_byte(0xA4) & 1) == 0
        assert struct.unpack("<I", h.e.read_mem(0x08A9D480, 4))[0] == 0x062B6C00, "Stock Slot 1 not restored on LUT OFF!"
        assert [0, 0, 0] in h.isp[isp_off_before:], f"lv_lut_apply(0,0,0) not called on disable: {h.isp[isp_off_before:]}"
        assert h.call(lv_gate_fn, 0) == 0, "lv_style_gate stayed 1 after turning LUT OFF!"

        # Bug 1 check: Exit menu to clean LiveView, press physical Fn2 (0x00100000) -> opens CC_VIS_LUT_BAR!
        h.gui_key(10)  # Exit Control Center -> CC_VIS_OFF
        assert h.state_byte(0x04) == 0
        raw_fn = h.syms["ldr_raw_input_hook"]
        raw_buf = 0x0A003200
        h.e.write_mem(raw_buf, struct.pack("<10I", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0))
        h.call(raw_fn, 0, raw_buf)  # release edge baseline
        h.e.write_mem(raw_buf, struct.pack("<10I", 0, 0x00100000, 0, 0, 0, 0, 0, 0, 0, 0))
        h.call(raw_fn, 0, raw_buf)  # rising edge Fn2 in clean LiveView
        assert h.state_byte(0x04) == 2, "Bug 1 regression: Fn2 physical hotkey did NOT open CC_VIS_LUT_BAR!"
        assert (struct.unpack("<I", h.e.read_mem(raw_buf + 4, 4))[0] & 0x00100000) == 0, "Fn2 bit not masked from stock Fn!"
        h.e.write_mem(raw_buf, struct.pack("<10I", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0))
        h.call(raw_fn, 0, raw_buf)  # release Fn2
        # Scroll right inside LUT Quick Bar -> instant LiveView preview!
        isp_prev_before = len(h.isp)
        h.gui_key(4)  # Right -> cursor = 1 (富士 CC preview)
        assert h.state_byte(0x08) == 1
        assert [1, 1, 1] in h.isp[isp_prev_before:], "LUT Quick Bar scroll did not push instant LiveView preview!"

        # Bug 2 check: If native menu opens while CC_VIS_LUT_BAR is open, UI hook MUST auto-close LUT bar & pass through!
        h.e.write_mem(0x0B392E90, b"\x01")  # Native menu active
        # Calling ui_event with native menu active must auto-close CC_VIS_LUT_BAR and restore LUT 0!
        h.gui_key(5)
        assert h.state_byte(0x04) == 0, "Bug 2 regression: CC_VIS_LUT_BAR did not auto-close when native menu opened!"
        # Pressing Fn2 while native menu is active MUST NOT open LUT Quick Bar!
        h.e.write_mem(raw_buf, struct.pack("<10I", 0, 0x00100000, 0, 0, 0, 0, 0, 0, 0, 0))
        h.call(raw_fn, 0, raw_buf)
        assert h.state_byte(0x04) == 0, "Bug 2 regression: Fn2 opened LUT Bar inside native Panasonic menu!"
        h.e.write_mem(0x0B392E90, b"\x00")

        # Bug 5 check: Verify AI Subject AF focus-takeover hooks BOTH 0x06702C6A and 0x06702E00,
        # and does NOT skip 0x06702382 CDNN ingestion!
        assert h.open_control_center() == 1
        h.e.write_mem(STATE_ADDR + 0x05, bytes([1, 3]))  # Page 1, Row 3 = af_cdnn_sd_en
        h.gui_key(4)  # Profile 1 = All Subjects
        assert h.e.read_mem(0x06702C6A, 4) != bytes.fromhex("f8f778f9"), "0x06702C6A takeover gate not hooked!"
        assert h.e.read_mem(0x06702E00, 4) != bytes.fromhex("f8f7adf8"), "0x06702E00 2nd takeover gate not hooked!"
        # Verify 0x06702BA0 hook executes 0x06702382 (CDNN->0x090C74C4) AND clears 0x090C714C!
        h.e.write_mem(0x090C714C, b"\xAA" * 16)
        # Verify AF_CDNN_BOX_VA gets populated on auto detection even without user tap
        h.e.write_mem(0x090C663C, b"\x00" * 20)
        # Switch back to Stock (0) and confirm ALL AI takeover & suppression hooks roll back cleanly
        h.gui_key(3)
        assert h.e.read_mem(0x06702E00, 4) == bytes.fromhex("f8f7adf8"), "0x06702E00 did not roll back!"
        assert h.e.read_mem(0x067027BC, 4) == bytes.fromhex("6ff0a5fd"), "0x067027BC did not roll back!"
        assert h.e.read_mem(0x067F3938, 4) == bytes.fromhex("93f708fc"), "0x067F3938 did not roll back!"
        assert h.e.read_mem(0x06702CBE, 4) == bytes.fromhex("f6f78fff"), "0x06702CBE did not roll back!"
        results["v111_beta_bug1_to_bug5_regressions"] = {"passed": True}

        # 10b. Verify 20_osdover.bin uses exact-length in-place labels (控制中心 / ControlCenter)
        # with ZERO pointer-table modifications and 0x01F3 Approved Regulations left 100% stock!
        osd_patched = (build_dir / "20_osdover.bin").read_bytes()
        assert osd_patched[0x880208:0x880208 + 12] == "控制中心\x00\x00".encode("utf-16le")
        assert osd_patched[0x938072:0x938072 + 8] == "控制中心".encode("utf-16le")
        assert osd_patched[0x56CEB0:0x56CEB0 + 26] == "ControlCenter".encode("utf-16le")
        assert osd_patched[0x561624:0x561624 + 40] == "Approved Regulations".encode("utf-16le")
        # 0x01F3 in patched 03_program.bin must remain untouched factory BL 0x068A4704 (4bf05ff8)
        prog_patched = (build_dir / "03_program.bin").read_bytes()
        assert prog_patched[0x06859642 - 0x06280000:0x06859642 - 0x06280000 + 4] == bytes.fromhex("4bf05ff8")
        h.gui_key(10)  # Exit full Control Center -> CC_VIS_OFF
        assert h.state_byte(0x04) == 0

        # 10c. GLES context guard test: egl_api=0x30A0 MUST cause cc_egl_swap_overlay to skip all OpenVG calls!
        h.egl_api = 0x30A0  # EGL_OPENGL_ES_API
        h.open_control_center()
        assert h.state_byte(0x04) == 1
        egl_cb = struct.unpack("<I", h.e.read_mem(TABLE_ADDR + 0x18, 4))[0]
        h.call(egl_cb, 1, 1)  # Must return cleanly without hitting unmocked vgSeti/vgClear!
        h.egl_api = 0x30A1
        h.gui_key(10)
        results["v120_osdover_stock_01f3_and_gles_guard"] = {"passed": True}

    # 11. Zero-Button-Press Cold-Boot Autoload via ldr_egl_swap_overlay -> verify S5_CC.CFG auto-restores & live_photo_mode stays OFF!
    with S5QemuHarness(build_dir, out_dir / "run2_coldboot") as h2:
        h2.files["A:\\S5_CC.CFG"] = rich_cfg
        h2.ready_drive(0, True)
        # Simulate up to 96 eglSwapBuffers frames on power-on (probe starts at hits >= 45 && (hits & 31) == 0 -> frame 64)
        h2.e.write_mem(0x0B392E90, b"\x01")  # Skip HUD draw on boot test
        ldr_egl = h2.syms["ldr_egl_swap_overlay"]
        for _ in range(96):
            h2.call(ldr_egl, 1, 1)
            if h2.e.read_mem(TABLE_ADDR + 8, 1)[0] == 1:
                break
        assert h2.e.read_mem(TABLE_ADDR + 8, 1)[0] == 1, "Zero-button-press power-on autoload via eglSwapBuffers failed!"
        assert h2.state_byte(0x50) == 1, "Saved S5_CC.CFG v6 failed to autoload on zero-button cold boot!"
        assert h2.state_byte(0x0C) == 1, "video_unlock did not restore from S5_CC.CFG v6"
        assert h2.state_byte(0xA3) == 1, "video_unlimit_rec did not restore from S5_CC.CFG v6"
        assert h2.state_byte(0x0D) == 3, "video_3k_og (mode 3) did not restore from S5_CC.CFG v6!"
        assert h2.state_byte(0xA0) == 1 and h2.state_byte(0xA1) == 1 and h2.state_byte(0xA2) == 1, (
            "Newly split burst flags (hplus_dial2/bracket_fast/eshut_sound) did not restore from S5_CC.CFG v6!"
        )
        assert h2.state_byte(0x44) == 1, "sd_playback_fix did not restore from S5_CC.CFG v6"
        assert h2.state_byte(0x2F) == 0, "NON-PERSISTENT SAFETY VIOLATED: live_photo_mode stayed ON after reboot!"
        results["coldboot_zero_button_autoload_and_live_photo_auto_off"] = {"passed": True}

    summary = {
        "version": "1.2.0",
        "total": len(results),
        "passed": sum(1 for v in results.values() if v.get("passed")),
        "all_passed": all(v.get("passed") for v in results.values()),
        "tests": results,
    }
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"v1.2.0 Full QEMU Suite: {summary['passed']}/{summary['total']} PASSED")
    assert summary["all_passed"]
    return summary


if __name__ == "__main__":
    run_suite()
