#!/usr/bin/env python3
"""Static byte-guard & cave verification against official DC-S5 V2.9 decrypted partitions."""

from __future__ import annotations

import json
import struct
from pathlib import Path
from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB

REPO_ROOT = Path(__file__).resolve().parent.parent
DEC_DIR = REPO_ROOT / "work" / "s5_v29_decrypted"
REPORT_PATH = REPO_ROOT / "reports" / "static_audit.json"

PROG_BASE = 0x06280000
PB1_BASE = 0x07267000
PB3_BASE = 0x07707000


def va_to_off(va: int, base: int) -> int:
    return (va & 0x7FFFFFFF) - base


def check_bytes(buf: bytes, base: int, va: int, expected: bytes, name: str) -> dict:
    off = va_to_off(va, base)
    actual = buf[off:off + len(expected)]
    ok = actual == expected
    return {
        "name": name,
        "va": f"0x{va:08x}",
        "expected": expected.hex(),
        "actual": actual.hex(),
        "passed": ok,
    }


def check_u16(buf: bytes, base: int, va: int, expected: int, name: str) -> dict:
    return check_bytes(buf, base, va, struct.pack("<H", expected), name)


def check_u32(buf: bytes, base: int, va: int, expected: int, name: str) -> dict:
    return check_bytes(buf, base, va, struct.pack("<I", expected), name)


def check_fill(buf: bytes, base: int, va_start: int, size: int, fill_byte: int, name: str) -> dict:
    off = va_to_off(va_start, base)
    chunk = buf[off:off + size]
    non_fill = sum(1 for b in chunk if b != fill_byte)
    return {
        "name": name,
        "va_start": f"0x{va_start:08x}",
        "size": size,
        "expected_fill": f"0x{fill_byte:02x}",
        "non_fill_bytes": non_fill,
        "passed": len(chunk) == size and non_fill == 0,
    }


def disasm(buf: bytes, base: int, va: int, length: int) -> list[str]:
    md = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
    off = va_to_off(va, base)
    return [f"0x{ins.address:08x}: {ins.mnemonic} {ins.op_str}" for ins in md.disasm(buf[off:off + length], va)]


def main() -> None:
    prog = (DEC_DIR / "03_program.bin").read_bytes()
    pb1 = (DEC_DIR / "05_postboot1.bin").read_bytes()
    pb3 = (DEC_DIR / "07_postboot3.bin").read_bytes()

    checks = []

    # 1. Base loader hook sites in 03_program.bin
    checks.append(check_bytes(prog, PROG_BASE, 0x064759BE, bytes.fromhex("cdf1b0f9"), "ldr_raw_input_callsite"))
    checks.append(check_bytes(prog, PROG_BASE, 0x064759C6, bytes.fromhex("cdf15bfe"), "ldr_key_callsite"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066BEEA6, bytes.fromhex("2de9f041"), "ui_event_prologue"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0685942A, bytes.fromhex("4af0bcf8"), "setup_menu_01ca_online_manual"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06859642, bytes.fromhex("4bf05ff8"), "setup_menu_01f3_approved_reg_stock"))
    checks.append(check_bytes(prog, PROG_BASE, 0x068596AE, bytes.fromhex("ccf733fc"), "setup_menu_01b5_pixel_refresh_untouched"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06475BCC, bytes.fromhex("f0f3d6fe"), "rear_touch_msg_call"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0686A074, bytes.fromhex("fbf7c5f4"), "fn_lut_select"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066AE7C4, bytes.fromhex("f2f716f8"), "lv_style_gate"))
    checks.append(check_bytes(prog, PROG_BASE, 0x064C3CDA, bytes.fromhex("2de9f041"), "egl_swap_prologue"))
    checks.append(check_u16(prog, PROG_BASE, 0x0681E9A2, 0xD100, "ui_ver_button_gate"))
    checks.append(check_u16(prog, PROG_BASE, 0x0681E9DE, 0xD009, "ui_subver_gate"))
    checks.append(check_u16(prog, PROG_BASE, 0x068C704E, 0xD021, "ecdsa_pkg_dispatch"))

    # 2. Video unlock & HDMI & unlimited & playback double-LUT (all in RAM via S5_MOD.BIN)
    checks.append(check_u32(prog, PROG_BASE, 0x86462C34, 0x06F15E30, "ptr_ntsc_wl"))
    checks.append(check_u32(prog, PROG_BASE, 0x86462C40, 0x06F15E9A, "ptr_pal_wl"))
    checks.append(check_u32(prog, PROG_BASE, 0x866931B8, 0x08A68B6C, "ptr_ntsc_ui"))
    checks.append(check_u32(prog, PROG_BASE, 0x866931D4, 0x08A68C84, "ptr_pal_ui"))
    checks.append(check_u16(prog, PROG_BASE, 0x868261B6, 0x4628, "video_time_limit"))
    checks.append(check_u16(prog, PROG_BASE, 0x866ACC9C, 0xD1E7, "hdmi_live_6k_1"))
    checks.append(check_u16(prog, PROG_BASE, 0x8664425C, 0xD17B, "hdmi_live_6k_2"))
    checks.append(check_u16(prog, PROG_BASE, 0x866AE770, 0xD013, "playback_double_lut"))

    # 3. Cinema mode (12 halfwords)
    cinema_sites = [
        (0x86514FBC, 0xD006, "yctdnr_hw_bypass"),
        (0x8652DA84, 0x201D, "vlog_main_yc_sharp"),
        (0x867CD284, 0x201E, "vlog_sec_edge_sharp"),
        (0x865256B4, 0x4879, "vlog_nr_55c6_0"),
        (0x865256B6, 0xF24D, "vlog_nr_55c6_1"),
        (0x865256B8, 0x433C, "vlog_nr_55c6_2"),
        (0x867C936A, 0x488B, "vlog_nr_9332_0"),
        (0x867C936C, 0xF64D, "vlog_nr_9332_1"),
        (0x867C936E, 0x734E, "vlog_nr_9332_2"),
        (0x86524AA8, 0x4891, "vlog_nr_4572_0"),
        (0x86524AAA, 0xF64E, "vlog_nr_4572_1"),
        (0x86524AAC, 0x61F4, "vlog_nr_4572_2"),
    ]
    for va, val, name in cinema_sites:
        checks.append(check_u16(prog, PROG_BASE, va, val, f"cinema_{name}"))

    # 4. TTL flash delay fix & FLASH120
    ttl_sites = [
        (0x864C9034, "00d2", "ttl_min_clamp"),
        (0x864C9080, "0120", "ttl_frame_split"),
        (0x864C90C8, "10b1", "ttl_pf1_sel"),
        (0x864C90CA, "40f21810", "ttl_pf1_val"),
        (0x864C90EE, "00b1", "ttl_single_pf"),
        (0x864C923E, "56f2cafa", "ttl_out6_entry"),
        (0x864C9254, "2df25bfc", "ttl_ae_drop"),
        (0x864C9346, "2df2e2fb", "ttl_out6_commit"),
        (0x864C93B6, "2df24afb", "ttl_ae_ready"),
        (0x864C93C0, "00d9", "ttl_ae_wait"),
        (0x864C9604, "0320cfe0", "ttl_out3_yield"),
        (0x864C98F6, "38b1", "ttl_merge_out3_4"),
        (0x86805A5E, "84f8a201", "flash120_hook"),
    ]
    for va, hx, name in ttl_sites:
        checks.append(check_bytes(prog, PROG_BASE, va, bytes.fromhex(hx), name))

    # 5. v1.1.0 New verified V2.90 hook sites (PR #103 playback, AF wobble, PR #111 burst, PR #85 hzoom, SafeFmt, GPS, Fn cleanup)
    checks.append(check_bytes(prog, PROG_BASE, 0x064335AA, bytes.fromhex("f4f759fc"), "v110_pr103_sd_playback_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0661148E, bytes.fromhex("15f093f9"), "v110_af_wobble_control_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x064A847C, bytes.fromhex("fff7bdfd"), "v110_pr111_eshut_burst_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065C14B8, bytes.fromhex("07f07cfc"), "v110_pr85_hzoom_lv_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06525B0A, bytes.fromhex("a3f053f9"), "v110_pr85_hzoom_af_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x063EAE94, bytes.fromhex("fff731ff"), "v110_safefmt_format_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066F0D72, bytes.fromhex("10b5ecb0"), "v110_gps_apply_16b_prologue"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0686A0E4, bytes.fromhex("5320cdf509f8"), "v110_fn_lut_clean_exit"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066B7898, bytes.fromhex("38b1032805d0072803d0"), "v110_ntsc_fps_admit_5hw"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0677A6E6, bytes.fromhex("a9f06bfe"), "v110_beauty_cdu_path_a"))
    checks.append(check_bytes(prog, PROG_BASE, 0x064C63F8, bytes.fromhex("0af0bbfd"), "v110_ttl_fast_burst_uart3"))
    # Deep AF-C 9-hook suite + V3 native menu copy + Always-On 120Hz TBL0/TBL18
    checks.append(check_bytes(prog, PROG_BASE, 0x06693104, bytes.fromhex("bef73bff"), "v110_vid_menu_copy_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0660257E, bytes.fromhex("fff73efc"), "v110_af_s2_decA_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0660276A, bytes.fromhex("fff748fb"), "v110_af_s2_decB_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065FEF2E, bytes.fromhex("24f021fc"), "v110_af_s3_peak_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066115DE, bytes.fromhex("fff7dcfe"), "v110_af_s3_motor_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065FE542, bytes.fromhex("fff759fd"), "v110_af_s4_multi_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065FE57E, bytes.fromhex("fff73bfd"), "v110_af_s4_sng_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065FE5BC, bytes.fromhex("fff71cfd"), "v110_af_s4_trk_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06606A18, bytes.fromhex("f7f752fc"), "v110_af_s4_sched_bl"))
    checks.append(check_u32(prog, PROG_BASE, 0x06FAF7F8 + 0x0C, 60, "v110_tbl0_stock_60fps"))
    checks.append(check_u32(prog, PROG_BASE, 0x06FAF8E8 + 0x0C, 60, "v110_tbl18_stock_60fps"))
    # Round-2 deep RE verified V2.90 hook & data sites (AF-S/AF-C, Burst speedup, 6K Photo 260M, 4K-A/True24p JT, OpenVG RGB565, AF Takeover, E-Shutter SFX)
    checks.append(check_bytes(prog, PROG_BASE, 0x067360E8, bytes.fromhex("e9f742fc"), "v110_afc_hold_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067360B6, bytes.fromhex("72f507f8"), "v110_burst_commit_eshut_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0647845E, bytes.fromhex("70b5"), "v110_eshut_sfx_mailbox_prologue"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06702C6A, bytes.fromhex("f8f778f9"), "v110_af_subj_takeover_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067027BC, bytes.fromhex("6ff0a5fd"), "v120_af_hw_face_fetch_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067F3938, bytes.fromhex("93f708fc"), "v120_af_pipe2_submit_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06702CBE, bytes.fromhex("f6f78fff"), "v120_af_focus_win_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06701836, bytes.fromhex("a0f53df9"), "v120_af_area_en_bl1"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06701856, bytes.fromhex("a0f52df9"), "v120_af_area_en_bl2"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0661DDF2, bytes.fromhex("83f65ffe"), "v120_af_area_en_bl3"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06703234, bytes.fromhex("044840f2"), "v110_af_hw_face_clear_fn"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065D9E78, bytes.fromhex("2de9fc41"), "v110_vg_create_image"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065D9EA0, bytes.fromhex("10b50446"), "v110_vg_destroy_image"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065D9EF0, bytes.fromhex("2de9f04f"), "v110_vg_image_subdata"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065DA020, bytes.fromhex("2de9ff5f"), "v110_vg_set_pixels"))
    checks.append(check_bytes(prog, PROG_BASE, 0x0661154C, bytes.fromhex("fff725ff"), "v110_afs_step_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x065FF0BA, bytes.fromhex("fdf703fa"), "v110_afs_confirm_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06602560, bytes.fromhex("fff7d1fe"), "v110_afc_hist_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067F3720, bytes.fromhex("75f71efb"), "v110_af_dsp_out_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067F380C, bytes.fromhex("49f7a2f9"), "v110_af_dsp_submit_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06702BA0, bytes.fromhex("fff7effb"), "v110_af_hw_face_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06702478, bytes.fromhex("00f0c6fe"), "v110_af_anm_en_1_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06702BDC, bytes.fromhex("00f014fb"), "v110_af_anm_en_2_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06701824, bytes.fromhex("01f0f0fc"), "v110_af_anm_en_3_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06701840, bytes.fromhex("01f0e2fc"), "v110_af_anm_en_4_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06701860, bytes.fromhex("01f0d2fc"), "v110_af_anm_en_5_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066F9CA2, bytes.fromhex("09f0b1fa"), "v110_af_anm_en_6_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06703188, bytes.fromhex("00f03ef8"), "v110_af_anm_en_7_bl"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06A077E8, bytes.fromhex("00c2eb0b"), "v110_6kphoto_200m_rec0"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06A0780C, bytes.fromhex("0f000000"), "v110_6kphoto_gop_rec0"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06A079B8, bytes.fromhex("00c2eb0b"), "v110_6kphoto_200m_rec1"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06A079DC, bytes.fromhex("0f000000"), "v110_6kphoto_gop_rec1"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067E7088, bytes.fromhex("fa030000"), "v110_jt_00ae"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067E708C, bytes.fromhex("fa030000"), "v110_jt_00af"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067E70A0, bytes.fromhex("fa030000"), "v110_jt_00b4"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067E70E8, bytes.fromhex("fa030000"), "v110_jt_00c6_fhd120"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067E70EC, bytes.fromhex("fa030000"), "v110_jt_00c7_fhd100"))
    checks.append(check_bytes(prog, PROG_BASE, 0x067E7120, bytes.fromhex("fa030000"), "v110_jt_00d4"))
    checks.append(check_bytes(prog, PROG_BASE, 0x066B78B4, bytes.fromhex("0228f8d00628f6d0"), "v110_pal_fps_admit_4"))
    checks.append(check_bytes(prog, PROG_BASE, 0x06FB0780, bytes.fromhex("c8fffa0616000000"), "v110_pal_dir1_ptr_cnt"))

    # 6. MBG3 hooks in 05_postboot1.bin (base 0x07267000) & 03_program tail cave
    mbg_hooks = [
        (0x8736D686, "2af00efa", "mbg_row"),
        (0x8736D442, "2af030fb", "mbg_empty_row"),
        (0x87372D2C, "fff788ff", "mbg_clear"),
        (0x8736A51C, "cef787fd", "mbg_sidebar_bg"),
        (0x8736A732, "cef77cfc", "mbg_sidebar_tab"),
        (0x87372D44, "faf706fb", "mbg_page"),
    ]
    for va, hx, name in mbg_hooks:
        checks.append(check_bytes(pb1, PB1_BASE, va, bytes.fromhex(hx), name))
    # UI colors in 05_postboot1.bin
    for va in (0x8744DB28, 0x8744DB3C, 0x8744DB50, 0x8744DB64, 0x8744DBA0, 0x8744DBB4, 0x8744DBC8):
        checks.append(check_u32(pb1, PB1_BASE, va, 322, f"mbg_color_322_{va:08x}"))
    for va in (0x8744DAD8, 0x8744DB00):
        checks.append(check_u32(pb1, PB1_BASE, va, 236, f"mbg_color_236_{va:08x}"))
    for va, orig in ((0x87369CFC, 0x1142), (0x8736A030, 0x1242),
                     (0x8736DE66, 0x20EC), (0x8736EC7C, 0x21EC), (0x87371A00, 0x20EC),
                     (0x8737299C, 0x22EC), (0x8736ABC2, 0x26EB), (0x8736ABCE, 0x26EC)):
        checks.append(check_u16(pb1, PB1_BASE, va, orig, f"mbg_insn_{va:08x}"))

    # 7. Code caves free space checks
    caves = [
        check_fill(prog, PROG_BASE, 0x06370000, 0x8700, 0xFF, "cave_06370000_fn2_ttl"),
        check_fill(prog, PROG_BASE, 0x070DD200, 0x0320, 0xFF, "cave_070DD200_video_tables"),
        check_fill(prog, PROG_BASE, 0x070F8000, 0x4000, 0xFF, "cave_070F8000_s5_loader"),
        check_fill(prog, PROG_BASE, 0x070FC000, 0x1000, 0xFF, "cave_070FC000_s5_mod_table"),
        check_fill(prog, PROG_BASE, 0x07100000, 0x100000, 0xFF, "cave_07100000_s5_mod_1mb"),
        check_fill(prog, PROG_BASE, 0x07200000, 0x4000, 0xFF, "cave_07200000_cc_state"),
        check_fill(prog, PROG_BASE, 0x0726102E, 0x5C30, 0xFF, "cave_0726102E_mbg3_engine"),
        check_fill(pb3, PB3_BASE, 0x879F7900, 0x200, 0xFF, "cave_879F7900_pb3_stub"),
        check_fill(pb3, PB3_BASE, 0x87C10000, 0xB0000, 0xFF, "cave_87C10000_mbg3_scratch_680kib"),
    ]

    # 8. V2 community modules & Phase 0 loader guards (in 03_program.bin / 05_postboot1.bin)
    v2_prog_checks = [
        (0x06642F5C, "7cf0e1fe", "v2_phys_key_gate_callsite"),
        (0x064BBE6A, "fff766fb", "v2_sd_fix_200ma_callsite"),
        (0x063CA3AE, "f5f732fd", "v2_sd_fix_blind_probe_callsite"),
        (0x063E5EF4, "fff791ff", "v2_sd_fix_wifi_uhs2_callsite"),
        (0x066866F8, "fff7eaff", "v2_hhrs_ibis_gate_callsite"),
        (0x06794B3E, "fff734ff", "v2_lvcnd_leaf_callsite"),
        (0x066AB30C, "b1f5e3fd", "v2_timelaps_state_callsite"),
        (0x068263CE, "fff7f5fe", "v2_fmtfac_rec_limit_callsite"),
        (0x066C0D9C, "78f131ff", "v2_shutoff_s4_callsite"),
        (0x066C113C, "78f161fd", "v2_shutoff_s6_callsite"),
        (0x06819028, "2bf015f9", "v2_mburst_capmode_callsite"),
        (0x066A29B4, "a1f14ffc", "v2_mburst_burst_start_callsite"),
        (0x067207F4, "f3f508fc", "v2_mburst_burst_lv_callsite"),
        (0x06710F66, "5ff0aefc", "v2_mburst_arm_hook_callsite"),
        # Newly verified V2.1 real hardware hooks
        (0x06664348, "fff7c0ff", "v2_flash120_dfd_exit_guard"),
        (0x0678DA14, "fef520fa", "v2_wfm_setconfig_bl"),
        (0x0678D9AC, "fef54dfb", "v2_vsc_setconfig_bl"),
        (0x0657A54E, "70b5a44c", "v2_mshut_stage1_prologue"),
        (0x0657A618, "10b50446", "v2_mshut_stage2_prologue"),
        (0x067B0A18, "10b53c4c", "v2_mshut_emerg_prologue"),
        (0x065DBF18, "8af6e5fb", "v2_hhrs_motion_get"),
        (0x068AB4FE, "bbf7f6f0", "v2_hhrs_motion_set"),
        (0x067C37EA, "01f02afb", "v2_hhrs_frame_cmd"),
        (0x0679E712, "c6f6b7ff", "v2_hhrs_fusion_queue"),
        (0x0671051A, "fff75bf9", "v2_timelaps_record_ae"),
        (0x066ABF9A, "12f099f8", "v2_timelaps_release_callsite"),
        (0x067E077A, "29f01cf9", "v2_af_boost_multi_callsite"),
        (0x067E07A6, "29f006f9", "v2_af_boost_sng_callsite"),
    ]
    for va, hx, name in v2_prog_checks:
        checks.append(check_bytes(prog, PROG_BASE, va, bytes.fromhex(hx), name))
    checks.append(check_bytes(pb1, PB1_BASE, 0x8727BEC2, bytes.fromhex("c2f081fb"), "v2_wfm_pb1_callsite"))
    checks.append(check_bytes(pb1, PB1_BASE, 0x8736368A, bytes.fromhex("10b50446"), "v2_cn_lang_osd_set_lang"))
    checks.append(check_bytes(pb1, PB1_BASE, 0x8727B8F4, bytes.fromhex("e7f0c9fe"), "v2_cn_lang_pb1_set_call"))
    checks.append(check_bytes(pb1, PB1_BASE, 0x873635D8, bytes.fromhex("bdf427dd"), "v2_cn_lang_pb1_get_call"))

    # v1.2.0 Source redline leak elimination & S5P3 package integrity guards
    import re
    import zlib

    def strip_c_comments(src: str) -> str:
        src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
        return re.sub(r"//.*", "", src)

    p_flash_code = strip_c_comments((REPO_ROOT / "plugins" / "p_flash.c").read_text(encoding="utf-8")).lower()
    p_sys_code = strip_c_comments((REPO_ROOT / "plugins" / "p_sys.c").read_text(encoding="utf-8")).lower()
    flash_no_red = ("0x86378" not in p_flash_code) and ("0x06378" not in p_flash_code)
    sys_no_osd = "0x0f000000" not in p_sys_code
    checks.append({"name": "v120_p_flash_zero_86378_redline", "va": "source", "expected": "absent", "actual": "absent" if flash_no_red else "FOUND", "passed": flash_no_red})
    checks.append({"name": "v120_p_sys_zero_0f000000_osd_write", "va": "source", "expected": "absent", "actual": "absent" if sys_no_osd else "FOUND", "passed": sys_no_osd})
    # Verify HHRS 3-arg signatures in p_photo.c (fixes all-in-one#12!)
    p_photo_txt = (REPO_ROOT / "plugins" / "p_photo.c").read_text(encoding="utf-8")
    hhrs_3arg_ok = ("hhrs_fuse_hook(uint32_t task, uint32_t worker, HhrsFusionArgs *arg_blk)" in p_photo_txt and
                    "hhrs_frame_hook(void *args, uint32_t cmd, uint32_t val)" in p_photo_txt)
    checks.append({"name": "v120_p_photo_hhrs_3arg_signatures", "va": "source", "expected": "3-arg", "actual": "3-arg" if hhrs_3arg_ok else "BROKEN", "passed": hhrs_3arg_ok})

    mods_dir = REPO_ROOT / "dist" / "MODS"
    list_txt = (mods_dir / "LIST.TXT").read_bytes()
    list_ascii_ok = all(b < 128 for b in list_txt) and all(
        ln.startswith("#") or not ln.strip() for ln in list_txt.decode("ascii", errors="ignore").splitlines()
    )
    checks.append({"name": "v120_mods_list_txt_ascii_default_off", "va": "dist/MODS/LIST.TXT", "expected": "ascii+commented", "actual": "ok" if list_ascii_ok else "bad", "passed": list_ascii_ok})
    for pkg_name in ("HELLO.S5P", "LIDAREYE.S5P", "MFASST.S5P", "CLEANSD.S5P", "MENUKEY.S5P", "ARIA.S5P", "HDRGM.S5P", "PBBATCH.S5P"):
        pfile = mods_dir / pkg_name
        if not pfile.is_file():
            checks.append({"name": f"v120_s5p3_{pkg_name}", "va": "dist/MODS", "expected": "present", "actual": "missing", "passed": False})
            continue
        blob = pfile.read_bytes()
        magic, abi, entry_off, payload_sz, bss_sz, rel_n, crc_exp, flags = struct.unpack_from("<4sIIIIIII", blob, 0)
        hdr_sz = 48 if (len(blob) >= 48 and blob[0x20:0x24] == b"S5VR") else 32
        body = blob[hdr_sz:]
        crc_act = zlib.crc32(body) & 0xFFFFFFFF
        ok_hdr = (magic == b"S5P3" and abi == 3 and flags == 0 and len(body) == payload_sz + rel_n * 4 and crc_act == crc_exp and (entry_off & 1) == 1)
        ok_ext = (hdr_sz == 48) if pkg_name == "LIDAREYE.S5P" else True
        # Scan payload with Capstone Thumb for zero VFP/NEON
        md_t = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
        vfp_hits = []
        for ins in md_t.disasm(body[:payload_sz], 0x07200000):
            if ins.mnemonic.startswith(("vadd", "vsub", "vmul", "vdiv", "vfma", "vcvt", "vpush", "vpop", "vldr", "vstr", "vmov", "vcmp", "vmrs")):
                vfp_hits.append(ins.mnemonic)
        passed = ok_hdr and ok_ext and not vfp_hits
        checks.append({
            "name": f"v120_s5p3_{pkg_name}",
            "va": f"hdr={hdr_sz}",
            "expected": "S5P3+CRC+zeroVFP",
            "actual": f"magic={magic!r},abi={abi},crc_ok={crc_act == crc_exp},ext={ok_ext},vfp={len(vfp_hits)}",
            "passed": passed,
        })

    # v1.2.0 reverse-engineering bugfix guards (AF/MF, shared 0x1D tail call, lang fallback, LUMIXLAB PB3 guard)
    p_af_src = (REPO_ROOT / "plugins" / "p_af.c").read_text(encoding="utf-8")
    p_af_code = strip_c_comments(p_af_src)
    checks.append({
        "name": "v120_p_af_filters_cmd_0x1d_and_fixes_mf_va",
        "va": "p_af.c",
        "expected": "r0 != 0x1Du && 0x08CC1818 && no 0x08CC84E2/0x08AA0CBF/0x090C6134",
        "actual": f"filter={'r0 != 0x1Du' in p_af_code}, mf_ok={'0x08CC1818' in p_af_code}, bad={any(x in p_af_code for x in ('0x08CC84E2','0x08AA0CBF','0x090C6134'))}",
        "passed": ("r0 != 0x1Du" in p_af_code) and ("0x08CC1818" in p_af_code) and not any(x in p_af_code for x in ("0x08CC84E2", "0x08AA0CBF", "0x090C6134")),
    })
    p_sys_code = strip_c_comments((REPO_ROOT / "plugins" / "p_sys.c").read_text(encoding="utf-8"))
    checks.append({
        "name": "v120_p_sys_lang_fallback_en_1",
        "va": "p_sys.c",
        "expected": "lang_id = 1u",
        "actual": "found" if "lang_id = 1u;" in p_sys_code else "missing",
        "passed": "lang_id = 1u;" in p_sys_code,
    })
    recmag_code = strip_c_comments((REPO_ROOT / "s5p3_pkgs" / "recmag.c").read_text(encoding="utf-8"))
    checks.append({
        "name": "v120_recmag_strictly_read_only",
        "va": "recmag.c",
        "expected": "zero writes to 0x0B3939D8",
        "actual": "ro" if "volatile uint8_t  *)(uintptr_t)RM_VA_REC_FLAG" not in recmag_code else "mut",
        "passed": "*(volatile" not in recmag_code,
    })
    llab_code = strip_c_comments((REPO_ROOT / "s5p3_pkgs" / "lumixlab.c").read_text(encoding="utf-8"))
    checks.append({
        "name": "v120_lumixlab_pb3_load_guard",
        "va": "lumixlab.c",
        "expected": "LL_PB3_LOAD_MAGIC checked before 0x87A00FFC",
        "actual": "ok" if "LL_PB3_LOAD_MAGIC" in llab_code and "LL_NET_BOOT_MARKER" in llab_code else "missing",
        "passed": "LL_PB3_LOAD_MAGIC" in llab_code and "LL_NET_BOOT_MARKER" in llab_code,
    })

    # Disassembly probes for VG_SCISSORING, WFM, and UI table usage
    disasms = {
        "vgSeti_0x065D93D6": disasm(prog, PROG_BASE, 0x065D93D6, 64),
        "vgGeti_0x065D9450": disasm(prog, PROG_BASE, 0x065D9450, 64),
        "AVIO_SetWfm_0x0678DA82": disasm(prog, PROG_BASE, 0x0678DA82, 96),
        "WfmHwEnable_0x0658BDC4": disasm(prog, PROG_BASE, 0x0658BDC4, 96),
        "VscHwEnable_0x0658BE06": disasm(prog, PROG_BASE, 0x0658BE06, 96),
        "AVIO_WfmForceMute_0x0678DB1C": disasm(prog, PROG_BASE, 0x0678DB1C, 96),
    }

    # Check references to 0x066931B8 / 0x066931D4 in 03_program
    ui_ptr_disasm = disasm(prog, PROG_BASE, 0x06693140, 180)
    disasms["ui_ptr_func_0x06693140"] = ui_ptr_disasm

    passed_guards = all(c["passed"] for c in checks)
    passed_caves = all(c["passed"] for c in caves)
    report = {
        "guards_count": len(checks),
        "guards_passed": sum(1 for c in checks if c["passed"]),
        "guards_all_passed": passed_guards,
        "caves_count": len(caves),
        "caves_passed": sum(1 for c in caves if c["passed"]),
        "caves_all_passed": passed_caves,
        "failed_items": [x for x in checks + caves if not x["passed"]],
        "checks": checks,
        "caves": caves,
        "disasms": disasms,
    }
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Static guards: {report['guards_passed']}/{report['guards_count']} passed")
    print(f"Code caves:    {report['caves_passed']}/{report['caves_count']} passed")
    if report["failed_items"]:
        print("FAILED ITEMS:", json.dumps(report["failed_items"], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
