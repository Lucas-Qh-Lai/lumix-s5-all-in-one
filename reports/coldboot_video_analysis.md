# Cold-Boot Video Unlock & Protected Region Boundary Analysis (Lumix DC-S5 FW V2.9)

## 1. Purpose
This report documents the static and disassembly audit of the DC-S5 (MC801 / FW V2.9) MOV video mode lookup, whitelist validation, boot-integrity boundaries, and cold-boot behavior when operating under the Mode-A runtime architecture (`S5_MOD.BIN`).

## 2. Disassembly Evidence from Stock `03_program.bin`

### 2.1 Protected Region Violation in Legacy Static Builds (`[0x06280000, 0x064759BE)`)
Checking `tools/boot_integrity_policy.json` against legacy all-in-one / v15 static patches reveals two whitelist literal pool pointers stored inside `0x06462A1A`'s literal pool:

| Address | Stock Value (`uint32`) | Meaning | Inside Protected Boot Region? |
|---|---|---|---|
| `0x06462C34` | `0x06F15E30` | NTSC MOV whitelist base (`VID_PTR_NTSC_WL`) | **YES** (`< 0x064759BE`) |
| `0x06462C40` | `0x06F15E9A` | PAL MOV whitelist base (`VID_PTR_PAL_WL`) | **YES** (`< 0x064759BE`) |

In legacy monolithic builds, patching `0x06462C34` and `0x06462C40` directly in `03_program.bin` modifies `[0x06280000, 0x064759BE)`, which triggers boot-integrity warnings and leaves NAND altered even without an SD card.

### 2.2 Video Table Lookup & Validation Chain
Disassembly of decrypted `03_program.bin` confirms the four stages governing unlocked video modes (`0x00ED`, `0x00F4`, `0x00F1`, `0x00F3`):

1. **`video_mode_table_lookup` (`0x066930B6`)**:
   - Reads system frequency byte (`cmp r0, #1`) to select between NTSC (`0x066931B8 -> 0x08A68B6C`) and PAL (`0x066931D4 -> 0x08A68C84`) UI Quality ID tables.
   - Calls `0x066B48DA` to inspect container/mode state before returning menu items.
2. **`wl_table_lookup` (`0x06693126`)**:
   - Evaluates active whitelist array pointers, strips bit 15 (`bic r5, r5, #0x8000`) when needed, and verifies candidate QIDs through `0x0645DCE0`.
3. **`qid_validator` (`0x064629B2`)**:
   - Extracts base QID (`ubfx r0, r0, #0, #0xf`) and looks up the 40-byte ROM QID descriptor via `0x066B2848`.
   - Calls `0x066B48DA(0)` (must equal `6` for MOV; descriptor `[r4 + 4]` is compared with `r0` or `#5`).
   - Verified ROM descriptor entries (`w1 in {5, 6}`): `0x00ED` (`0x070C6F50`), `0x00F4` (`0x070C7040`), `0x00F1` (`0x070C6FF0`), `0x00F3` (`0x070C7068`).
   - On success, pops frame and tail-branches to `0x0646287E`; otherwise returns `0`.
4. **`list_validator` (`0x06462A1A`)**:
   - Validates active QID against the literal-pool whitelist pointers at `0x06462C34` (NTSC) and `0x06462C40` (PAL).

## 3. Mode-A Runtime Injection & Cold-Boot Behavior

### 3.1 Zero NAND Touch in Protected Region
`S5___V30.bin` and `S5___V30_stock_ecdsa.bin` leave `0x06462C34` (`0x06F15E30`) and `0x06462C40` (`0x06F15E9A`) **completely untouched** in `03_program.bin` NAND. Instead, `mod_video_set(1)` in `S5_MOD.BIN` executes in DRAM after boot:

- Stages top-of-menu expanded tables at `0x870DD200..0x870DD510` (mirrored to `0x070DD200..0x070DD510`), placing ONLY the 4 verified modes (`0x00ED/0x80ED`, `0x00F4/0x80F4`, `0x00F1/0x80F1` for NTSC; `0x00F3/0x80F3` for PAL) at the top while keeping all 17 NTSC + 11 PAL stock MOV entries verbatim below.
- Redirects all 4 DRAM pointers (`0x06462C34`, `0x06462C40`, `0x066931B8`, `0x066931D4`) using `mod_write_u32_dual()` (D-cache clean/invalidate + high/low alias write + `ICIALLUIS`), and refreshes `VID_LIVE_UI_BASE` (`0x08A6836C`).
- Applies recording time-cap removal (`0x068261B6`: `0x4628 -> 0x2000`), Live HDMI unlock (`0x066ACC9C`, `0x0664425C -> 0xBF00`), and playback View Assist double-LUT fix (`0x066AE770`: `0xD013 -> 0xE013`).

### 3.2 Cold-Boot Edge Case on Unlocked Mode (`0x00ED` / `6K OG`)
Because `s5_loader.c` hot-loads `S5_MOD.BIN` lazily from `A:\S5_MOD.BIN` on the first physical button press (after SD mount) or when entering Setup Menu:
- If the camera was powered off while set to an unlocked QID (such as `0x00ED` `6K OG`), cold-booting does not have `S5_MOD.BIN` loaded yet during the first few milliseconds before SD card mount.
- As soon as any physical button is pressed (triggering `ldr_raw_input_hook`) or Setup Menu is opened, `s5_loader.c` loads `S5_MOD.BIN`, which executes `mod_video_set(1)`, redirects `VID_PTR_*` in DRAM, and refreshes `VID_LIVE_UI_BASE` (`0x08A6836C`) immediately.
- **Best Practice**: Switch back to a factory 4K MOV mode (or toggle off Video Unlock in Control Center) before removing the SD card or running without `A:\S5_MOD.BIN`. Pulling the card cleanly reverts video tables to 100% factory stock on the next cold boot.
