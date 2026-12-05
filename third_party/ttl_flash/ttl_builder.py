"""Panasonic Lumix DC-S5 (FW 2.9) TTL Flash Shutter-Lag Optimizer (Volatile RAM Patch).

Removes redundant TTL pre-flash latency on DC-S5 (MC801, FW 2.9):
  - Stock dual pre-flash (60 fps LCD):                                  ~165-185 ms (10-11 frames)
  - --mode stock-opt   (dual pre-flash + 120fps + no split):            ~80-95 ms   (100% stock AE)
  - --mode safe-single (single + -2EV drop + 120fps + no out=3 wait):   ~45-59 ms   (keeps -2EV headroom)
  - --mode adaptive    (ADAPTIVE v4.5: APEX R=Sv-Av-Dv dynamic micro-
                        preflash ~19-35 ms + bounce/distance guard +
                        out=6 intercept + auto dynamic -2EV ~40-67 ms)
  - --fps-mode MODE    (flash120 | always120 | eco120 | stock60;
                        flash120 = auto 120fps with flash ON / 60fps OFF)
  - --pf-power N       (override non-adaptive pf1 power via movw r0, #N)
  - --no-min-clamp     (bypass camera-side flash min_pwr clamp @ 0x864C9034)
  - --amb-thresh N     (adaptive mode bright-zone threshold, default 38000)
  - --bright-min N     (adaptive mode bright-zone count threshold, default 6)
  - --no-bounce-report (adaptive compat mode: ignore bounce bit & D, Dv=0)

Coexists safely with the Live-View Preview patch (uses code caves 0x86378000..0x8637800F,
0x86378400..0x863784FF, and 0x86378500..0x863786FF, leaving 0x86370000..0x86377FFF and
0x86378100..0x863783FF completely untouched).

LCD + AF-C pre-shutter 120 fps uses pure 16-bit atomic data-table edits at
0x86FAF7F8 (table[0][0], slot 0x00) and 0x86FAF8E8 (table[0][12], slot 0x12):
zero hot-path code hooks, no torn instructions, and no slot-0x0F deadlock.

RAM-only (never touches Flash/EEPROM). Battery pull or `rollback` restores stock 100%.

Usage:
    python s5_ttl_fast.py status
    python s5_ttl_fast.py apply --mode adaptive --fps-mode flash120 [--amb-thresh 38000 --bright-min 6]
    python s5_ttl_fast.py apply --mode adaptive --fps-mode always120 [--no-bounce-report]
    python s5_ttl_fast.py apply --mode safe-single --fps-mode flash120
    python s5_ttl_fast.py apply --mode stock-opt --fps-mode flash120
    python s5_ttl_fast.py rollback
    python s5_ttl_fast.py capture [timeout]
"""
import struct
import sys
import time

CAVE = 0x86378000
CAVE_SIZE = 0x100

# ADAPTIVE v4.3 dedicated 512B cave in verified zero region 0x86378500..0x863786FF
# (leaves 0x86370000..0x86377FFF for live preview, 0x86378000..0F for 16B STUB,
#  0x86378100..3FF untouched, 0x86378400..FF for FLASH120).
ADAPTIVE_CAVE = 0x86378500
ADAPTIVE_CAVE_SIZE = 0x200
ADAPTIVE_GET_PF = ADAPTIVE_CAVE + 0x000
ADAPTIVE_AE_READY = ADAPTIVE_CAVE + 0x008
ADAPTIVE_CHECK_STABLE = ADAPTIVE_CAVE + 0x00E
ADAPTIVE_OUT6_COMMIT = ADAPTIVE_CAVE + 0x054
ADAPTIVE_OUT6_ENTRY = ADAPTIVE_CAVE + 0x060
ADAPTIVE_DECIDE = ADAPTIVE_CAVE + 0x07C
ADAPTIVE_STATE = ADAPTIVE_CAVE + 0x1E0
FOCUS_DIST_ADDR = 0x08B46B54     # u32 live lens focus distance in mm (150=0.15m, 1005=1m, 0x7fffffff=inf; <50 or >=0x80000000 invalid)
EXT_FLASH_STRUCT_ADDR = 0x090C51E8  # [r4+0x40]; +0x24 bit0: 1=direct, 0=bounce (90deg tilt verified on iT32; 0x00=unsupported)
ADAPTIVE_OFF_PF_LOW = 0x18C
ADAPTIVE_OFF_PF_MID = 0x194
ADAPTIVE_OFF_PF_HIGH = 0x19C
ADAPTIVE_OFF_PF_FALLBACK = 0x1AE

# Standalone flash-detect auto-120fps cave (strictly inside verified zero region 0x86378400..0x863784FF)
FLASH120_CAVE = 0x86378400
FLASH120_CAVE_SIZE = 0x100
FLASH120_STATE = FLASH120_CAVE + 0xF0
# Cold-path (0 Hz when idle) settings packet builder @ 0x86805A04 (18B after 0x86805A4C used by live-preview,
# zero collision!). Replaced with 3-step staged 16-bit writes via 00e0 (b +4) so torn instructions are impossible!
FLASH120_HOOK_ADDR = 0x86805A5E       # orig: strb.w r0, [r4, #0x1a2] (84f8a201)
FLASH120_HOOK_ORIG = bytes.fromhex("84f8a201")
FLASH120_HOOK_STAGE = bytes.fromhex("00e0")  # b #0x86805a62 (atomically skips 2nd halfword while updating)
EXT_FLASH_DET_ADDR = 0x08CC1824       # ui_cmd (u16): 0x0106/0x010F/0x0105 (hi=1) when flash mounted & ON, 0x0004 (hi=0) when removed/OFF; updated BEFORE 0x86805A5E & immune to Fn2 preview!
REQ_SLOTS_ADDR = 0x08AABA48           # req[20]; req[0]=2 lets native 60Hz arbitrator (0x866648C6) re-apply TBL0!
LIVE_FPS_ADDR = 0x08B44240            # live_fps (u32): 60 or 120

PF1_BUF_ADDR = 0x090C2ADC
PF2_BUF_ADDR = 0x090C2D32
SENSOR_MODE_ADDR = 0x08AAC218    # +0=mode_req (u32), +4=mode_act (u32)
SL_AE_BASE_ADDR = 0x08B44272     # +0=sl_tv, +8=sl_av, +0x36=sl_sv
ACT_AE_BASE_ADDR = 0x08B44746    # SL + 0x4d4: +0=act_av, +4=act_tv, +6=act_sv
LIVE_ACT_SV_ADDR = 0x08B4474C    # SL + 0x4da = ACT + 6

DEFAULT_AMB_THRESH = 38000
DEFAULT_BRIGHT_MIN = 6
DEFAULT_ADAPTIVE_PF_LOW = 271
DEFAULT_ADAPTIVE_PF_MID = 192
DEFAULT_ADAPTIVE_PF_HIGH = 135
DEFAULT_ADAPTIVE_PF_FALLBACK = 280
VALID_FPS_MODES = ("flash120", "always120", "eco120", "stock60")

# table[0][0] @ 0x86FAF7F8 (slot 0x00: LCD LiveView) & table[0][12] @ 0x86FAF8E8 (slot 0x12: AF/pre-shutter readout)
TBL0_ADDR = 0x86FAF7F8
TBL18_ADDR = 0x86FAF8E8
TBL0_PROFILES = {
    "STOCK":  (0, 0,  60, 0x08AAC02B),  # mode[0], 60 fps
    "EVF120": (0, 2, 120, 0x08AAC04C),  # mode[2], 120 fps full LiveView quality (verified on LCD!)
    "DFD120": (1, 5, 120, 0x08AAC0D0),  # mode[5], 120 fps DFD AF mode
}
TBL18_PROFILES = {
    "STOCK":  (0, 0,  60, 0x08AAC1D8),  # mode[0], 60 fps (stock AF/pre-shutter readout)
    "EVF120": (0, 2, 120, 0x08AAC04C),  # mode[2], 120 fps full LiveView quality (keeps 120fps during AF->TTL!)
    "DFD120": (1, 5, 120, 0x08AAC0D0),  # mode[5], 120 fps DFD AF mode
}


def _thumb_branch(src, dst, link=False):
    delta = dst - (src + 4)
    if not (-0x1000000 <= delta <= 0xFFFFFE) or (delta & 1):
        raise ValueError(f"Branch out of range/unaligned: {src:#x} -> {dst:#x} (delta={delta:#x})")
    sign = (delta >> 24) & 1
    i1 = (delta >> 23) & 1
    i2 = (delta >> 22) & 1
    imm10 = (delta >> 12) & 0x3FF
    imm11 = (delta >> 1) & 0x7FF
    j1 = ((i1 ^ 1) & 1) ^ sign
    j2 = ((i2 ^ 1) & 1) ^ sign
    base2 = 0xD000 if link else 0x9000
    return struct.pack(
        "<HH",
        0xF000 | (sign << 10) | imm10,
        base2 | (j1 << 13) | (j2 << 11) | imm11,
    )


def bw(src, dst):
    return _thumb_branch(src, dst, link=False)


def bl(src, dst):
    return _thumb_branch(src, dst, link=True)


def movw(rd, imm):
    if not (0 <= rd <= 12) or not (0 <= imm <= 0xFFFF):
        raise ValueError(f"movw out of range: r{rd}, #{imm}")
    imm4 = (imm >> 12) & 0xF
    i = (imm >> 11) & 1
    imm3 = (imm >> 8) & 0x7
    imm8 = imm & 0xFF
    hw1 = 0xF240 | (i << 10) | imm4
    hw2 = (imm3 << 12) | (rd << 8) | imm8
    return struct.pack("<HH", hw1, hw2)


def movw_r0(imm):
    return movw(0, imm)


def decode_movw_r0(raw4):
    if len(raw4) != 4:
        return None
    hw1, hw2 = struct.unpack("<HH", raw4)
    if (hw1 & 0xFBF0) != 0xF240 or (hw2 & 0x8F00) != 0x0000:
        return None
    imm4 = hw1 & 0xF
    i = (hw1 >> 10) & 1
    imm3 = (hw2 >> 12) & 0x7
    imm8 = hw2 & 0xFF
    return (imm4 << 12) | (i << 11) | (imm3 << 8) | imm8


def _ldr_pc16(pc, rt, target):
    base = (pc + 4) & ~3
    diff = target - base
    if diff < 0 or (diff & 3) or diff > 1020:
        raise ValueError(f"ldr_pc16 out of range: pc={pc:#x} target={target:#x}")
    return struct.pack("<H", 0x4800 | (rt << 8) | (diff >> 2))


def _cbz16(pc, rn, target, nonzero=False):
    diff = target - (pc + 4)
    if diff < 0 or (diff & 1) or diff > 126:
        raise ValueError(f"cbz16 out of range: pc={pc:#x} target={target:#x}")
    i = (diff >> 6) & 1
    imm5 = (diff >> 1) & 0x1F
    op = 0xB900 if nonzero else 0xB100
    return struct.pack("<H", op | (i << 9) | (imm5 << 3) | rn)


def _bcond16(pc, cond, target):
    diff = target - (pc + 4)
    if diff < -256 or diff > 254 or (diff & 1):
        raise ValueError(f"bcond16 out of range: pc={pc:#x} target={target:#x}")
    return struct.pack("<H", 0xD000 | (cond << 8) | ((diff >> 1) & 0xFF))


def _b16(pc, target):
    diff = target - (pc + 4)
    if diff < -2048 or diff > 2046 or (diff & 1):
        raise ValueError(f"b16 out of range: pc={pc:#x} target={target:#x}")
    return struct.pack("<H", 0xE000 | ((diff >> 1) & 0x7FF))


# 16-byte Thumb-2 stub at 0x86378000:
# Restores sl=0x08AB1078, r5=0x090C2F88, r7=1 and jumps directly from sub=3 -> out=3 (0x864C984E)
STUB = (
    bytes.fromhex("aa46024d0127")
    + bw(CAVE + 6, 0x864C984E)
    + bytes.fromhex("00bf")
    + struct.pack("<I", 0x090C2F88)
)


def build_adaptive_cave(
    amb_thresh=DEFAULT_AMB_THRESH,
    bright_min=DEFAULT_BRIGHT_MIN,
    pf_low=DEFAULT_ADAPTIVE_PF_LOW,
    pf_mid=DEFAULT_ADAPTIVE_PF_MID,
    pf_high=DEFAULT_ADAPTIVE_PF_HIGH,
    pf_fallback=DEFAULT_ADAPTIVE_PF_FALLBACK,
    bounce_report=True,
):
    """Build 512-byte Thumb-2 code cave at 0x86378500..0x863786FF for ADAPTIVE v4.5 TTL metering.

    Upgrades in v4.5 (over v4.4):
      - Invalid focus distance filter: signed `dist_mm < 50` (catches 0, 1..49mm bogus codes, AND
        0x80000000..0xFFFFFFFF invalid sentinels such as -1) is zeroed -> last_dist_mm=0, Dv=0.
        Valid infinity (0x7FFFFFFF) remains >= 8000 -> Dv=+1024.
      - Configurable `bounce_report` flag in ADAPTIVE_STATE[+0x1d] (1=flash reports bounce head via
        [ext+0x24] bit0; 0=flash does not report bounce / wireless trigger -> ignores [ext+0x24] & D,
        locks Dv=0, last_bounce=2, using pure Sv-Av + 144z + dynamic -2EV fallback).
      - Null/zero guard on [ext+0x24] == 0 so unpopulated flash bytes never trigger false bounce!

    Layout (0x86378500..0x863786FF, 512B):
      0x000..0x007 ( 8B): adaptive_get_pf_pwr() -> r0 = state.pf_pwr
      0x008..0x053 (76B): adaptive_ae_ready(r0=ae_obj, r1) + check_hw_stable(r0=ae_obj) @ +0x00E
      0x054..0x05F (12B): adaptive_out6_commit(r0=ae_obj, r1) @ 0x864C9346
      0x060..0x07B (28B): adaptive_out6_entry() @ 0x864C923E (calls 0x8671F7D6 + decide_core, defers -2EV)
      0x07C..0x093 (24B): adaptive_decide(r0=ae_obj, r1) @ 0x864C9254 (calls decide_core + optional -2EV)
      0x094..0x1CF      : adaptive_decide_core(r4=ctx) -> r0=pf_pwr, r1=skip_ae
      0x1D0..0x1DF (16B): shared literals {SENSOR_MODE_ADDR, SL_AE_BASE_ADDR, ADAPTIVE_STATE, FOCUS_DIST_ADDR}
      0x1E0..0x1FF (32B): ADAPTIVE_STATE (<HBBHBBhHIhhIHhBBH):
                          pf_pwr, skip_ae, tier, last_amb_max, last_bright, bright_min,
                          last_live_sv, amb_thresh, hit_count, last_act_av, last_eff_R, out6_hits,
                          last_dist_mm, last_dv, last_bounce (0=dir,1=bnc,2=compat), bounce_report (0/1), rsv
    """
    if not (0 <= amb_thresh <= 0xFFFF):
        raise ValueError(f"amb_thresh must be 0..65535 (got {amb_thresh})")
    if not (1 <= bright_min <= 144):
        raise ValueError(f"bright_min must be 1..144 (got {bright_min})")
    if not (1 <= pf_low <= 4095):
        raise ValueError(f"pf_low must be 1..4095 (got {pf_low})")
    if not (1 <= pf_mid <= 255):
        raise ValueError(f"pf_mid must be 1..255 (got {pf_mid})")
    if not (1 <= pf_high <= 255):
        raise ValueError(f"pf_high must be 1..255 (got {pf_high})")
    if not (1 <= pf_fallback <= 4095):
        raise ValueError(f"pf_fallback must be 1..4095 (got {pf_fallback})")

    base = ADAPTIVE_CAVE
    buf = bytearray(ADAPTIVE_CAVE_SIZE)

    LIT_SENS = base + 0x1D0
    LIT_SL = base + 0x1D4
    LIT_STATE = base + 0x1D8

    # --- 1) adaptive_get_pf_pwr @ +0x000 (6B + 2B pad = 8B) ---
    g = bytearray()
    g += _ldr_pc16(base + 0x000, 0, LIT_STATE)        # ldr r0, =ADAPTIVE_STATE
    g += bytes.fromhex("0088")                        # ldrh r0, [r0, #0]
    g += bytes.fromhex("7047")                        # bx lr
    g += bytes.fromhex("00bf")                        # nop (align +0x008)
    assert len(g) == 8
    buf[0x000:0x008] = g

    # --- 2) adaptive_ae_ready + check_hw_stable @ +0x008 (74B + 2B pad = 76B, 0x008..0x053) ---
    # Preserves r0, r1 when tail-calling 0x866F6A4E (skip_ae == 0).
    # Entry @ +0x00E (check_hw_stable): r0=ae_obj, clobbers r0-r3, returns 1 (stable) or 0 (transient).
    ae_off = 0x008
    a = bytearray()
    a += _ldr_pc16(base + ae_off + len(a), 2, LIT_STATE)      # +0x008: ldr r2, =ADAPTIVE_STATE
    a += bytes.fromhex("9378")                                # +0x00a: ldrb r3, [r2, #2] (skip_ae)
    a += _cbz16(base + ae_off + len(a), 3, base + 0x04E)      # +0x00c: cbz r3, tail_stock (0x04e)
    # --- check_hw_stable @ +0x00E ---
    assert ae_off + len(a) == 0x00E
    # Gate 0: sensor_mode settled (mode_req == mode_act @ 0x08AAC218)
    a += _ldr_pc16(base + ae_off + len(a), 2, LIT_SENS)       # +0x00e: ldr r2, =SENSOR_MODE_ADDR
    a += bytes.fromhex("1168")                                # +0x010: ldr r1, [r2, #0]
    a += bytes.fromhex("5368")                                # +0x012: ldr r3, [r2, #4]
    a += bytes.fromhex("9942")                                # +0x014: cmp r1, r3
    a += _bcond16(base + ae_off + len(a), 1, base + 0x04A)    # +0x016: bne ret_zero (0x04a)
    # Gate 1: AE hardware live & unblanked: ae_obj[+0xb7c]==1 && ae_obj[+0xb7e]==0
    a += bytes.fromhex("d0f87c1b")                            # +0x018: ldr.w r1, [r0, #0xb7c]
    a += bytes.fromhex("21f47f41")                            # +0x01c: bic.w r1, r1, #0xff00
    a += bytes.fromhex("0129")                                # +0x020: cmp r1, #1
    a += _bcond16(base + ae_off + len(a), 1, base + 0x04A)    # +0x022: bne ret_zero (0x04a)
    # Gate 2: CMOS exposure settled within +-32 (1/8 EV) on tv & sv
    a += _ldr_pc16(base + ae_off + len(a), 2, LIT_SL)         # +0x024: ldr r2, =SL_AE_BASE_ADDR
    a += bytes.fromhex("02f2d443")                            # +0x026: addw r3, r2, #0x4d4 (ACT_AE_BASE_ADDR)
    # Check tv: sl_tv=[r2,#0], act_tv=[r3,#4]
    a += bytes.fromhex("1088")                                # +0x02a: ldrh r0, [r2, #0]
    a += bytes.fromhex("9988")                                # +0x02c: ldrh r1, [r3, #4]
    a += bytes.fromhex("401a")                                # +0x02e: subs r0, r0, r1
    a += bytes.fromhex("2030")                                # +0x030: adds r0, #32
    a += bytes.fromhex("80b2")                                # +0x032: uxth r0, r0
    a += bytes.fromhex("4028")                                # +0x034: cmp r0, #64
    a += _bcond16(base + ae_off + len(a), 8, base + 0x04A)    # +0x036: bhi ret_zero (0x04a)
    # Check sv: sl_sv=[r2,#0x36], act_sv=[r3,#6]
    a += bytes.fromhex("d08e")                                # +0x038: ldrh r0, [r2, #0x36]
    a += bytes.fromhex("d988")                                # +0x03a: ldrh r1, [r3, #6]
    a += bytes.fromhex("401a")                                # +0x03c: subs r0, r0, r1
    a += bytes.fromhex("2030")                                # +0x03e: adds r0, #32
    a += bytes.fromhex("80b2")                                # +0x040: uxth r0, r0
    a += bytes.fromhex("4028")                                # +0x042: cmp r0, #64
    a += _bcond16(base + ae_off + len(a), 8, base + 0x04A)    # +0x044: bhi ret_zero (0x04a)
    # ret_one @ +0x046:
    a += bytes.fromhex("0120")                                # +0x046: movs r0, #1
    a += bytes.fromhex("7047")                                # +0x048: bx lr
    # ret_zero @ +0x04A:
    assert ae_off + len(a) == 0x04A
    a += bytes.fromhex("0020")                                # +0x04a: movs r0, #0
    a += bytes.fromhex("7047")                                # +0x04c: bx lr
    # tail_stock @ +0x04E:
    assert ae_off + len(a) == 0x04E
    a += bw(base + 0x04E, 0x866F6A4E)                         # +0x04e: b.w 0x866F6A4E
    a += bytes.fromhex("00bf")                                # +0x052: nop (align +0x054)
    assert ae_off + len(a) == 0x054
    buf[0x008:0x054] = a

    # --- 3) adaptive_out6_commit @ +0x054 (12B, 0x054..0x05F) ---
    # Hooked at 0x864C9346 (replaces stock `bl 0x866F6B0E` after out=6 finishes).
    # Preserves r0=ae_obj, r1=*(0x08AB1108) when tail-calling 0x866F6B0E (skip_ae==0).
    oc = bytearray()
    oc += _ldr_pc16(base + 0x054, 2, LIT_STATE)               # +0x054: ldr r2, =ADAPTIVE_STATE
    oc += bytes.fromhex("9378")                               # +0x056: ldrb r3, [r2, #2] (skip_ae)
    oc += _cbz16(base + 0x058, 3, base + 0x05C)               # +0x058: cbz r3, tail_drop
    oc += bytes.fromhex("7047")                               # +0x05a: bx lr
    oc += bw(base + 0x05C, 0x866F6B0E)                        # +0x05c: b.w 0x866F6B0E
    assert len(oc) == 12
    buf[0x054:0x060] = oc

    # --- 4) adaptive_out6_entry @ +0x060 (28B, 0x060..0x07B) ---
    # Hooked at 0x864C923E (replaces stock `bl 0x8671F7D6` when out6_flag >= 1 on Frame 0).
    # Calls 0x8671F7D6 first, increments out6_hits, runs adaptive_decide_core, updates caller [sp,#0x84],
    # and returns (deferring any -2EV drop to adaptive_out6_commit @ 0x864C9346).
    CORE_OFF = 0x094
    oe = bytearray()
    oe += bytes.fromhex("efb5")                               # +0x060: push {r0,r1,r2,r3,r5,r6,r7,lr} (32B -> [sp,#0xa4]==caller[sp,#0x84])
    oe += bl(base + 0x062, 0x8671F7D6)                        # +0x062: bl 0x8671F7D6 (stock slow-shutter LV exit)
    oe += _ldr_pc16(base + 0x066, 5, LIT_STATE)               # +0x066: ldr r5, =ADAPTIVE_STATE
    oe += bytes.fromhex("6a69")                               # +0x068: ldr r2, [r5, #0x14] (out6_hits)
    oe += bytes.fromhex("0132")                               # +0x06a: adds r2, #1
    oe += bytes.fromhex("6a61")                               # +0x06c: str r2, [r5, #0x14]
    oe += bl(base + 0x06E, base + CORE_OFF)                   # +0x06e: bl adaptive_decide_core -> r0=pf_pwr, r1=skip_ae
    oe += bytes.fromhex("2990")                               # +0x072: str r0, [sp, #0xa4] (update Frame 0 TX_CMD02 slot!)
    oe += bytes.fromhex("efbd")                               # +0x074: pop {r0,r1,r2,r3,r5,r6,r7,pc}
    oe += bytes.fromhex("00bf00bf00bf")                       # +0x076..0x07B: pad to +0x07C
    assert len(oe) == 0x1C
    buf[0x060:0x07C] = oe

    # --- 5) adaptive_decide @ +0x07C (24B, 0x07C..0x093) ---
    # Hooked at 0x864C9254 (normal Frame 0 path when out6_flag == 0).
    # Runs adaptive_decide_core, updates caller [sp,#0x84], and tail-calls 0x866F6B0E if skip_ae==0.
    dn = bytearray()
    dn += bytes.fromhex("efb5")                               # +0x07c: push {r0,r1,r2,r3,r5,r6,r7,lr} (32B)
    dn += bl(base + 0x07E, base + CORE_OFF)                   # +0x07e: bl adaptive_decide_core -> r0=pf_pwr, r1=skip_ae
    dn += bytes.fromhex("2990")                               # +0x082: str r0, [sp, #0xa4]
    dn += _cbz16(base + 0x084, 1, base + 0x088)               # +0x084: cbz r1, do_drop (skip_ae==0)
    dn += bytes.fromhex("efbd")                               # +0x086: pop {r0,r1,r2,r3,r5,r6,r7,pc}
    # do_drop @ +0x088:
    dn += bytes.fromhex("bde8ef40")                           # +0x088: pop.w {r0,r1,r2,r3,r5,r6,r7,lr}
    dn += bw(base + 0x08C, 0x866F6B0E)                        # +0x08c: b.w 0x866F6B0E
    dn += bytes.fromhex("00bf00bf")                           # +0x090..0x093: pad to +0x094
    assert len(dn) == 0x18
    buf[0x07C:0x094] = dn

    # --- 6) adaptive_decide_core @ +0x094 (ADAPTIVE v4.4) ---
    # Input: r4=ctx ([r4+0]=ae_obj, [r4+0x0c]=&ae_144_ptr, [r4+0x40]=ext_flash_struct).
    # Output: r0=pf_pwr, r1=skip_ae (0 or 1). Preserves r4, r8, r9; clobbers r0-r3, r5-r7.
    #
    # Physics (APEX 256/EV, identical to Canon E-TTL II / Nikon i-TTL / Sony ADI):
    #   - Reads live lens focus distance D (mm) @ 0x08B46B54 & flash head bounce flag ([ext+0x24] & 1 == 0)
    #   - Computes Dv = 512 * log2(D / 1024mm) via single-cycle Thumb-2 CLZ + UBFX (0=1m, -512=0.5m, +512=2m)
    #     * Bounce head tilted (bit0==0) -> Dv = +512 (+2 EV bounce loss baseline, ignores direct D)
    #     * No-distance manual lens (D==0) -> Dv = 0 (1m neutral baseline)
    #     * Far / Infinity (D >= 8000mm) -> Dv = +1024 (+4 EV cap)
    #   - Computes flash saturation risk R = act_sv - act_av - Dv
    #   - Stage 1 (-2EV fallback checks):
    #       tier=0 (BRIGHT):   bright_cnt >= bright_min (or null 144z ptr)
    #       tier=4 (UNSTABLE): check_hw_stable(ae_obj) == 0
    #       tier=5 (CLOSE/HOT): R + (256 if amb_max >= 30000 else 0) >= +384 (+1.5 EV ceiling guard)
    #   - Stage 2A (FAST path, skip_ae=1): R >= 0 -> pf_high(135), -384 <= R < 0 -> pf_mid(192), R < -384 -> pf_low(271)
    #   - Stage 2B (FALLBACK path, skip_ae=0, stock -2EV opens aperture wide open):
    #       Uses R_fb = act_sv - Dv:
    #         R_fb >= 768 -> pf_high(135, -4.25 EV total headroom!)
    #         384 <= R_fb < 768 -> pf_mid(192, -3.0 EV total headroom!)
    #         R_fb < 384 -> pf_fallback(280, stock -2.0 EV)
    LIT_DIST = base + 0x1DC
    d = bytearray()
    d += bytes.fromhex("2de90043")                            # push.w {r8, r9, lr}
    d += _ldr_pc16(base + CORE_OFF + len(d), 5, LIT_STATE)    # ldr r5, =ADAPTIVE_STATE
    d += bytes.fromhex("ea68")                                # ldr r2, [r5, #0x0c] (hit_count)
    d += bytes.fromhex("0132")                                # adds r2, #1
    d += bytes.fromhex("ea60")                                # str r2, [r5, #0x0c]
    d += bytes.fromhex("6989")                                # ldrh r1, [r5, #0x0a] (amb_thresh)
    d += bytes.fromhex("9027")                                # movs r7, #144 (default bright_cnt if null)
    d += bytes.fromhex("0022")                                # movs r2, #0 (default amb_max=0 if null)
    d += bytes.fromhex("e368")                                # ldr r3, [r4, #0x0c]
    off_cbz1 = len(d); d += b"\x00\x00"                       # cbz r3, null_ptr
    d += bytes.fromhex("1b68")                                # ldr r3, [r3, #0]
    off_cbz2 = len(d); d += b"\x00\x00"                       # cbz r3, null_ptr
    d += bytes.fromhex("0027")                                # movs r7, #0 (bright_cnt)
    d += bytes.fromhex("9026")                                # movs r6, #144
    off_loop = len(d)
    d += bytes.fromhex("53f8040b")                            # ldr r0, [r3], #4
    d += bytes.fromhex("9042")                                # cmp r0, r2
    d += bytes.fromhex("88bf")                                # it hi
    d += bytes.fromhex("0246")                                # movhi r2, r0
    d += bytes.fromhex("8842")                                # cmp r0, r1
    d += bytes.fromhex("28bf")                                # it hs
    d += bytes.fromhex("0137")                                # addhs r7, #1
    d += bytes.fromhex("013e")                                # subs r6, #1
    d += _bcond16(base + CORE_OFF + len(d), 1, base + CORE_OFF + off_loop)  # bne loop
    off_null = len(d)
    d[off_cbz1 : off_cbz1 + 2] = _cbz16(base + CORE_OFF + off_cbz1, 3, base + CORE_OFF + off_null)
    d[off_cbz2 : off_cbz2 + 2] = _cbz16(base + CORE_OFF + off_cbz2, 3, base + CORE_OFF + off_null)

    # Clamp amb_max to 0xFFFF, store to [r5, #4] and keep in r8
    d += movw(0, 0xFFFF)                                      # movw r0, #0xffff
    d += bytes.fromhex("8242")                                # cmp r2, r0
    d += bytes.fromhex("88bf")                                # it hi
    d += bytes.fromhex("0246")                                # movhi r2, r0
    d += bytes.fromhex("aa80")                                # strh r2, [r5, #4] (last_amb_max)
    d += bytes.fromhex("9046")                                # mov r8, r2 (keep amb_max in r8)
    d += bytes.fromhex("af71")                                # strb r7, [r5, #6] (last_bright)

    # Read lens focus distance (mm) @ 0x08B46B54 -> r0.
    # Filter unsupported / erroneous distances: signed r0 < 50 catches 0 (unchipped/manual lens),
    # 1..49mm (physically impossible / bogus code), AND 0x80000000..0xFFFFFFFF (invalid sentinel / -1),
    # while keeping valid 50mm..0x7FFFFFFF (including inf = 0x7FFFFFFF) intact!
    d += _ldr_pc16(base + CORE_OFF + len(d), 3, LIT_DIST)     # ldr r3, =FOCUS_DIST_ADDR
    d += bytes.fromhex("1868")                                # ldr r0, [r3, #0] (u32 dist_mm)
    d += bytes.fromhex("3228")                                # cmp r0, #50 (signed < 50 -> invalid!)
    d += bytes.fromhex("b8bf")                                # it lt
    d += bytes.fromhex("0020")                                # movlt r0, #0
    d += bytes.fromhex("0246")                                # mov r2, r0
    d += movw(1, 0xFFFF)                                      # movw r1, #0xffff
    d += bytes.fromhex("8a42")                                # cmp r2, r1
    d += bytes.fromhex("88bf")                                # it hi
    d += bytes.fromhex("0a46")                                # movhi r2, r1
    d += bytes.fromhex("2a83")                                # strh r2, [r5, #0x18] (last_dist_mm: 0=N/A, 0xFFFF=inf)

    # Check configurable bounce_report flag @ ADAPTIVE_STATE[+0x1d] (1=supports bounce report, 0=compat Dv=0)
    d += bytes.fromhex("697f")                                # ldrb r1, [r5, #0x1d] (bounce_report)
    off_cbnz_br = len(d); d += b"\x00\x00"                    # cbnz r1, check_bounce_hw
    # Compat path (flash does NOT report bounce / off-camera trigger): last_bounce=2, Dv=0 (pure Sv-Av)
    d += bytes.fromhex("0223")                                # movs r3, #2 (compat/no-bounce-report)
    d += bytes.fromhex("0022")                                # movs r2, #0 (Dv = 0 neutral 1m baseline)
    off_b_dv_compat = len(d); d += b"\x00\x00"                # b dv_done

    # Bounce-report enabled path: check [r4 + 0x40] + 0x24 bit0 (1=direct, 0=bounce; 0x00 byte=invalid -> direct)
    off_chk_bnc = len(d)
    d[off_cbnz_br : off_cbnz_br + 2] = _cbz16(base + CORE_OFF + off_cbnz_br, 1, base + CORE_OFF + off_chk_bnc, nonzero=True)
    d += bytes.fromhex("0023")                                # movs r3, #0 (bounce=0: DIRECT)
    d += bytes.fromhex("216c")                                # ldr r1, [r4, #0x40] (ext_flash)
    off_cbz_ext = len(d); d += b"\x00\x00"                    # cbz r1, calc_direct_dv
    d += bytes.fromhex("91f82410")                            # ldrb.w r1, [r1, #0x24]
    off_cbz_b24 = len(d); d += b"\x00\x00"                    # cbz r1, calc_direct_dv (0x00=unpopulated -> never false bounce!)
    d += bytes.fromhex("c907")                                # lsls r1, r1, #31 (bit0 -> N)
    off_bmi_direct = len(d); d += b"\x00\x00"                 # bmi calc_direct_dv (bit0==1 -> direct!)
    # Bounce path: bounce=1, Dv = +512 (+2 EV)
    d += bytes.fromhex("0123")                                # movs r3, #1 (bounce=1)
    d += movw(2, 512)                                         # movw r2, #512 (Dv = +2 EV)
    off_b_dv_done1 = len(d); d += b"\x00\x00"                 # b dv_done

    # Direct path: convert dist_mm (r0) to APEX Dv (r2)
    off_direct = len(d)
    d[off_cbz_ext : off_cbz_ext + 2] = _cbz16(base + CORE_OFF + off_cbz_ext, 1, base + CORE_OFF + off_direct)
    d[off_cbz_b24 : off_cbz_b24 + 2] = _cbz16(base + CORE_OFF + off_cbz_b24, 1, base + CORE_OFF + off_direct)
    d[off_bmi_direct : off_bmi_direct + 2] = _bcond16(base + CORE_OFF + off_bmi_direct, 4, base + CORE_OFF + off_direct)
    d += bytes.fromhex("0022")                                # movs r2, #0 (default Dv=0 if dist==0/invalid)
    off_cbz_d0 = len(d); d += b"\x00\x00"                     # cbz r0, dv_done (manual/unchipped/invalid lens)
    d += movw(1, 8000)                                        # movw r1, #8000 (8m cap)
    d += bytes.fromhex("8842")                                # cmp r0, r1
    off_blo_clz = len(d); d += b"\x00\x00"                    # blo do_clz
    d += movw(2, 1024)                                        # movw r2, #1024 (+4 EV cap for >=8m / inf)
    off_b_dv_done2 = len(d); d += b"\x00\x00"                 # b dv_done

    off_clz = len(d)
    d[off_blo_clz : off_blo_clz + 2] = _bcond16(base + CORE_OFF + off_blo_clz, 3, base + CORE_OFF + off_clz)
    d += bytes.fromhex("9628")                                # cmp r0, #150
    d += bytes.fromhex("38bf")                                # it lo
    d += bytes.fromhex("9620")                                # movlo r0, #150
    d += bytes.fromhex("b0fa80f1")                            # clz r1, r0 (z = clz(dist_mm))
    d += bytes.fromhex("8840")                                # lsls r0, r0, r1 (normalize MSB to bit31)
    d += bytes.fromhex("c0f38850")                            # ubfx r0, r0, #22, #9 (9-bit mantissa 0..511)
    d += bytes.fromhex("c1f11501")                            # rsb.w r1, r1, #21 (k - 10 = 21 - z)
    d += bytes.fromhex("00eb4122")                            # add.w r2, r0, r1, lsl #9 (Dv = ((21-z)<<9)+frac)

    off_dv_done = len(d)
    d[off_b_dv_compat : off_b_dv_compat + 2] = _b16(base + CORE_OFF + off_b_dv_compat, base + CORE_OFF + off_dv_done)
    d[off_b_dv_done1 : off_b_dv_done1 + 2] = _b16(base + CORE_OFF + off_b_dv_done1, base + CORE_OFF + off_dv_done)
    d[off_cbz_d0 : off_cbz_d0 + 2] = _cbz16(base + CORE_OFF + off_cbz_d0, 0, base + CORE_OFF + off_dv_done)
    d[off_b_dv_done2 : off_b_dv_done2 + 2] = _b16(base + CORE_OFF + off_b_dv_done2, base + CORE_OFF + off_dv_done)
    d += bytes.fromhex("2b77")                                # strb r3, [r5, #0x1c] (last_bounce: 0=dir,1=bnc,2=compat)
    d += bytes.fromhex("6a83")                                # strh r2, [r5, #0x1a] (last_dv)

    # Read ACT_AE: act_av=[ACT,#0], act_sv=[ACT,#6]; R = act_sv - act_av - Dv; R_fb = act_sv - Dv
    d += _ldr_pc16(base + CORE_OFF + len(d), 3, LIT_SL)       # ldr r3, =SL_AE_BASE_ADDR
    d += bytes.fromhex("03f2d443")                            # addw r3, r3, #0x4d4 (ACT_AE_BASE_ADDR)
    d += bytes.fromhex("1888")                                # ldrh r0, [r3, #0] (act_av)
    d += bytes.fromhex("d988")                                # ldrh r1, [r3, #6] (act_sv)
    d += bytes.fromhex("2981")                                # strh r1, [r5, #8] (last_live_sv)
    d += bytes.fromhex("2882")                                # strh r0, [r5, #0x10] (last_act_av)
    d += bytes.fromhex("09b2")                                # sxth r1, r1 (sign-extend act_sv)
    d += bytes.fromhex("00b2")                                # sxth r0, r0 (sign-extend act_av)
    d += bytes.fromhex("12b2")                                # sxth r2, r2 (sign-extend Dv)
    d += bytes.fromhex("891a")                                # subs r1, r1, r2 (r1 = R_fb = act_sv - Dv)
    d += bytes.fromhex("8946")                                # mov r9, r1 (save R_fb in r9 across check_hw_stable!)
    d += bytes.fromhex("0e1a")                                # subs r6, r1, r0 (r6 = R = act_sv - act_av - Dv)
    d += bytes.fromhex("6e82")                                # strh r6, [r5, #0x12] (last_eff_R)

    # Check 1: bright_cnt >= bright_min -> fallback tier=0 (BRIGHT)
    d += bytes.fromhex("0021")                                # movs r1, #0 (tier=0)
    d += bytes.fromhex("e879")                                # ldrb r0, [r5, #7] (bright_min)
    d += bytes.fromhex("8742")                                # cmp r7, r0
    off_bhs_fb = len(d); d += b"\x00\x00"                     # bhs do_fallback

    # Check 2: check_hw_stable(r0=[r4,#0]=ae_obj) == 0 -> fallback tier=4 (UNSTABLE)
    d += bytes.fromhex("2068")                                # ldr r0, [r4, #0] (ae_obj)
    d += bl(base + CORE_OFF + len(d), ADAPTIVE_CHECK_STABLE)  # bl check_hw_stable
    d += bytes.fromhex("0421")                                # movs r1, #4 (tier=4)
    off_cbz_fb = len(d); d += b"\x00\x00"                     # cbz r0, do_fallback

    # Check 3: Saturation ceiling guard -> fallback tier=5 (CLOSE/HOT)
    # R_eff = R + (256 if amb_max >= 30000 else 0); if R_eff >= +384 -> -2EV fallback!
    d += bytes.fromhex("3046")                                # mov r0, r6 (R)
    d += movw(3, 30000)                                       # movw r3, #30000
    d += bytes.fromhex("9845")                                # cmp r8, r3 (amb_max >= 30000?)
    d += bytes.fromhex("28bf")                                # it hs
    d += bytes.fromhex("00f58070")                            # addhs.w r0, r0, #256 (+1 EV headroom penalty)
    d += bytes.fromhex("0521")                                # movs r1, #5 (tier=5: CLOSE/HOT)
    d += bytes.fromhex("b0f5c07f")                            # cmp.w r0, #384
    off_bge_fb = len(d); d += b"\x00\x00"                     # bge do_fallback

    # Fast path (Stage 2A): skip_ae=1, branchless R = act_sv - act_av - Dv micro-preflash tiering
    d += bytes.fromhex("f611")                                # asrs r6, r6, #7 (floor(R / 128))
    d += bytes.fromhex("0336")                                # adds r6, #3 ([-3,0)->[0,3), >=0->[3,..))
    d += bytes.fromhex("0120")                                # movs r0, #1
    d += bytes.fromhex("a870")                                # strb r0, [r5, #2] (skip_ae=1)
    d += bytes.fromhex("0121")                                # movs r1, #1 (tier=1)
    off_pf_low = CORE_OFF + len(d)
    d += movw(0, pf_low)                                      # movw r0, #pf_low (default 271)
    d += bytes.fromhex("002e")                                # cmp r6, #0 (R >= -384?)
    d += bytes.fromhex("a4bf")                                # itt ge
    off_pf_mid = CORE_OFF + len(d)
    d += struct.pack("<H", 0x2000 | pf_mid)                   # movge r0, #pf_mid (default 192)
    d += bytes.fromhex("0221")                                # movge r1, #2
    d += bytes.fromhex("032e")                                # cmp r6, #3 (R >= 0?)
    d += bytes.fromhex("a4bf")                                # itt ge
    off_pf_high = CORE_OFF + len(d)
    d += struct.pack("<H", 0x2000 | pf_high)                  # movge r0, #pf_high (default 135)
    d += bytes.fromhex("0321")                                # movge r1, #3
    d += bytes.fromhex("2880")                                # strh r0, [r5, #0] (pf_pwr)
    d += bytes.fromhex("e970")                                # strb r1, [r5, #3] (tier)
    d += bytes.fromhex("0121")                                # movs r1, #1 (return skip_ae=1)
    d += bytes.fromhex("bde80083")                            # pop.w {r8, r9, pc}

    # do_fallback (Stage 2B): r1 = 0 (BRIGHT), 4 (UNSTABLE), or 5 (CLOSE/HOT)
    # Dynamically scales -2EV fallback pre-flash power by R_fb = act_sv - Dv (S5 opens lens wide open!)
    off_fb = len(d)
    d[off_bhs_fb : off_bhs_fb + 2] = _bcond16(base + CORE_OFF + off_bhs_fb, 2, base + CORE_OFF + off_fb)
    d[off_cbz_fb : off_cbz_fb + 2] = _cbz16(base + CORE_OFF + off_cbz_fb, 0, base + CORE_OFF + off_fb)
    d[off_bge_fb : off_bge_fb + 2] = _bcond16(base + CORE_OFF + off_bge_fb, 10, base + CORE_OFF + off_fb)
    d += bytes.fromhex("4feae912")                            # asr.w r2, r9, #7 (floor(R_fb / 128))
    off_pf_fb = CORE_OFF + len(d)
    d += movw(0, pf_fallback)                                 # movw r0, #pf_fallback (default 280, high16=0!)
    d += bytes.fromhex("032a")                                # cmp r2, #3 (R_fb >= 384?)
    d += bytes.fromhex("a8bf")                                # it ge
    d += struct.pack("<H", 0x2000 | pf_mid)                   # movge r0, #pf_mid (default 192, -3 EV total!)
    d += bytes.fromhex("062a")                                # cmp r2, #6 (R_fb >= 768?)
    d += bytes.fromhex("a8bf")                                # it ge
    d += struct.pack("<H", 0x2000 | pf_high)                  # movge r0, #pf_high (default 135, -4.25 EV total!)
    d += bytes.fromhex("2860")                                # str  r0, [r5, #0] (pf_pwr=r0, skip_ae=0)
    d += bytes.fromhex("e970")                                # strb r1, [r5, #3] (tier=0, 4, or 5)
    d += bytes.fromhex("0021")                                # movs r1, #0 (return skip_ae=0)
    d += bytes.fromhex("bde80083")                            # pop.w {r8, r9, pc}

    assert CORE_OFF + len(d) <= 0x1D0, f"ADAPTIVE v4.4 code overflow: {CORE_OFF + len(d):#x} > 0x1D0"
    assert (off_pf_low, off_pf_mid, off_pf_high, off_pf_fb) == (
        ADAPTIVE_OFF_PF_LOW, ADAPTIVE_OFF_PF_MID, ADAPTIVE_OFF_PF_HIGH, ADAPTIVE_OFF_PF_FALLBACK
    ), f"Update ADAPTIVE_OFF_PF_* constants to {(hex(off_pf_low), hex(off_pf_mid), hex(off_pf_high), hex(off_pf_fb))}"
    buf[CORE_OFF : CORE_OFF + len(d)] = d

    # --- 7) Shared 4-word literal pool @ +0x1D0 (16B) ---
    buf[0x1D0:0x1E0] = struct.pack("<IIII", SENSOR_MODE_ADDR, SL_AE_BASE_ADDR, ADAPTIVE_STATE, FOCUS_DIST_ADDR)

    # --- 8) Initial ADAPTIVE_STATE @ +0x1E0 (32B) ---
    br_val = 1 if bounce_report else 0
    init_bnc = 0 if bounce_report else 2
    buf[0x1E0:0x200] = struct.pack(
        "<HBBHBBhHIhhIHhBBH",
        pf_low, 0, 0, 0, 0, bright_min, 0, amb_thresh, 0, 0, 0, 0, 0, 0, init_bnc, br_val, 0
    )
    return bytes(buf)


def build_flash120_cave(dfd120=False):
    """Build 256-byte Thumb-2 code cave at 0x86378400 for standalone flash-detect auto-120fps.

    Hooked at 0x86805A5E (0 Hz cold-path settings packet builder 0x86805A04, replacing `strb.w r0, [r4, #0x1a2]`;
    uses 3-step `00e0` staged branch replacement for 100% tear-free install/removal and zero collision with
    live-preview's 0x86805A4C hook):
      - Executes displaced `strb.w r0, [r4, #0x1a2]` first, preserving all registers r0-r5.
      - Reads external flash active flag `ext18 = *(u32*)0x08CA9744` (non-zero when mounted & ON).
      - If ext18 != 0 and TBL0.fps != 120: writes EVF120/DFD120 to TBL0 & TBL18, sets req[0]=2 if req[0]==1.
      - If ext18 == 0 and TBL0.fps != 60:  restores STOCK 60fps to TBL0 & TBL18, sets req[0]=2 if req[0]==1.
      - Camera's own unmodified 60 Hz arbitrator (0x866648C6 -> 0x866646B4) picks up req[0]=2 on the next frame
        and cleanly commits 60 <-> 120 fps with zero EVF/MENU toggle and zero slot-0x0F risk.

    Layout (0x86378400..0x863784FF):
      0x00..0xBF: Thumb-2 handler (padded with 0x00 to 0xC0)
      0xC0..0xDF: literal pool (7 words)
      0xE0..0xEF: HI120 profile {f1, sidx, fps, cfg} (16B)
      0xF0..0xFF: FLASH120_STATE {u32 hits, u32 last_ext18, u32 switches, u8 active, u8 dfd120, u16 rsv}
    """
    buf = bytearray(FLASH120_CAVE_SIZE)
    base = FLASH120_CAVE
    LIT_STATE = base + 0xC0
    LIT_EXT = base + 0xC4
    LIT_TBL0 = base + 0xC8
    LIT_HI = base + 0xCC
    LIT_STK0 = base + 0xD0
    LIT_STK18 = base + 0xD4
    LIT_REQ0 = base + 0xD8
    LIT_FPS = base + 0xDC

    # FLASH120_STATE @ 0xF0 (16B):
    #   +0x00: u32 hits
    #   +0x04: u32 last_ui_cmd
    #   +0x08: u32 switches (actual req[0]=2 nudges)
    #   +0x0C: u8  active (0=60fps, 1=120fps, 0xFF=init)
    #   +0x0D: u8  dfd120
    #   +0x0E: u8  pending_nudge (1 ONLY after real TBL0 60<->120 edge; cleared once live_fps==target_fps!)
    #   +0x0F: u8  rsv
    c = bytearray()
    c += FLASH120_HOOK_ORIG                               # 0x00: strb.w r0, [r4, #0x1a2] (displaced orig insn)
    c += bytes.fromhex("3fb5")                            # 0x04: push {r0, r1, r2, r3, r4, r5, lr}
    c += _ldr_pc16(base + len(c), 4, LIT_STATE)           # ldr r4, =FLASH120_STATE
    c += bytes.fromhex("2068")                            # ldr r0, [r4, #0] (hits)
    c += bytes.fromhex("0130")                            # adds r0, #1
    c += bytes.fromhex("2060")                            # str r0, [r4, #0]
    c += _ldr_pc16(base + len(c), 1, LIT_EXT)             # ldr r1, =EXT_FLASH_DET_ADDR (0x08CC1824)
    c += bytes.fromhex("0888")                            # ldrh r0, [r1, #0] (ui_cmd)
    c += bytes.fromhex("6060")                            # str r0, [r4, #4] (last_ui_cmd)
    c += bytes.fromhex("c0b2")                            # uxtb r0, r0 (0x04=no flash, >=0x05=mounted)
    c += _ldr_pc16(base + len(c), 5, LIT_TBL0)            # ldr r5, =TBL0_ADDR (0x86FAF7F8)
    c += bytes.fromhex("0428")                            # cmp r0, #4
    off_bls_stock = len(c)
    c += b"\x00\x00"                                      # bls want_stock

    # want_hi120:
    c += bytes.fromhex("e968")                            # ldr r1, [r5, #0x0c] (TBL0.fps)
    c += bytes.fromhex("7829")                            # cmp r1, #120
    off_beq_chk1 = len(c)
    c += b"\x00\x00"                                      # beq chk_hi (no edge; only finish pending_nudge if set)
    c += _ldr_pc16(base + len(c), 0, LIT_HI)              # ldr r0, =HI_PROFILE (0x863784E0)
    c += bytes.fromhex("4168")                            # ldr r1, [r0, #4]  (sidx)
    c += bytes.fromhex("8268")                            # ldr r2, [r0, #8]  (fps=120)
    c += bytes.fromhex("c368")                            # ldr r3, [r0, #12] (cfg)
    c += bytes.fromhex("0068")                            # ldr r0, [r0, #0]  (f1)
    c += bytes.fromhex("6860")                            # str r0, [r5, #0x04] (TBL0.f1)
    c += bytes.fromhex("a960")                            # str r1, [r5, #0x08] (TBL0.sidx)
    c += bytes.fromhex("ea60")                            # str r2, [r5, #0x0c] (TBL0.fps)
    c += bytes.fromhex("2b61")                            # str r3, [r5, #0x10] (TBL0.cfg)
    c += bytes.fromhex("c5f8f400")                        # str.w r0, [r5, #0xf4] (TBL18.f1)
    c += bytes.fromhex("c5f8f810")                        # str.w r1, [r5, #0xf8] (TBL18.sidx)
    c += bytes.fromhex("c5f8fc20")                        # str.w r2, [r5, #0xfc] (TBL18.fps)
    c += bytes.fromhex("c5f80031")                        # str.w r3, [r5, #0x100] (TBL18.cfg)
    c += bytes.fromhex("0120")                            # movs r0, #1
    c += bytes.fromhex("a073")                            # strb r0, [r4, #0x0e] (pending_nudge = 1 on REAL edge!)
    off_chk_hi = len(c)
    c += bytes.fromhex("0120")                            # movs r0, #1 (active=1)
    c += bytes.fromhex("7822")                            # movs r2, #120 (target_fps)
    off_b_check = len(c)
    c += b"\x00\x00"                                      # b check_nudge

    # want_stock:
    off_want_stock = len(c)
    c += bytes.fromhex("e968")                            # ldr r1, [r5, #0x0c] (TBL0.fps)
    c += bytes.fromhex("3c29")                            # cmp r1, #60
    off_beq_chk2 = len(c)
    c += b"\x00\x00"                                      # beq chk_stk (no edge; only finish pending_nudge if set)
    c += bytes.fromhex("0020")                            # movs r0, #0
    c += bytes.fromhex("3c22")                            # movs r2, #60
    c += _ldr_pc16(base + len(c), 1, LIT_STK0)            # ldr r1, =0x08AAC02B (STOCK TBL0 cfg)
    c += _ldr_pc16(base + len(c), 3, LIT_STK18)           # ldr r3, =0x08AAC1D8 (STOCK TBL18 cfg)
    c += bytes.fromhex("6860")                            # str r0, [r5, #0x04] (TBL0.f1=0)
    c += bytes.fromhex("a860")                            # str r0, [r5, #0x08] (TBL0.sidx=0)
    c += bytes.fromhex("ea60")                            # str r2, [r5, #0x0c] (TBL0.fps=60)
    c += bytes.fromhex("2961")                            # str r1, [r5, #0x10] (TBL0.cfg)
    c += bytes.fromhex("c5f8f400")                        # str.w r0, [r5, #0xf4] (TBL18.f1=0)
    c += bytes.fromhex("c5f8f800")                        # str.w r0, [r5, #0xf8] (TBL18.sidx=0)
    c += bytes.fromhex("c5f8fc20")                        # str.w r2, [r5, #0xfc] (TBL18.fps=60)
    c += bytes.fromhex("c5f80031")                        # str.w r3, [r5, #0x100] (TBL18.cfg)
    c += bytes.fromhex("0120")                            # movs r0, #1
    c += bytes.fromhex("a073")                            # strb r0, [r4, #0x0e] (pending_nudge = 1 on REAL edge!)
    off_chk_stk = len(c)
    c += bytes.fromhex("0020")                            # movs r0, #0 (active=0)
    c += bytes.fromhex("3c22")                            # movs r2, #60 (target_fps)

    # check_nudge: r0 = active (0/1), r2 = target_fps (60/120)
    # CRITICAL SAFETY: NEVER nudge req[0]=2 unless pending_nudge==1 (real flash attach/detach edge)!
    # This prevents nudging during post-shutter 60fps blackout which would wedge sensor_mode=(5,5) sv=0!
    off_check_nudge = len(c)
    c += bytes.fromhex("2073")                            # strb r0, [r4, #0x0c] (state.active)
    c += bytes.fromhex("a17b")                            # ldrb r1, [r4, #0x0e] (pending_nudge)
    off_cbz_done = len(c)
    c += b"\x00\x00"                                      # cbz r1, done (ZERO writes during normal shooting!)
    c += _ldr_pc16(base + len(c), 3, LIT_FPS)             # ldr r3, =LIVE_FPS_ADDR (0x08B44240)
    c += bytes.fromhex("1b68")                            # ldr r3, [r3, #0] (live_fps)
    c += bytes.fromhex("9342")                            # cmp r3, r2
    off_beq_clear = len(c)
    c += b"\x00\x00"                                      # beq clear_pending (reached target_fps -> disarm!)
    c += _ldr_pc16(base + len(c), 1, LIT_REQ0)            # ldr r1, =REQ_SLOTS_ADDR (0x08AABA48)
    c += bytes.fromhex("51f8143c")                        # ldr.w r3, [r1, #-0x14] (0x08AABA34 = ARB state; must be 0!)
    off_cbnz_done1 = len(c)
    c += b"\x00\x00"                                      # cbnz r3, done (arbitrator busy -> wait!)
    # Check ALL other sensor slots req[1..19] == 0 (protects EVF, AF, shutter, playback, power-save!)
    c += bytes.fromhex("0a1d")                            # adds r2, r1, #4 (&req[1])
    c += bytes.fromhex("1323")                            # movs r3, #19
    off_slot_loop = len(c)
    c += bytes.fromhex("52f8040b")                        # ldr r0, [r2], #4
    off_cbnz_slot = len(c)
    c += b"\x00\x00"                                      # cbnz r0, done (any other slot active -> wait!)
    c += bytes.fromhex("013b")                            # subs r3, #1
    c += _bcond16(base + len(c), 1, base + off_slot_loop) # bne slot_loop
    c += bytes.fromhex("0a68")                            # ldr r2, [r1, #0] (req[0])
    c += bytes.fromhex("012a")                            # cmp r2, #1
    off_bne_done = len(c)
    c += b"\x00\x00"                                      # bne done (playback/other slot -> wait!)
    c += bytes.fromhex("0222")                            # movs r2, #2
    c += bytes.fromhex("0a60")                            # str r2, [r1, #0] (req[0] = 2 -> native refresh!)
    c += bytes.fromhex("a068")                            # ldr r0, [r4, #0x08] (switches++)
    c += bytes.fromhex("0130")                            # adds r0, #1
    c += bytes.fromhex("a060")                            # str r0, [r4, #0x08]
    off_b_done = len(c)
    c += b"\x00\x00"                                      # b done

    # clear_pending:
    off_clear = len(c)
    c += bytes.fromhex("0020")                            # movs r0, #0
    c += bytes.fromhex("a073")                            # strb r0, [r4, #0x0e] (pending_nudge = 0)

    # done:
    off_done = len(c)
    c += bytes.fromhex("3fbd")                            # pop {r0, r1, r2, r3, r4, r5, pc}

    # Patch local branches
    c[off_bls_stock : off_bls_stock + 2] = _bcond16(base + off_bls_stock, 9, base + off_want_stock)
    c[off_beq_chk1 : off_beq_chk1 + 2] = _bcond16(base + off_beq_chk1, 0, base + off_chk_hi)
    c[off_b_check : off_b_check + 2] = _b16(base + off_b_check, base + off_check_nudge)
    c[off_beq_chk2 : off_beq_chk2 + 2] = _bcond16(base + off_beq_chk2, 0, base + off_chk_stk)
    c[off_cbz_done : off_cbz_done + 2] = _cbz16(base + off_cbz_done, 1, base + off_done)
    c[off_beq_clear : off_beq_clear + 2] = _bcond16(base + off_beq_clear, 0, base + off_clear)
    c[off_cbnz_done1 : off_cbnz_done1 + 2] = _cbz16(base + off_cbnz_done1, 3, base + off_done, nonzero=True)
    c[off_cbnz_slot : off_cbnz_slot + 2] = _cbz16(base + off_cbnz_slot, 0, base + off_done, nonzero=True)
    c[off_bne_done : off_bne_done + 2] = _bcond16(base + off_bne_done, 1, base + off_done)
    c[off_b_done : off_b_done + 2] = _b16(base + off_b_done, base + off_done)

    assert len(c) <= 0xC0, f"flash120 cave code overflow: {len(c)}B > 192B"
    buf[:len(c)] = c

    # Literal pool @ 0xC0..0xDF (8 words)
    buf[0xC0:0xE0] = struct.pack(
        "<8I",
        FLASH120_STATE,
        EXT_FLASH_DET_ADDR,
        TBL0_ADDR,
        base + 0xE0,
        TBL0_PROFILES["STOCK"][3],
        TBL18_PROFILES["STOCK"][3],
        REQ_SLOTS_ADDR,
        LIVE_FPS_ADDR,
    )
    # HI120 profile @ 0xE0..0xEF
    hi_name = "DFD120" if dfd120 else "EVF120"
    buf[0xE0:0xF0] = struct.pack("<4I", *TBL0_PROFILES[hi_name])
    # Initial FLASH120_STATE @ 0xF0..0xFF: pending_nudge=0
    buf[0xF0:0x100] = struct.pack("<IIIBBBB", 0, 0, 0, 0xFF, 1 if dfd120 else 0, 0, 0)
    return bytes(buf)


BL_FLASH120 = bl(FLASH120_HOOK_ADDR, FLASH120_CAVE)


# ==============================================================================
# MBURST v1.4 (512-byte code cave at 0x86378700..0x863788FF)
# Fixes M-mode flash high-speed continuous shooting throttling on DC-S5
# ==============================================================================

MBURST_CAVE = 0x86378700
MBURST_CAVE_SIZE = 0x200
MBURST_STATE_ADDR = 0x86378880
MBURST_MAGIC_EN = 0x4D420401
MBURST_FL_BASE = 0x08B441EC
MBURST_DIAG_HNDL = 0x08C9AA98
MBURST_FIRE_CFG = 0x090C4B54
MBURST_FN_GET_UIFLASH = 0x86844256
MBURST_FN_EN_A_GATE = 0x866B1816
MBURST_FN_FLASH_LV_CHK = 0x86514008
MBURST_FN_IS_FLASH_NEED = 0x86734A10
MBURST_FN_PRE_ARM_HOOKED = 0x867708C6
MBURST_FN_HW_TIMER = 0x866C19E2


def _enc_push16(regs_mask, lr=False):
    return struct.pack("<H", 0xB400 | (0x0100 if lr else 0) | regs_mask)


def _enc_pop16(regs_mask, pc=False):
    return struct.pack("<H", 0xBC00 | (0x0100 if pc else 0) | regs_mask)


def _enc_pop_w(regs_mask, lr=False, pc=False):
    m = regs_mask | (0x4000 if lr else 0) | (0x8000 if pc else 0)
    return struct.pack("<HH", 0xE8BD, m)


def _enc_ldrb_w(rt, rn, imm12):
    return struct.pack("<HH", 0xF890 | rn, (rt << 12) | imm12)


def _enc_strb_w(rt, rn, imm12):
    return struct.pack("<HH", 0xF880 | rn, (rt << 12) | imm12)


def build_mburst_cave(enabled=1):
    """Build 512-byte Thumb-2 code cave at 0x86378700..0x863788FF for MBURST v1.4."""
    syms = {}
    for _pass in range(2):
        buf = bytearray()

        def pc():
            return MBURST_CAVE + len(buf)

        def mark(name):
            syms[name] = pc()

        def emit(b):
            buf.extend(b)

        def addr(name, aligned4=False):
            if name in syms:
                return syms[name]
            p = pc() + 4
            return (p + 3) & ~3 if aligned4 else p

        # 1. m_capmode_uiflash (0x86819028 & 0x866A29B4)
        mark("m_capmode_uiflash")
        emit(_enc_push16((1 << 0) | (1 << 1) | (1 << 4), lr=True))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("cap_stock")))
        emit(struct.pack("<H", 0x8961))          # ldrh r1, [r4, #0x0a]
        emit(struct.pack("<H", 0x3101))          # adds r1, #1
        emit(struct.pack("<H", 0x8161))          # strh r1, [r4, #0x0a]
        emit(struct.pack("<H", 0x2005))          # movs r0, #5
        emit(struct.pack("<H", 0xB002))          # add sp, #8
        emit(_enc_pop16(1 << 4, pc=True))
        mark("cap_stock")
        emit(_enc_pop_w((1 << 0) | (1 << 1) | (1 << 4), lr=True))
        emit(bw(pc(), MBURST_FN_GET_UIFLASH))

        # 2. m_burst_lv_gate (0x867207F4: bl 0x86514008)
        mark("m_burst_lv_gate")
        emit(_enc_push16(1 << 4, lr=True))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("blv_stock")))
        emit(struct.pack("<H", 0x88E1))          # ldrh r1, [r4, #0x06]
        emit(struct.pack("<H", 0x3101))          # adds r1, #1
        emit(struct.pack("<H", 0x80E1))          # strh r1, [r4, #0x06]
        emit(struct.pack("<H", 0x2000))          # movs r0, #0
        emit(_enc_pop16(1 << 4, pc=True))
        mark("blv_stock")
        emit(_enc_pop_w(1 << 4, lr=True))
        emit(bw(pc(), MBURST_FN_FLASH_LV_CHK))

        # 3. m_upper_gate (0x866A28F0)
        mark("m_upper_gate")
        emit(_enc_push16(1 << 4, lr=True))
        emit(_ldr_pc16(pc(), 4, addr("lit_state", True)))
        emit(bl(pc(), MBURST_FN_HW_TIMER))
        emit(struct.pack("<H", 0x69E1))
        emit(struct.pack("<HH", 0xF001, 0x0207))
        emit(struct.pack("<HH", 0xF104, 0x0340))
        emit(struct.pack("<HH", 0xF843, 0x0022))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("upper_stock")))
        emit(struct.pack("<H", 0x88A1))
        emit(struct.pack("<H", 0x3101))
        emit(struct.pack("<H", 0x80A1))
        emit(struct.pack("<H", 0x2000))
        emit(_enc_pop16(1 << 4, pc=True))
        mark("upper_stock")
        emit(_enc_pop_w(1 << 4, lr=True))
        emit(bw(pc(), MBURST_FN_EN_A_GATE))

        # 4. m_lv_gate (0x86720C46)
        mark("m_lv_gate")
        emit(_enc_push16(1 << 4, lr=True))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("skip_stock")))
        emit(struct.pack("<H", 0x8921))
        emit(struct.pack("<H", 0x3101))
        emit(struct.pack("<H", 0x8121))
        emit(struct.pack("<H", 0x2000))
        emit(_enc_pop16(1 << 4, pc=True))

        # 5. m_seq_skip (0x866D1B92)
        mark("m_seq_skip")
        emit(_enc_push16(1 << 4, lr=True))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("skip_stock")))
        emit(struct.pack("<H", 0x89E1))
        emit(struct.pack("<H", 0x3101))
        emit(struct.pack("<H", 0x81E1))
        emit(bl(pc(), MBURST_FN_HW_TIMER))
        emit(struct.pack("<H", 0x69E1))
        emit(struct.pack("<HH", 0xF001, 0x0207))
        emit(struct.pack("<HH", 0xF104, 0x0360))
        emit(struct.pack("<HH", 0xF843, 0x0022))
        emit(struct.pack("<H", 0x2000))
        emit(_enc_pop16(1 << 4, pc=True))

        # 6. m_overlap_skip (0x867363DE)
        mark("m_overlap_skip")
        emit(_enc_push16((1 << 4) | (1 << 5) | (1 << 6), lr=True))
        emit(struct.pack("<H", 0x0005))
        emit(_ldr_pc16(pc(), 4, addr("lit_state", True)))
        emit(bl(pc(), MBURST_FN_HW_TIMER))
        emit(struct.pack("<H", 0x69E1))
        emit(struct.pack("<HH", 0xF001, 0x0207))
        emit(struct.pack("<HH", 0xF104, 0x0360))
        emit(struct.pack("<HH", 0xF843, 0x0022))
        emit(struct.pack("<H", 0x2301))
        emit(struct.pack("<H", 0x4093))
        emit(struct.pack("<H", 0x7E21))
        emit(struct.pack("<H", 0x4399))
        emit(_cbz16(pc(), 5, addr("who_clr")))
        emit(struct.pack("<H", 0x4319))
        mark("who_clr")
        emit(struct.pack("<H", 0x7621))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("ovl_stock")))
        emit(struct.pack("<H", 0x89A1))
        emit(struct.pack("<H", 0x3101))
        emit(struct.pack("<H", 0x81A1))
        emit(struct.pack("<H", 0x2000))
        emit(_enc_pop16((1 << 4) | (1 << 5) | (1 << 6), pc=True))
        mark("ovl_stock")
        emit(_enc_pop_w((1 << 4) | (1 << 5) | (1 << 6), lr=True))
        emit(bw(pc(), MBURST_FN_IS_FLASH_NEED))

        mark("skip_stock")
        emit(_enc_pop_w(1 << 4, lr=True))
        emit(bw(pc(), MBURST_FN_IS_FLASH_NEED))

        # 7. m_arm_hook (0x86710F66)
        mark("m_arm_hook")
        emit(_enc_push16((1 << 4) | (1 << 5) | (1 << 6), lr=True))
        emit(_ldr_pc16(pc(), 4, addr("lit_state", True)))
        emit(_ldr_pc16(pc(), 5, addr("lit_flbase", True)))
        emit(_enc_ldrb_w(0, 5, 0x22B))
        emit(struct.pack("<H", 0x7660))
        emit(_enc_ldrb_w(1, 5, 0x233))
        emit(struct.pack("<H", 0x76A1))
        emit(_enc_ldrb_w(2, 5, 0x232))
        emit(struct.pack("<H", 0x76E2))
        emit(struct.pack("<H", 0x6962))
        emit(struct.pack("<H", 0x3201))
        emit(struct.pack("<H", 0x6162))
        emit(bl(pc(), addr("is_m_ready")))
        emit(_cbz16(pc(), 0, addr("arm_log_ts")))
        emit(struct.pack("<H", 0x2201))
        emit(_enc_strb_w(2, 5, 0x232))
        emit(_enc_strb_w(2, 5, 0x231))
        emit(_enc_strb_w(2, 5, 0x597))
        emit(struct.pack("<H", 0x6922))
        emit(struct.pack("<H", 0x3201))
        emit(struct.pack("<H", 0x6122))
        mark("arm_log_ts")
        emit(bl(pc(), MBURST_FN_HW_TIMER))
        emit(struct.pack("<H", 0x69E1))
        emit(struct.pack("<HH", 0xF001, 0x0207))
        emit(struct.pack("<HH", 0xF104, 0x0320))
        emit(struct.pack("<HH", 0xF843, 0x0022))
        emit(struct.pack("<H", 0x3101))
        emit(struct.pack("<H", 0x61E1))
        emit(_enc_pop_w((1 << 4) | (1 << 5) | (1 << 6), lr=True))
        emit(bw(pc(), MBURST_FN_PRE_ARM_HOOKED))

        # 8. is_m_ready()
        mark("is_m_ready")
        emit(_ldr_pc16(pc(), 4, addr("lit_state", True)))
        emit(struct.pack("<H", 0x7820))
        emit(_cbz16(pc(), 0, addr("ready_no")))
        emit(_ldr_pc16(pc(), 1, addr("lit_flbase", True)))
        emit(_enc_ldrb_w(0, 1, 0x233))
        emit(_cbz16(pc(), 0, addr("ready_no")))
        emit(_enc_ldrb_w(0, 1, 0x22B))
        emit(struct.pack("<H", 0x2803))
        emit(_bcond16(pc(), 1, addr("ready_no")))
        emit(_ldr_pc16(pc(), 1, addr("lit_diag", True)))
        emit(struct.pack("<H", 0x8808))
        emit(struct.pack("<H", 0x280C))
        emit(_bcond16(pc(), 1, addr("ready_no")))
        emit(_ldr_pc16(pc(), 1, addr("lit_firecfg", True)))
        emit(struct.pack("<H", 0x6988))
        emit(_cbz16(pc(), 0, addr("ready_no")))
        emit(struct.pack("<H", 0x2001))
        emit(struct.pack("<H", 0x4770))
        mark("ready_no")
        emit(struct.pack("<H", 0x2000))
        emit(struct.pack("<H", 0x4770))

        while len(buf) & 3:
            emit(b"\x00\x00")

        mark("lit_state")
        emit(struct.pack("<I", MBURST_STATE_ADDR))
        mark("lit_flbase")
        emit(struct.pack("<I", MBURST_FL_BASE))
        mark("lit_diag")
        emit(struct.pack("<I", MBURST_DIAG_HNDL))
        mark("lit_firecfg")
        emit(struct.pack("<I", MBURST_FIRE_CFG))

        assert len(buf) <= (MBURST_STATE_ADDR - MBURST_CAVE)
        while len(buf) < (MBURST_STATE_ADDR - MBURST_CAVE):
            emit(b"\x00")

        magic = (MBURST_MAGIC_EN & ~1) | (1 if enabled else 0)
        emit(struct.pack("<I", magic))
        emit(b"\x00" * (MBURST_CAVE_SIZE - len(buf)))

    assert len(buf) == MBURST_CAVE_SIZE
    return bytes(buf), {k: v - MBURST_CAVE for k, v in syms.items()}



