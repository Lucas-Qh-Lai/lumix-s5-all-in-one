> [简体中文](./INSTALL_GUIDE.md) | **English**

# LUMIX S5 Install & Upgrade Guide

For the original Panasonic **Lumix DC-S5** (`MC801`, stock FW `V2.90`) only. Not compatible with S5II / S5IIX / S1 / S1H / S9.

---

## Preparation

1. Ensure the camera is running official Panasonic **V2.90** firmware.
2. Charge the battery to **≥ 50%**.
3. Prepare a FAT32 or exFAT SD card for **Slot 1**.
4. For first-time installation, prepare a data-capable **USB-C cable**.

---

## Scenario 1: First-Time Install (Stock V2.90 Camera)

First-time installation requires a one-time USB-C unlock from your computer before flashing the unified base `S5___V30.bin`. Once installed, all future plugin and base updates happen directly via SD card without needing a computer USB connection again.

### Step 1: One-Time USB-C Unlock

1. Open **LumiPrism** on macOS or Windows and select **Install & Upgrade Wizard → First-Time Install**.
2. Set the camera mode dial to `P / A / S / M`, power on, and connect via USB-C (on Windows, bind the WinUSB driver via Zadig if prompted).
3. Click **1. Detect & Connect Camera** → **2. Run First-Time Unlock**. Once confirmed, disconnect the USB cable.

### Step 2: Write Base & Plugins to SD Card

1. Insert the SD card into your computer, click **Select SD Card**, and choose the root directory (not `DCIM`).
2. Optionally customize toggles in **Camera Control Center Sync** first.
3. Click **Write Install SD Card** to copy `S5___V30.bin`, `S5_MOD.BIN`, `S5_MODS/*.S5P`, and `S5_CC.CFG` and safely eject the card.

### Step 3: Flash Base In-Camera

1. Insert the SD card into **Slot 1** and power on.
2. Press the **Playback (▶)** button and select **Yes** when prompted to update firmware.
3. Wait ~**3 minutes** (black screen or flashing is normal — do NOT power off or eject the card) until the camera reboots automatically.
4. Open **Setup (Wrench) → Online Manual** to enter the LumiPrism Control Center. You may delete `S5___V30.bin` from the SD card after flashing.

---

## Scenario 2: Routine Upgrade (Base Already Installed — No USB Needed)

1. Insert the SD card into your computer and open **LumiPrism → Upgrade from Previous Version**.
2. Select the SD card root; keep **Preserve existing `S5_CC.CFG` and `LUT/`** checked.
   - To also update the firmware base, check **Also update `S5___V30.bin`**.
3. Click **Upgrade SD Card**, eject safely, and insert into **Slot 1**.
   - Core/plugin update only: loads automatically ~1 second after power-on.
   - With base update: press **Playback (▶)** on power-on to flash directly in-camera (no PC required).

---

## Fallback: Manual SD Card Copy

If the desktop app cannot access your SD card, drag and drop files directly into the SD card root:

| File / Folder | Destination (SD Root) | When Needed |
|---|---|---|
| `S5___V30.bin` | `/S5___V30.bin` | First-time install or base update only; removable after reboot |
| `S5_MOD.BIN` | `/S5_MOD.BIN` | Core runtime; overwrite on every upgrade |
| `S5_MODS/` | `/S5_MODS/` | All 8 `.S5P` feature plugins; overwrite on every upgrade |
| `S5_AF/` | `/S5_AF/` | 4 v4 AI AF `.BIN` models; copy if using custom AI AF |
| `S5_CC.CFG` | `/S5_CC.CFG` | Config file; copy preset on first install, keep existing on upgrades |
| `LUT/` | `/LUT/` | Optional folder for custom `.cube` 3D LUTs |

---

## In-Camera Control Center Shortcuts

- **Open Control Center**: Native menu **Setup → Online Manual**
- **Switch 8 Categories**: Front dial / Rear top dial / Tap or slide left sidebar on LCD
- **Select Row**: Rear wheel / Up & Down keys / Slide list on LCD
- **Toggle / Adjust**: `SET` / Left & Right keys / Tap row
- **Detailed Help**: Press `DISP` on any selected item
- **Auto-Save & Autoload**: Saves `S5_CC.CFG` automatically on exit and loads automatically on boot
- **Instant Shoot Return**: Half-press shutter anywhere to close immediately and focus
- **Restore Stock**: Use **Plugins → Factory Reset All** in-camera to clear all RAM hooks, or flash official Panasonic V2.90 via LumiPrism's recovery tool to restore factory firmware completely

---

## Disclaimer

This is an independent open-source community project unaffiliated with Panasonic. Ensure battery ≥ 50% before flashing and never power off or remove the SD card during an update. Provided "as is" without warranty of any kind; by using this software you accept all responsibility and risk.
