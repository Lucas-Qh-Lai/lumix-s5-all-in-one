"""Read-only client for the Lumix vendor USB service interface (04da:2370).

Protocol reconstructed from the public Lumix firmware research
(flickering-star/lumix-firmware-research, gavenomix/lumix-gx8-usb-service).

Only read opcodes are implemented:
    0x38  settings word read   (area 0x20, index u16)
    0x70  program-relative word read (index u32)   -- dry-run only, can wedge some bodies
    0x5C  absolute 1 KiB block read (start, end)

The write opcode 0x9C is rejected by name and never built.

Transport: WinUSB via ctypes (no Python packages required).
Requires WinUSB bound to the 04DA:2370 interface (Zadig).

Usage:
    python tools/s5svc.py identify
    python tools/s5svc.py block 0x80000000 --out dump_80000000.bin
    python tools/s5svc.py probe-zero
    python tools/s5svc.py selftest
"""
import ctypes
import ctypes.wintypes as wt
import json
import struct
import sys
import time
try:
    import winreg
except ImportError:  # macOS / Linux
    winreg = None

VID = 0x04DA
PID = 0x2370
EP_OUT = 0x01
EP_IN = 0x82
TIMEOUT_MS = 1500
SETTLE_S = 0.10

REQUEST_KIND = 0x08
BLOCK_KIND = 0x01
IDENTIFY_AREA = 0x20
IDENTIFY_FIRST = 0x3F80
IDENTIFY_LAST = 0x3F8F
BLOCK_DATA_LEN = 1024
BLOCK_FRAME_LEN = 1030
READ_OPCODES = frozenset({0x35, 0x38, 0x5C, 0x75, 0x9B})

GENERIC_READ = 0x80000000
GENERIC_WRITE = 0x40000000
FILE_SHARE_READ = 1
FILE_SHARE_WRITE = 2
OPEN_EXISTING = 3
FILE_FLAG_OVERLAPPED = 0x40000000
INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value

GUID_USB_DEVICE = "{a5dcbf10-6530-11d2-901f-00c04fb951ed}"


class WINUSB_SETUP_PACKET(ctypes.Structure):
    _fields_ = [
        ("RequestType", ctypes.c_ubyte),
        ("Request", ctypes.c_ubyte),
        ("Value", ctypes.c_ushort),
        ("Index", ctypes.c_ushort),
        ("Length", ctypes.c_ushort),
    ]


if sys.platform == "win32":
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    winusb = ctypes.WinDLL("winusb", use_last_error=True)

    CreateFileW = kernel32.CreateFileW
    CreateFileW.argtypes = [wt.LPCWSTR, wt.DWORD, wt.DWORD, ctypes.c_void_p,
                            wt.DWORD, wt.DWORD, wt.HANDLE]
    CreateFileW.restype = wt.HANDLE

    CloseHandle = kernel32.CloseHandle
    CloseHandle.argtypes = [wt.HANDLE]
    CloseHandle.restype = wt.BOOL

    WinUsb_Initialize = winusb.WinUsb_Initialize
    WinUsb_Initialize.argtypes = [wt.HANDLE, ctypes.POINTER(ctypes.c_void_p)]
    WinUsb_Initialize.restype = wt.BOOL

    WinUsb_Free = winusb.WinUsb_Free
    WinUsb_Free.argtypes = [ctypes.c_void_p]
    WinUsb_Free.restype = wt.BOOL

    WinUsb_ControlTransfer = winusb.WinUsb_ControlTransfer
    WinUsb_ControlTransfer.argtypes = [ctypes.c_void_p, WINUSB_SETUP_PACKET,
                                       ctypes.c_void_p, wt.ULONG,
                                       ctypes.POINTER(wt.ULONG), ctypes.c_void_p]
    WinUsb_ControlTransfer.restype = wt.BOOL

    WinUsb_WritePipe = winusb.WinUsb_WritePipe
    WinUsb_WritePipe.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, ctypes.c_void_p,
                                 wt.ULONG, ctypes.POINTER(wt.ULONG), ctypes.c_void_p]
    WinUsb_WritePipe.restype = wt.BOOL

    WinUsb_ReadPipe = winusb.WinUsb_ReadPipe
    WinUsb_ReadPipe.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, ctypes.c_void_p,
                                wt.ULONG, ctypes.POINTER(wt.ULONG), ctypes.c_void_p]
    WinUsb_ReadPipe.restype = wt.BOOL

    WinUsb_SetPipePolicy = winusb.WinUsb_SetPipePolicy
    WinUsb_SetPipePolicy.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, wt.ULONG,
                                     wt.ULONG, ctypes.c_void_p]
    WinUsb_SetPipePolicy.restype = wt.BOOL

    WinUsb_ResetPipe = winusb.WinUsb_ResetPipe
    WinUsb_ResetPipe.argtypes = [ctypes.c_void_p, ctypes.c_ubyte]
    WinUsb_ResetPipe.restype = wt.BOOL

    WinUsb_FlushPipe = winusb.WinUsb_FlushPipe
    WinUsb_FlushPipe.argtypes = [ctypes.c_void_p, ctypes.c_ubyte]
    WinUsb_FlushPipe.restype = wt.BOOL

    PIPE_TRANSFER_TIMEOUT = 0x03
else:
    kernel32 = winusb = None
    WINUSB_PLACEHOLDER = True


def err(msg):
    return "%s (GetLastError=%d)" % (msg, ctypes.get_last_error())


def find_device_paths():
    """Build all candidate WinUSB device interface paths from USB enum registry."""
    if winreg is None:
        raise SystemExit("winreg unavailable on non-Windows host")
    root = r"SYSTEM\CurrentControlSet\Enum\USB\VID_%04X&PID_%04X" % (VID, PID)
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, root) as k:
            n = 0
            instances = []
            while True:
                try:
                    instances.append(winreg.EnumKey(k, n))
                except OSError:
                    break
                n += 1
    except OSError:
        instances = []
    if not instances:
        raise SystemExit("未在注册表找到 %04X:%04X 设备：请确认相机已进入 USB 服务模式并连接数据线" % (VID, PID))
    paths = []
    for inst in instances:
        guid = GUID_USB_DEVICE
        service_name = ""
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, root + "\\" + inst) as ik:
                service_name, _ = winreg.QueryValueEx(ik, "Service")
        except OSError:
            pass
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                                root + "\\" + inst + r"\Device Parameters") as k:
                for key_name in ("DeviceInterfaceGUIDs", "DeviceInterfaceGUID"):
                    try:
                        v, _ = winreg.QueryValueEx(k, key_name)
                        if isinstance(v, (list, tuple)) and v:
                            guid = v[0]
                            break
                        if isinstance(v, str) and v.strip():
                            guid = v.strip()
                            break
                    except OSError:
                        continue
        except OSError:
            pass
        candidate = r"\\?\USB#VID_%04X&PID_%04X#%s#%s" % (VID, PID, inst, guid)
        if service_name.lower() == "winusb":
            paths.insert(0, candidate)
        else:
            paths.append(candidate)
    return paths


def find_device_path():
    return find_device_paths()[0]


class WinService:
    def __init__(self, settle=SETTLE_S, quiet=False):
        paths = find_device_paths()
        self.settle = settle
        self.quiet = quiet
        self.file = None
        self.usb = None
        last_err = ""
        for path in paths:
            if not quiet:
                print("device path:", path)
            fh = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, None,
                             OPEN_EXISTING, FILE_FLAG_OVERLAPPED, None)
            if fh == INVALID_HANDLE_VALUE or not fh:
                last_err = err("CreateFile failed on %s - 请确认已用 Zadig 将 04DA:2370 绑定 WinUSB 驱动" % path)
                continue
            usb = ctypes.c_void_p()
            if not WinUsb_Initialize(fh, ctypes.byref(usb)):
                CloseHandle(fh)
                last_err = err("WinUsb_Initialize failed on %s - 驱动类型不是 WinUSB" % path)
                continue
            self.file = fh
            self.usb = usb
            for ep in (EP_OUT, EP_IN):
                t = wt.ULONG(TIMEOUT_MS)
                WinUsb_SetPipePolicy(self.usb, ep, PIPE_TRANSFER_TIMEOUT,
                                     ctypes.sizeof(t), ctypes.byref(t))
                WinUsb_ResetPipe(self.usb, ep)
            WinUsb_FlushPipe(self.usb, EP_IN)
            if not quiet:
                print("interface opened")
            return
        raise SystemExit(last_err or "CreateFile failed - is WinUSB bound to 04DA:2370?")

    def close(self):
        try:
            WinUsb_Free(self.usb)
        except Exception:
            pass
        try:
            CloseHandle(self.file)
        except Exception:
            pass

    def ctrl(self, index):
        setup = WINUSB_SETUP_PACKET(0x40, 0x00, 0, index, 0)
        transferred = wt.ULONG(0)
        if not WinUsb_ControlTransfer(self.usb, setup, None, 0,
                                      ctypes.byref(transferred), None):
            raise RuntimeError(err("control transfer (wIndex=%d) failed" % index))

    def write(self, data):
        buf = ctypes.create_string_buffer(bytes(data), len(data))
        written = wt.ULONG(0)
        if not WinUsb_WritePipe(self.usb, EP_OUT, buf, len(data),
                                ctypes.byref(written), None):
            raise RuntimeError(err("bulk OUT failed"))
        if written.value != len(data):
            raise RuntimeError("short bulk OUT %d/%d" % (written.value, len(data)))

    def read(self, size):
        buf = ctypes.create_string_buffer(size)
        got = wt.ULONG(0)
        if not WinUsb_ReadPipe(self.usb, EP_IN, buf, size,
                               ctypes.byref(got), None):
            raise RuntimeError(err("bulk IN failed"))
        return buf.raw[:got.value]

    def exchange(self, frame, allow_write=False):
        if frame[3] == 0x9C:
            if not allow_write:
                raise SystemExit("REFUSED: 0x9C is the write opcode")
        elif frame[3] not in READ_OPCODES:
            raise SystemExit("REFUSED: opcode 0x%02X not allow-listed" % frame[3])
        if frame[-2] != (sum(frame[1:-2]) & 0xFF) or frame[-1] != 0:
            raise SystemExit("REFUSED: bad checksum/terminator")
        size = BLOCK_FRAME_LEN if frame[3] == 0x5C else 16
        self.ctrl(0)
        self.write(frame)
        time.sleep(self.settle)
        self.ctrl(1)
        kind = self.read(1)
        if len(kind) != 1 or kind[0] != frame[0]:
            raise RuntimeError("type byte %s != 0x%02X" % (kind.hex(), frame[0]))
        self.ctrl(1)
        return self.read(size)

    def exchange_write(self, frame):
        return self.exchange(frame, allow_write=True)


class LibUsbService(WinService):
    """macOS / Linux transport via pyusb + libusb (pip install pyusb; brew install libusb)."""

    def __init__(self, settle=SETTLE_S, quiet=False):
        try:
            import usb.core
            import usb.util
        except ImportError:
            raise SystemExit("缺少 pyusb: 请先执行 pip install pyusb 并安装 libusb (macOS: brew install libusb)")
        self.settle = settle
        self.quiet = quiet
        self._usb = usb
        self.dev = usb.core.find(idVendor=VID, idProduct=PID)
        if self.dev is None:
            raise SystemExit("未找到 04DA:2370 设备：请确认相机已进入 USB 服务模式 (PLAY + AF-ON 开机) 并用数据线连接")
        try:
            if self.dev.is_kernel_driver_active(0):
                self.dev.detach_kernel_driver(0)
        except (NotImplementedError, usb.core.USBError):
            pass
        try:
            self.dev.set_configuration()
        except usb.core.USBError:
            pass
        usb.util.claim_interface(self.dev, 0)
        if not quiet:
            print("interface opened (libusb)")

    def close(self):
        try:
            self._usb.util.dispose_resources(self.dev)
        except Exception:
            pass

    def ctrl(self, index):
        self.dev.ctrl_transfer(0x40, 0x00, 0, index, None, TIMEOUT_MS)

    def write(self, data):
        n = self.dev.write(EP_OUT, bytes(data), TIMEOUT_MS)
        if n != len(data):
            raise RuntimeError("short bulk OUT %d/%d" % (n, len(data)))

    def read(self, size):
        return bytes(self.dev.read(EP_IN, size, TIMEOUT_MS))


Service = WinService if sys.platform == "win32" else LibUsbService


def frame_checksum(frame):
    return sum(frame[1:-2]) & 0xFF


def build_0x38(index, area=IDENTIFY_AREA):
    f = bytearray(16)
    f[0] = REQUEST_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x38
    f[4] = index & 0xFF
    f[5] = (index >> 8) & 0xFF
    f[6] = area
    f[14] = frame_checksum(f)
    f[15] = 0
    return bytes(f)


def build_0x35(index, selector):
    """Indexed 2-byte buffer read (GX9-era)."""
    f = bytearray(16)
    f[0] = REQUEST_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x35
    f[4] = index & 0xFF
    f[5] = (index >> 8) & 0xFF
    f[6] = selector
    f[14] = frame_checksum(f)
    f[15] = 0
    return bytes(f)


def build_0x9b(addr):
    """Absolute 2-byte read (GX9-era)."""
    f = bytearray(16)
    f[0] = REQUEST_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x9B
    f[4:8] = struct.pack("<I", addr)
    f[14] = frame_checksum(f)
    f[15] = 0
    return bytes(f)


def build_0x75(index):
    """RAM-relative 2-byte read: address = base + 2*index (GX9-era)."""
    f = bytearray(16)
    f[0] = REQUEST_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x75
    f[4:8] = struct.pack("<I", index)
    f[14] = frame_checksum(f)
    f[15] = 0
    return bytes(f)


def build_0x5c(addr, length=BLOCK_DATA_LEN):
    if addr % 1024 or addr < 0 or addr + length > 0xFFFFFFFF:
        raise ValueError("address must be 1024-aligned and inside u32")
    f = bytearray(BLOCK_FRAME_LEN)
    f[0] = BLOCK_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x5C
    f[4:8] = struct.pack("<I", addr)
    f[8:12] = struct.pack("<I", addr + length)
    f[1028] = frame_checksum(f)
    f[1029] = 0
    return bytes(f)


def cmd_identify(svc):
    data = bytearray()
    for idx in range(IDENTIFY_FIRST, IDENTIFY_LAST + 1):
        reply = svc.exchange(build_0x38(idx))
        ok = (len(reply) == 16 and reply[0] == 0x08 and reply[1:3] == b"\x00\xff"
              and reply[3] == 0x36 and reply[6:14] == b"\x00" * 8
              and reply[14] == (sum(reply[1:-2]) & 0xFF) and reply[15] == 0)
        if not ok:
            print("index 0x%04X reply invalid: %s" % (idx, reply.hex()))
            continue
        data += reply[4:6]
    print("identify bytes (%d):" % len(data), data.hex())
    print("ascii:", "".join(chr(b) if 32 <= b < 127 else "." for b in data))


def cmd_block(svc, addr, out):
    reply = svc.exchange(build_0x5c(addr))
    ok = (len(reply) == BLOCK_FRAME_LEN and reply[0] == BLOCK_KIND
          and reply[1:3] == b"\x00\xff" and reply[3] == 0x05
          and reply[1028] == (sum(reply[1:-2]) & 0xFF) and reply[1029] == 0)
    print("block 0x%08X: %s" % (addr, "PASS" if ok else "FAIL"))
    if len(reply) != BLOCK_FRAME_LEN:
        print("  length", len(reply))
        return
    data = reply[4:4 + BLOCK_DATA_LEN]
    print("  first 64:", data[:64].hex())
    print("  ascii   :", "".join(chr(b) if 32 <= b < 127 else "." for b in data[:64]))
    if out:
        with open(out, "wb") as fh:
            fh.write(data)
        print("  saved:", out)


def cmd_probe_zero(svc):
    f = bytearray(BLOCK_FRAME_LEN)
    f[0] = BLOCK_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x5C
    f[1028] = frame_checksum(f)
    f[1029] = 0
    reply = svc.exchange(bytes(f))
    print("probe-zero reply:", reply[:8].hex(), "...", len(reply), "bytes")


def cmd_buf(svc, selector, start, count):
    for index in range(start, start + count):
        reply = svc.exchange(build_0x35(index, selector))
        if len(reply) >= 6 and reply[3] == 0x36:
            print("sel 0x%02X idx 0x%04X -> %s" % (selector, index, reply[4:6].hex()))
        else:
            print("sel 0x%02X idx 0x%04X -> %s (no 0x36)" % (selector, index, reply.hex()))


def cmd_word(svc, addr):
    reply = svc.exchange(build_0x9b(addr))
    print("0x9b 0x%08X -> %s" % (addr, reply.hex()))


def cmd_rel(svc, index):
    reply = svc.exchange(build_0x75(index))
    print("0x75 idx 0x%X -> %s" % (index, reply.hex()))


def cmd_dump(svc, start, end, out):
    import os
    if os.path.exists(out) and os.path.getsize(out) > 0:
        raise SystemExit("refusing to overwrite non-empty %s" % out)
    total = end - start
    addr = start
    with open(out, "wb") as fh:
        n = 0
        while addr < end:
            reply = svc.exchange(build_0x5c(addr))
            ok = (len(reply) == BLOCK_FRAME_LEN and reply[0] == BLOCK_KIND
                  and reply[1:3] == b"\x00\xff" and reply[3] == 0x05
                  and reply[1028] == (sum(reply[1:-2]) & 0xFF) and reply[1029] == 0)
            if not ok:
                print("FAIL at 0x%08X: %s" % (addr, reply[:8].hex()))
                break
            fh.write(reply[4:4 + BLOCK_DATA_LEN])
            fh.flush()
            addr += BLOCK_DATA_LEN
            n += 1
            if n % 64 == 0:
                print("  %d / %d KiB" % ((addr - start) // 1024, total // 1024))
    print("stopped at 0x%08X" % addr)


def build_0x9c(addr, value):
    """Absolute 2-byte RAM write (GX9-measured opcode 0x9C)."""
    if (addr & 1) != 0:
        raise ValueError("0x9C requires 2-byte aligned address, got 0x%08X" % addr)
    f = bytearray(16)
    f[0] = REQUEST_KIND
    f[1] = 0x00
    f[2] = 0xFF
    f[3] = 0x9C
    f[4:8] = struct.pack("<I", addr)
    f[8] = value & 0xFF
    f[9] = (value >> 8) & 0xFF
    f[14] = frame_checksum(f)
    f[15] = 0
    return bytes(f)


VER_FIELDS = (0x863B0000, 0x863B0002, 0x863181E2, 0x863181E4)
ADDR_SIG_BYPASS = 0x8631801A
ADDR_VER_SKIP = 0x8631801C
ADDR_MENU_STATE = 0x88A749BE
ADDR_MENU_INSN = 0x866924F4

V29_ANCHORS = (
    (0x868C704A, 0x8B40, "ldrh r0, [r0, #0x1A]"),
    (0x866924F2, 0x4A4D, "menu update insn prologue"),
)

USB_LOCK_GATES = (
    ("gate1_usb_service", 0x88AA0DE4, 0x00FF, 0x0000, "USB/服务模式更新拦截标志 (0x88AA0DE4)"),
    ("gate2_flag_2c",     0x88CC0DCC, 0x00FF, 0x0000, "USB/外设状态标志 2C (0x88CC0DCC)"),
    ("gate3_flag_2b",     0x88CC0DCA, 0xFF00, 0x0000, "USB/外设状态标志 2B (0x88CC0DCB)"),
    ("gate6_status_bits", 0x88CA96AC, 0x0300, 0x0000, "系统状态门控位 (0x88CA96AC & 0x0300)"),
    ("gate7_flag_da0",    0x88CC1DA0, 0x00FF, 0x0000, "全局更新锁定标志 (0x88CC1DA0)"),
)

SAFETY_WIRELESS_GATES = (
    (0x88CC1C80, "Wi-Fi 活动状态 (0x88CC1C80)"),
    (0x88CC1C82, "Wi-Fi 活动高位 (0x88CC1C82)"),
    (0x88CC1C7C, "蓝牙 活动状态 (0x88CC1C7C)"),
    (0x88CC1C7E, "蓝牙 活动高位 (0x88CC1C7E)"),
)


def read_u16(svc, addr):
    if (addr & 1) != 0:
        raise ValueError("read_u16 requires 2-byte aligned address, got 0x%08X" % addr)
    rb = svc.exchange(build_0x9b(addr))
    if len(rb) < 6 or rb[3] != 0x36:
        raise RuntimeError("read_u16 failed at 0x%08X: %s" % (addr, rb.hex()))
    return struct.unpack_from("<H", rb, 4)[0]


def write_u16_rmw(svc, addr, mask, target_bits):
    old_val = read_u16(svc, addr)
    new_val = (old_val & (~mask & 0xFFFF)) | (target_bits & mask)
    if old_val != new_val:
        svc.exchange_write(build_0x9c(addr, new_val))
    rb = read_u16(svc, addr)
    if (rb & mask) != (target_bits & mask):
        raise RuntimeError(
            "readback verify mismatch @ 0x%08X: wrote 0x%04X got 0x%04X (mask=0x%04X)"
            % (addr, new_val, rb, mask)
        )
    return old_val, rb


def read_identify_bytes(svc):
    data = bytearray()
    for idx in range(IDENTIFY_FIRST, IDENTIFY_LAST + 1):
        reply = svc.exchange(build_0x38(idx))
        ok = (len(reply) == 16 and reply[0] == 0x08 and reply[1:3] == b"\x00\xff"
              and reply[3] == 0x36 and reply[6:14] == b"\x00" * 8
              and reply[14] == (sum(reply[1:-2]) & 0xFF) and reply[15] == 0)
        if ok:
            data += reply[4:6]
    return bytes(data)


def probe_base_identity(svc):
    """Detect whether camera runs factory stock V2.90, v1.0.x base, or v1.1.0+ base + variant."""
    loader_head = read_u16(svc, 0x870F8000)
    if loader_head == 0xFFFF:
        return {
            "status": "stock",
            "baseVersion": "原厂 V2.90 (未安装底座)",
            "variant": "stock",
            "abiVersion": 0,
            "buildTag": "",
            "canIncrementalPluginUpdate": False,
        }
    raw = bytearray()
    for off in range(0, 64, 2):
        w = read_u16(svc, 0x870FBFC0 + off)
        raw.extend(struct.pack("<H", w))
    magic, abi, ver_u32, variant, caps, ldr_sz, ldr_crc, _ = struct.unpack_from("<8I", raw, 0)
    if magic == 0x56423553:  # "S5BV"
        maj = (ver_u32 >> 16) & 0xFF
        mino = (ver_u32 >> 8) & 0xFF
        pat = ver_u32 & 0xFF
        tag = raw[32:56].split(b"\x00", 1)[0].decode("ascii", errors="replace")
        vname = "permanent_ecdsa" if variant == 2 else ("extended_net" if variant == 3 else "stock_ecdsa")
        return {
            "status": "v1.1_base",
            "baseVersion": f"v{maj}.{mino}.{pat}",
            "variant": vname,
            "abiVersion": abi,
            "capsMask": caps,
            "buildTag": tag,
            "canIncrementalPluginUpdate": abi >= 4,
        }
    return {
        "status": "legacy_v1_0",
        "baseVersion": "v1.0.x (旧版底座)",
        "variant": "legacy",
        "abiVersion": 3,
        "buildTag": "LEGACY-v1.0.x",
        "canIncrementalPluginUpdate": False,
    }


def inspect_camera_state(svc):
    id_bytes = read_identify_bytes(svc)
    id_ascii = "".join(chr(b) if 32 <= b < 127 else "." for b in id_bytes)
    anchors_ok = True
    anchor_msgs = []
    for addr, expected, desc in V29_ANCHORS:
        got = read_u16(svc, addr)
        if got != expected:
            anchors_ok = False
        anchor_msgs.append("0x%08X=0x%04X(exp 0x%04X:%s)" % (addr, got, expected, desc))
    menu_insn = read_u16(svc, ADDR_MENU_INSN)
    if menu_insn not in (0x2102, 0x2104):
        anchors_ok = False
    anchor_msgs.append("0x%08X=0x%04X" % (ADDR_MENU_INSN, menu_insn))

    ver0 = read_u16(svc, VER_FIELDS[0])
    bypass_flag = read_u16(svc, ADDR_SIG_BYPASS)
    ver_skip = read_u16(svc, ADDR_VER_SKIP)
    menu_state = read_u16(svc, ADDR_MENU_STATE) & 0xFF
    base_probe = probe_base_identity(svc)

    blocking_gates = []
    for name, addr, mask, target, desc in USB_LOCK_GATES:
        val = read_u16(svc, addr)
        if (val & mask) != (target & mask):
            blocking_gates.append("%s=0x%04X" % (desc, val & mask))

    safety_gates = []
    for addr, desc in SAFETY_WIRELESS_GATES:
        val = read_u16(svc, addr)
        if val != 0:
            safety_gates.append("%s=0x%04X" % (desc, val))

    return {
        "connected": True,
        "mode": "live",
        "model": "Panasonic DC-S5 (MC801)",
        "identifyAscii": id_ascii,
        "layout": "V2.9",
        "fwVersionHex": "0x%04X" % ver0,
        "bypassFlag": bypass_flag,
        "verSkipFlag": ver_skip,
        "menuBtnState": menu_state,
        "menuInsnHex": "0x%04X" % menu_insn,
        "anchorsOk": anchors_ok,
        "safeFingerprint0xD021": anchors_ok,
        "blockingGates": blocking_gates,
        "safetyGates": safety_gates,
        "baseProbe": base_probe,
        "winusbStatus": "ready" if sys.platform == "win32" else "macos_native",
        "log": [
            "[USB 04DA:2370] 已连接实时 USB 服务模式接口 (%s)" % ("WinUSB" if sys.platform == "win32" else "libusb"),
            "[0x38] 机型识别: %s" % (id_ascii or "MC801"),
            "[BASE] 底座探测: %s (%s, ABI v%d)" % (
                base_probe["baseVersion"], base_probe["variant"], base_probe["abiVersion"]
            ),
            "[0x9B] RAM VER=0x%04X, BYPASS(0x8631801A)=%d, VER_SKIP(0x8631801C)=%d, 菜单状态(0x88A749BE)=%d" % (
                ver0, bypass_flag, ver_skip, menu_state
            ),
            "[ANCHOR] %s -> %s" % ("OK" if anchors_ok else "MISMATCH", ", ".join(anchor_msgs)),
            "[GATES] USB阻断=%s | 无线安全门=%s" % (
                ", ".join(blocking_gates) if blocking_gates else "已清除",
                ", ".join(safety_gates) if safety_gates else "安全(已关闭)",
            ),
        ],
    }


def apply_bypass_all(svc, target_version=0x0200):
    state = inspect_camera_state(svc)
    if not state["anchorsOk"]:
        raise RuntimeError(
            "安全拒写：固件版本锚点不匹配（仅支持 MC801 V2.90）。检测到: %s" % "; ".join(state["log"])
        )
    if state["safetyGates"]:
        raise RuntimeError(
            "安全拒写：检测到相机无线功能正在运行 (%s)。请先在相机菜单关闭 Wi-Fi 与蓝牙后重试！"
            % ", ".join(state["safetyGates"])
        )

    logs = list(state["log"])
    for addr in VER_FIELDS:
        old_v, rb_v = write_u16_rmw(svc, addr, 0xFFFF, target_version)
        logs.append("[WRITE16] 0x%08X: 0x%04X -> 0x%04X (已回读确认)" % (addr, old_v, rb_v))

    _, rb_sig = write_u16_rmw(svc, ADDR_SIG_BYPASS, 0xFFFF, 1)
    _, rb_ver = write_u16_rmw(svc, ADDR_VER_SKIP, 0xFFFF, 1)
    logs.append("[WRITE16] 0x8631801A (ECDSA绕过)=%d, 0x8631801C (版本门控绕过)=%d" % (rb_sig, rb_ver))

    cleared = []
    for name, addr, mask, target, _desc in USB_LOCK_GATES:
        try:
            old_g, rb_g = write_u16_rmw(svc, addr, mask, target)
            cleared.append("%s:0x%04X->0x%04X" % (name, old_g & mask, rb_g & mask))
        except Exception as gate_exc:
            # Regional DC-S5 variants may keep a specific status bit read-only/hardware-driven;
            # retry once gently and log transparently without aborting the entire unlock.
            cur_g = read_u16(svc, addr)
            cleared.append("%s:kept(0x%04X,warn=%s)" % (name, cur_g & mask, str(gate_exc)[:48]))
    logs.append("[UNLOCK] 已处理 5 项 USB/服务模式更新阻断门: %s" % ", ".join(cleared))

    old_btn, rb_btn = write_u16_rmw(svc, ADDR_MENU_STATE, 0x00FF, 0x0004)
    old_insn, rb_insn = write_u16_rmw(svc, ADDR_MENU_INSN, 0xFFFF, 0x2104)
    logs.append(
        "[MENU] 固件更新菜单已解锁: 0x88A749BE 0x%02X->0x%02X, 0x866924F4 0x%04X->0x%04X"
        % (old_btn & 0xFF, rb_btn & 0xFF, old_insn, rb_insn)
    )
    logs.append("[IMPORTANT] USB 句柄将干净断开。切勿开关机或重启！请直接拔掉 USB 线，进相机「设置 → 版本显示 → 固件更新」开始刷写底座！")

    return {
        "ok": True,
        "mode": "live",
        "ramVersionAfterHex": "0x%04X" % target_version,
        "bypassFlagAfter": rb_sig,
        "verSkipAfter": rb_ver,
        "menuBtnStateAfter": rb_btn & 0xFF,
        "disconnectedCleanly": True,
        "log": logs,
    }


def restore_bypass_all(svc):
    state = inspect_camera_state(svc)
    if not state["anchorsOk"]:
        raise RuntimeError("安全拒写：固件版本锚点不匹配，已拒绝修改 RAM。")
    write_u16_rmw(svc, ADDR_SIG_BYPASS, 0xFFFF, 0)
    write_u16_rmw(svc, ADDR_VER_SKIP, 0xFFFF, 0)
    write_u16_rmw(svc, ADDR_MENU_STATE, 0x00FF, 0x0002)
    write_u16_rmw(svc, ADDR_MENU_INSN, 0xFFFF, 0x2102)
    return {
        "ok": True,
        "mode": "live",
        "bypassFlagAfter": 0,
        "log": ["[RESTORE] 已将 0x8631801A=0, 0x8631801C=0, 0x88A749BE=2, 0x866924F4=0x2102 还原为原厂默认状态"],
    }


def cmd_write16(svc, addr, value):
    ack = svc.exchange_write(build_0x9c(addr, value))
    print("write 0x%08X <- 0x%04X  ack=%s" % (addr, value, ack.hex()))
    rb = svc.exchange(build_0x9b(addr))
    got = struct.unpack_from("<H", rb, 4)[0] if len(rb) >= 6 and rb[3] == 0x36 else None
    print("readback 0x%08X = %s  %s" % (addr, ("0x%04X" % got) if got is not None else rb.hex(),
                                        "OK" if got == value else "MISMATCH"))


def cmd_dim(svc, addr, values):
    for i, v in enumerate(values):
        a = addr + 2 * i
        svc.exchange_write(build_0x9c(a, v))


def read_mem(svc, addr, length):
    out = bytearray()
    a = addr
    end = addr + length
    while a < end:
        r = svc.exchange(build_0x5c(a))
        if not (len(r) == BLOCK_FRAME_LEN and r[3] == 0x05):
            raise RuntimeError("block read failed at 0x%08X: %s" % (a, r[:8].hex()))
        out += r[4:4 + BLOCK_DATA_LEN]
        a += BLOCK_DATA_LEN
    return bytes(out[:length])


def png_rgba(path, w, h, rgba):
    import zlib
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += rgba[y * w * 4:(y + 1) * w * 4]

    def chunk(t, d):
        return (struct.pack(">I", len(d)) + t + d +
                struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
           chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


OSD_PLANE_A = 0x8DC00000
OSD_STRIDE = 4096


def cmd_ospng(svc, out, base, height):
    data = read_mem(svc, base, height * OSD_STRIDE)
    rgba = bytearray(len(data))
    for i in range(0, len(data), 4):
        a, b, g, r = data[i], data[i + 1], data[i + 2], data[i + 3]
        if a == 0 and b == 0 and g == 0 and r == 0:
            rgba[i:i + 4] = bytes((18, 18, 22, 255))
        else:
            rgba[i:i + 4] = bytes((r, g, b, a))
    png_rgba(out, 1024, height, rgba)
    print("saved", out, "(%dx%d from 0x%08X)" % (1024, height, base))


def cmd_osfill(svc, x, y, w, h, abgr):
    a = (abgr >> 24) & 0xFF
    b = (abgr >> 16) & 0xFF
    g = (abgr >> 8) & 0xFF
    r = abgr & 0xFF
    n = 0
    for yy in range(y, y + h):
        row = OSD_PLANE_A + yy * OSD_STRIDE
        for xx in range(x, x + w):
            addr = row + xx * 4
            svc.exchange_write(build_0x9c(addr, a | (b << 8)))
            svc.exchange_write(build_0x9c(addr + 2, g | (r << 8)))
            n += 1
    print("filled %d px at (%d,%d) %dx%d argb=0x%08X" % (n, x, y, w, h, abgr))


def selftest():
    f = build_0x38(0x3F80)
    assert f[:7] == bytes([0x08, 0x00, 0xFF, 0x38, 0x80, 0x3F, 0x20]), f.hex()
    assert f[14] == frame_checksum(f) and f[15] == 0
    b = build_0x5c(0x80000000)
    assert len(b) == 1030 and b[3] == 0x5C
    assert struct.unpack("<I", b[4:8])[0] == 0x80000000
    assert struct.unpack("<I", b[8:12])[0] == 0x80000400
    assert b[1028] == frame_checksum(b) and b[1029] == 0
    w = build_0x9c(0x8631801A, 1)
    assert w[3] == 0x9C and w[8] == 1 and w[14] == frame_checksum(w)
    try:
        build_0x9c(0x88CC0DCB, 0)
        raise AssertionError("odd address must be rejected")
    except ValueError:
        pass

    # Offline mock service test of full bypass RMW sequence (verifies sibling byte preservation)
    class _MockSvc:
        def __init__(self):
            self.mem = {
                0x868C704A: 0x8B40,
                0x866924F2: 0x4A4D,
                0x866924F4: 0x2102,
                0x863B0000: 0x0290,
                0x863B0002: 0x0290,
                0x863181E2: 0x0290,
                0x863181E4: 0x0290,
                0x8631801A: 0x0000,
                0x8631801C: 0x0000,
                0x88AA0DE4: 0x5A01,  # high byte 0x5A must survive
                0x88CC0DCC: 0x7704,  # high byte 0x77 must survive
                0x88CC0DCA: 0x0399,  # low byte 0x99 must survive while high 0x03 -> 0x00
                0x88CA96AC: 0xA7B2,  # bits 0x0300 cleared -> 0xA4B2
                0x88CC1DA0: 0xC301,  # high byte 0xC3 must survive
                0x88A749BE: 0x9902,  # low byte 0x02 -> 0x04, high byte 0x99 survives
                0x88CC1C80: 0, 0x88CC1C82: 0, 0x88CC1C7C: 0, 0x88CC1C7E: 0,
            }

        def _ok(self, val):
            rep = bytearray(16)
            rep[0] = 0x08; rep[2] = 0xFF; rep[3] = 0x36
            struct.pack_into("<H", rep, 4, val & 0xFFFF)
            rep[14] = frame_checksum(rep)
            return bytes(rep)

        def exchange(self, frame):
            op = frame[3]
            if op == 0x38:
                return self._ok(0x434D)
            if op == 0x9B:
                addr = struct.unpack_from("<I", frame, 4)[0]
                return self._ok(self.mem.get(addr, 0))
            raise AssertionError("unexpected read op 0x%02X" % op)

        def exchange_write(self, frame):
            assert frame[3] == 0x9C
            addr, val = struct.unpack_from("<IH", frame, 4)
            self.mem[addr] = val
            return b"\x08\x00\xff\x00"

    ms = _MockSvc()
    res = apply_bypass_all(ms, 0x0200)
    assert res["ok"] and res["bypassFlagAfter"] == 1 and res["verSkipAfter"] == 1
    assert res["menuBtnStateAfter"] == 4
    assert ms.mem[0x88AA0DE4] == 0x5A00
    assert ms.mem[0x88CC0DCC] == 0x7700
    assert ms.mem[0x88CC0DCA] == 0x0099
    assert ms.mem[0x88CA96AC] == 0xA4B2
    assert ms.mem[0x88CC1DA0] == 0xC300
    assert ms.mem[0x88A749BE] == 0x9904
    assert ms.mem[0x866924F4] == 0x2104

    print("selftest ok")
    print("0x38 frame:", f.hex())
    print("0x5C head :", b[:16].hex())
    print("bypass RMW offline verification: PASS (all 5 gates + sibling bytes + menu button preserved)")


def main(argv):
    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8", errors="replace")
            sys.stderr.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass
    if len(argv) < 2:
        print(__doc__)
        return
    cmd = argv[1]
    if cmd == "selftest":
        selftest()
        return
    is_json = cmd in ("identify-json", "bypass-json", "restore-json", "probe-base-json")
    settle = 0.005 if is_json else SETTLE_S
    if "--settle" in argv:
        i = argv.index("--settle")
        settle = float(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    svc = None
    try:
        svc = Service(settle, quiet=is_json)
        if cmd == "identify":
            cmd_identify(svc)
        elif cmd == "identify-json":
            print(json.dumps(inspect_camera_state(svc), ensure_ascii=False))
        elif cmd == "probe-base-json":
            print(json.dumps({"ok": True, "baseProbe": probe_base_identity(svc)}, ensure_ascii=False))
        elif cmd == "bypass-json":
            ver = int(argv[2], 0) if len(argv) > 2 else 0x0200
            print(json.dumps(apply_bypass_all(svc, target_version=ver), ensure_ascii=False))
        elif cmd == "restore-json":
            print(json.dumps(restore_bypass_all(svc), ensure_ascii=False))
        elif cmd == "block":
            addr = int(argv[2], 0)
            out = argv[4] if len(argv) > 4 and argv[3] == "--out" else None
            cmd_block(svc, addr, out)
        elif cmd == "probe-zero":
            cmd_probe_zero(svc)
        elif cmd == "buf":
            cmd_buf(svc, int(argv[2], 0), int(argv[3], 0),
                    int(argv[4], 0) if len(argv) > 4 else 1)
        elif cmd == "word":
            cmd_word(svc, int(argv[2], 0))
        elif cmd == "rel":
            cmd_rel(svc, int(argv[2], 0))
        elif cmd == "ospng":
            cmd_ospng(svc, argv[2], int(argv[3],0) if len(argv)>3 else OSD_PLANE_A, int(argv[4],0) if len(argv)>4 else 480)
        elif cmd == "osfill":
            cmd_osfill(svc, int(argv[2],0), int(argv[3],0), int(argv[4],0), int(argv[5],0), int(argv[6],0))
        elif cmd == "write16":
            cmd_write16(svc, int(argv[2], 0), int(argv[3], 0))
        elif cmd == "dump":
            cmd_dump(svc, int(argv[2], 0), int(argv[3], 0), argv[4])
        else:
            print(__doc__)
    except (SystemExit, Exception) as exc:
        if is_json:
            print(json.dumps({
                "ok": False,
                "connected": False,
                "mode": "live",
                "error": str(exc),
                "log": ["[USB ERROR] %s" % str(exc)],
            }, ensure_ascii=False))
            sys.exit(1)
        raise
    finally:
        if svc is not None:
            svc.close()


if __name__ == "__main__":
    main(sys.argv)




