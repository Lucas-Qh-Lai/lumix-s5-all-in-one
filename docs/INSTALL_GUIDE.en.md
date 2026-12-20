> [简体中文](./INSTALL_GUIDE.md) | **English**

# LUMIX S5 Install & Upgrade Guide

Supports **Panasonic Lumix DC-S5 & DC-S5D** (stock FW `V2.90`, official `S5___V29.bin` SHA-256: `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`). Not compatible with S5II / S5IIX / S1 / S1H / S9.

> 🚫 **Never Cross-Flash**: If your camera previously ran `Luminol` or another custom firmware, **reflash official `S5___V29.bin` and remove old `S5_MOD.BIN` / `S5_CC.CFG` / `MODS/`** before installing!

> 💡 **Known Tip (Issue `#3`)**: If EVF looks flat/grey after flashing the base, **re-adjust EVF brightness once** in camera settings.

> 🎞 **LUT-Only / Film Sim Quickstart**:
> - In **LumiPrism**, click **LUT-Only Minimal** (enables only `S5_COLOR.S5P`);
> - Film Sim 3 steps: (1) Color page Row 1 → `Film Sim` → (2) Row 11 → pick stock → (3) Row 4 → adjust strength.

> 📦 **Optional `MODS/LIST.TXT` (`S5P3`)**: 11 zero-VFP plugins live under `dist/MODS/`, all commented `#` OFF by default.

---

## Preparation

1. Ensure the camera is running official Panasonic **V2.90** firmware.
2. Charge the battery to **≥ 50%**.
3. Prepare a FAT32 or exFAT SD card for **Slot 1**.
4. For first-time installation, prepare a data-capable **USB-C cable**.

---

## Scenario 1: First-Time Install (Stock V2.90 Camera)

First-time installation writes the SD card first, enters **USB Service Mode** for a one-time unlock, and then flashes directly from the camera's **Version Disp.** menu while staying powered on. Once flashed, all future updates run directly in-camera without Service Mode or a PC.

### Step 1: Write Base & Plugins to SD Card and Insert into Slot 1

1. Open **LumiPrism** on macOS or Windows and select **Install & Upgrade Wizard → First-Time Install**.
2. Insert the SD card into your computer, click **Select SD Card**, and choose the root directory (not `DCIM`).
3. Optionally customize toggles in **Camera Control Center Sync** first.
4. Click **Write Install SD Card** to copy `S5___V30.bin`, `S5_MOD.BIN`, `S5_MODS/*.S5P`, and `S5_CC.CFG`, safely eject, and insert the SD card into **Slot 1**.

### Step 2: Enter USB Service Mode & Run One-Time Unlock

1. Turn off **Wi-Fi and Bluetooth** in the camera menu, then power OFF.
2. Set the left Drive dial to **Single (S)** and the right Mode dial to **P**.
3. Hold rear **`PLAY (▶)` + `AF-ON`** together, switch Power **ON** into Service Mode, release both buttons, and connect a data-capable USB-C cable (LumiPrism includes an animated rear-button photo guide; on Windows, bind WinUSB via Zadig if prompted).
4. Click **1. Detect & Connect Camera** → **2. Run First-Time Unlock**. Once confirmed, unplug the USB cable.

### Step 3: Keep Powered ON & Update via Camera Menu

1. **Do NOT power off or remove the battery!** Keep the camera ON after unplugging USB (rebooting clears the RAM unlock).
2. Press `MENU` → **Setup (Wrench) → Version Disp. → Version Up** and choose **Yes**.
3. Wait ~**3 minutes** (black screen or flashing is normal — do NOT power off or eject the card) until the camera reboots automatically.
4. Open **Setup (Wrench) → Others → `ControlCenter`** to open the Control Center. You may delete `S5___V30.bin` from the SD card after reboot.

---

## Scenario 2: Routine Upgrade (Base Already Installed — No Service Mode or USB Needed)

1. Insert the SD card into your computer and open **LumiPrism → Upgrade from Previous Version**.
2. Select the SD card root; keep **Preserve existing `S5_CC.CFG` and `LUT/`** checked.
   - To also update the firmware base, check **Also update `S5___V30.bin`**.
3. Click **Upgrade SD Card**, eject safely, and insert into **Slot 1**.
   - Core/plugin update only: loads automatically ~1 second after power-on.
   - With base update: power on normally and open **Setup (Wrench) → Version Disp. → Version Up** to flash directly in-camera (no PC required).

---

## Fallback: Manual SD Card Copy

If the desktop app cannot access your SD card, drag and drop files directly into the SD card root:

| File / Folder | Destination (SD Root) | When Needed |
|---|---|---|
| `S5___V30.bin` | `/S5___V30.bin` | First-time install or base update only; removable after reboot |
| `S5_MOD.BIN` | `/S5_MOD.BIN` | Core runtime; overwrite on every upgrade |
| `S5_MODS/` | `/S5_MODS/` | All 8 `.S5P` feature plugins; overwrite on every upgrade |
| `S5_AF/` | `/S5_AF/` | 5 `v1.2` AI AF `.BIN` models (incl. `HUMAN_EYE.BIN` with graceful fallback); copy if using custom AI AF |
| `S5_CC.CFG` | `/S5_CC.CFG` | Config file; copy preset on first install, keep existing on upgrades |
| `LUT/` | `/LUT/` | Optional folder for custom `.cube` 3D LUTs |

---

## In-Camera Control Center Shortcuts

- **Open Control Center**: Native menu **Setup → Others → `ControlCenter`**
- **Switch 8 Categories**: Front dial / Rear top dial / Tap or slide left sidebar on LCD
- **Select Row**: Rear wheel / Up & Down keys / Slide list on LCD
- **Toggle / Adjust**: `SET` / Left & Right keys / Tap row
- **Detailed Help**: Press `DISP` on any selected item
- **Auto-Save & Autoload**: Saves `S5_CC.CFG` automatically on exit and loads automatically on boot
- **Instant Shoot Return**: Half-press shutter anywhere to close immediately and focus
- **Restore Stock**: Use **Plugins → Factory Reset All** in-camera to clear all RAM hooks, or flash official Panasonic V2.90 via LumiPrism's recovery tool to restore factory firmware completely

---

## Disclaimer

This is an independent open-source community project unaffiliated with Panasonic. `v1.2.0-beta` is a public beta prerelease that has **not** undergone exhaustive real-camera testing — **known bugs remain and certain scenarios may cause freezes, stutter, or unexpected reboots** (recoverable via battery pull or flashing back official V2.90; ensure battery ≥ 50% and never power off or remove the SD card during flashing). Please use with caution and do not rely on it for critical shoots. **Experienced developers are warmly welcome to fork, debug, and submit PRs.**
