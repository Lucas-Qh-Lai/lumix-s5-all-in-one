"""One-command USB Service Mode bypass & recovery helper for Panasonic DC-S5 (MC801 V2.90).

Reads camera RAM state & firmware anchors, and with --apply:
  1. Verifies MC801 V2.90 anchors and checks Wi-Fi/BT safety gates are 0
  2. Sets RAM version fields (e.g. 0x0200) and ECDSA + version gate bypasses (0x8631801A=1, 0x8631801C=1)
  3. Clears all 5 USB/service-mode menu locks and enables the Update menu button (0x88A749BE=4)
  4. Closes the USB handle cleanly WITHOUT rebooting (power cycling resets RAM bypass to 0!)

Usage:
  python tools/recover.py            # read-only status & gate inspection
  python tools/recover.py --apply    # apply full RAM bypass + unlock Update menu
  python tools/recover.py --restore  # revert volatile RAM unlock without rebooting
"""
import argparse
import json
import sys

from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import s5svc as S


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--apply", action="store_true")
    ap.add_argument("--restore", action="store_true")
    ap.add_argument("--version", type=lambda s: int(s, 0), default=0x0200)
    a = ap.parse_args()

    svc = S.Service(settle=0.005)
    try:
        if a.restore:
            res = S.restore_bypass_all(svc)
            print("\n".join(res["log"]))
            return

        st = S.inspect_camera_state(svc)
        print("current state:")
        print("\n".join("  " + line for line in st["log"]))

        if not a.apply:
            print("\nread-only. use --apply to set version=0x%04X, enable bypass=1, and unlock Update menu"
                  % a.version)
            return

        res = S.apply_bypass_all(svc, target_version=a.version)
        print("\nafter apply:")
        print(json.dumps({k: v for k, v in res.items() if k != "log"}, indent=2, ensure_ascii=False))
        print("\nIMPORTANT: DO NOT power off or reboot the camera (reboot clears RAM bypass 0x8631801A)!")
        print("next: unplug the USB cable while keeping camera powered ON ->")
        print("      Menu -> Setup -> Version Disp. -> Firmware Update.")
    finally:
        svc.close()


if __name__ == "__main__":
    main()
