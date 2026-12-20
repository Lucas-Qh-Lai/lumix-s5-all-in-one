#!/usr/bin/env python3
"""Stdlib-only QEMU ARMv7-A harness for Lumix DC-S5 (MC801 / FW V2.9) firmware tests.

Loads decrypted firmware partitions into low physical RAM and configures an ARMv7 L1
1MB section page table mapping both 0x00000000..0x7FFFFFFF (identity) and
0x80000000..0x8FFFFFFF -> 0x00000000..0x0FFFFFFF (S5 dual-alias DRAM hardware model).
"""

from __future__ import annotations

import hashlib
import json
import re
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

# Pre-assembled ARMv7-A MMU enable stub (56 bytes)
MMU_INIT_CODE = bytes.fromhex(
    "0000a0e3500f02ee0106a0e3100f02ee"
    "0100a0e3100f03ee0000a0e3170f08ee"
    "4ff07ff5100f11ee010080e3100f01ee"
    "6ff07ff51eff2fe1"
)

STATE_ADDR = 0x07200000
TABLE_ADDR = 0x070FC000
LOADER_CAVE_LOW = 0x070F8000

RAW_DISPATCH = 0x06642D22
RAW_TRANSLATOR = 0x0663EB5A
UI_ENTRY = 0x066BEEA6
KEY_DISPATCH = 0x06643680
RECEIVER = 0x06475886
CHECK_DRIVE = 0x0668794A

PARSE, OPEN, READ, WRITE, CLOSE, SEEK = (
    0x06426DA6, 0x067DC0D4, 0x06432F00, 0x067302D4, 0x067DA160, 0x067ADAC8
)
COMMIT, ISP, GET_DESC, AVIO_SET_WFM = 0x0683291C, 0x066AE6BC, 0x87864ACC, 0x0678DA82
ORIG_REAR_TOUCH, UI_RELEASE_MSG = 0x0686697C, 0x067F0DD0
CEVA_IS_RUNNING, CEVA_STOP, CEVA_START = 0x067977B6, 0x067977BC, 0x067976FA
EGL_GET_THR, VG_GET_CTX = 0x064C0D32, 0x065DAAB4
VG_FLUSH, VG_FINISH, VG_GET_ERROR = 0x065D92A2, 0x065D92CA, 0x065D92F2
EGL_QUERY_SURF = 0x064C2180
VG_GETI, VG_SETI, VG_SETFV, VG_CLEAR = 0x065D9450, 0x065D93D6, 0x065D93F2, 0x065D9B0C
VG_CREATE_IMG, VG_DESTROY_IMG, VG_SUBDATA = 0x065D9E78, 0x065D9EA0, 0x065D9EF0
VG_SET_PIXELS, VG_WRITE_PIXELS = 0x065DA020, 0x065DA06C
EGL_THR_STATE_VA = 0x0A003800
QUERIES = [
    0x06844CCA, 0x06844F22, 0x066A7100, 0x066A3714, 0x0663BDDC,
    0x066AB3CA, 0x066C1958, 0x066ADCFC, 0x066ADCBC,
]
DRIVES = [0x8C2C41C0 + i * 0x120F10 + 0x98ED8 for i in range(3)]

STACK = 0x0A002FF0
BUFFER = 0x0A003000
RET = 0x0A003F00


def parse_elf32_syms(obj_bytes: bytes, base_addr: int) -> dict[str, int]:
    assert obj_bytes[:4] == b"\x7fELF"
    e_shoff = struct.unpack_from("<I", obj_bytes, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", obj_bytes, 46)
    sections = []
    for i in range(e_shnum):
        o = e_shoff + i * e_shentsize
        sh_name, sh_type, sh_flags, _, sh_offset, sh_size, sh_link, _, sh_align, _ = struct.unpack_from("<10I", obj_bytes, o)
        data = b"" if sh_type == 8 else obj_bytes[sh_offset:sh_offset + sh_size]
        sections.append({
            "idx": i, "name_off": sh_name, "type": sh_type, "flags": sh_flags,
            "size": sh_size, "link": sh_link, "align": max(1, sh_align), "data": data, "name": "",
        })
    shstr = sections[e_shstrndx]["data"]
    for s in sections:
        s["name"] = shstr[s["name_off"]:shstr.index(b"\x00", s["name_off"])].decode("ascii", "replace")
    symtab = next(s for s in sections if s["name"] == ".symtab")
    strtab = sections[symtab["link"]]["data"]

    sec_bases: dict[int, int] = {}
    cur = base_addr
    prog_secs = [
        s for s in sections
        if (s["flags"] & 0x2) and s["size"] > 0 and s["type"] != 8
        and s["name"].startswith((".text", ".rodata", ".data"))
    ]
    order_key = lambda s: (
        0 if s["name"] == ".text.entry" else
        1 if s["name"].startswith(".text") else
        2 if s["name"].startswith(".rodata") else 3,
        s["idx"],
    )
    for s in sorted(prog_secs, key=order_key):
        align = max(4, s["align"])
        cur = (cur + align - 1) & ~(align - 1)
        sec_bases[s["idx"]] = cur
        cur += s["size"]

    syms = {}
    for off in range(0, symtab["size"], 16):
        st_name, st_value, _, _, _, st_shndx = struct.unpack_from("<IIIBBH", symtab["data"], off)
        name = strtab[st_name:strtab.index(b"\x00", st_name)].decode("ascii", "replace")
        if name and st_shndx in sec_bases:
            syms[name] = sec_bases[st_shndx] + st_value
    return syms


def _connect_unix(path: Path, process: subprocess.Popen, timeout: float) -> socket.socket:
    deadline = time.monotonic() + timeout
    while True:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(max(0.01, deadline - time.monotonic()))
        try:
            sock.connect(str(path))
            return sock
        except (FileNotFoundError, ConnectionRefusedError):
            sock.close()
            if process.poll() is not None:
                raise RuntimeError("QEMU exited during startup")
            if time.monotonic() >= deadline:
                raise TimeoutError(f"Timed out connecting to QEMU socket: {path}")
            time.sleep(0.02)


class _QMP:
    def __init__(self, sock: socket.socket, timeout: float):
        self.sock, self.timeout, self.buffer, self.seq = sock, timeout, bytearray(), 0
        if "QMP" not in self._msg(time.monotonic() + timeout):
            raise RuntimeError("Invalid QMP greeting")
        self.command("qmp_capabilities")

    def _msg(self, deadline: float) -> dict:
        while b"\n" not in self.buffer:
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError("QMP timeout")
            self.sock.settimeout(left)
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError("QEMU closed QMP")
            self.buffer.extend(chunk)
        line, _, rest = self.buffer.partition(b"\n")
        self.buffer = bytearray(rest)
        return json.loads(line)

    def command(self, name: str, args: dict | None = None, timeout: float | None = None):
        self.seq += 1
        msg = {"execute": name, "id": self.seq}
        if args is not None:
            msg["arguments"] = args
        deadline = time.monotonic() + (self.timeout if timeout is None else timeout)
        self.sock.settimeout(max(0.01, deadline - time.monotonic()))
        self.sock.sendall(json.dumps(msg).encode() + b"\n")
        while True:
            res = self._msg(deadline)
            if res.get("id") != self.seq:
                continue
            if "error" in res:
                raise RuntimeError(f"QMP error: {res['error']}")
            return res["return"]

    def close(self) -> None:
        self.sock.close()


class _RSP:
    def __init__(self, sock: socket.socket, timeout: float):
        self.sock, self.timeout, self.buffer = sock, timeout, bytearray()
        self.packet_size = 4096
        feats = self.request("qSupported:xmlRegisters=arm")
        m = re.search(r"(?:^|;)PacketSize=([0-9a-fA-F]+)", feats)
        if m:
            self.packet_size = int(m.group(1), 16)
        self.request("Hg0")
        self.request("Hc0")
        self.request("?")

    def _byte(self, deadline: float) -> int:
        if not self.buffer:
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError("GDB RSP timeout")
            self.sock.settimeout(left)
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError("QEMU closed GDB RSP")
            self.buffer.extend(chunk)
        v = self.buffer[0]
        del self.buffer[0]
        return v

    def _packet(self, deadline: float) -> bytes:
        while True:
            v = self._byte(deadline)
            if v == ord("-"):
                raise RuntimeError("RSP rejected checksum")
            if v == ord("$"):
                break
        wire = bytearray()
        while True:
            v = self._byte(deadline)
            if v == ord("#"):
                break
            wire.append(v)
        csum = bytes((self._byte(deadline), self._byte(deadline)))
        if sum(wire) % 256 != int(csum, 16):
            self.sock.sendall(b"-")
            raise RuntimeError("RSP bad checksum")
        self.sock.sendall(b"+")
        dec, i = bytearray(), 0
        while i < len(wire):
            v = wire[i]
            if v == ord("}"):
                i += 1
                dec.append(wire[i] ^ 0x20)
            elif v == ord("*"):
                i += 1
                dec.extend(bytes((dec[-1],)) * (wire[i] - 29))
            else:
                dec.append(v)
            i += 1
        return bytes(dec)

    def _response(self, deadline: float) -> str:
        while True:
            rep = self._packet(deadline)
            if rep.startswith(b"O") and rep != b"OK":
                continue
            if re.fullmatch(rb"E[0-9a-fA-F]{2}.*", rep):
                raise RuntimeError("GDB error: " + rep.decode("ascii"))
            return rep.decode("ascii")

    def request(self, cmd: str, timeout: float | None = None) -> str:
        payload = cmd.encode("ascii")
        deadline = time.monotonic() + (self.timeout if timeout is None else timeout)
        self.sock.settimeout(max(0.01, deadline - time.monotonic()))
        self.sock.sendall(b"$" + payload + b"#" + ("%02x" % (sum(payload) % 256)).encode())
        return self._response(deadline)

    def interrupt(self, timeout: float = 2.0) -> str:
        self.sock.settimeout(timeout)
        self.sock.sendall(b"\x03")
        return self._response(time.monotonic() + timeout)

    def close(self) -> None:
        self.sock.close()


class QemuArm:
    def __init__(self, qemu_path: str | Path, output_dir: Path, ram: str = "512M",
                 cpu: str = "cortex-a7", timeout: float = 10.0, loads=None):
        self.qemu_path = str(qemu_path)
        self.output_dir = Path(output_dir).resolve()
        self.ram, self.cpu, self.timeout = ram, cpu, timeout
        self.loads = [(Path(p).resolve(), a, Path(p).stat().st_size) for p, a in (loads or [])]
        self.process = self.qmp = self.rsp = self.temp = self.stderr = None

    def __enter__(self) -> "QemuArm":
        self.output_dir.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix="s5-rsp-", dir="/tmp")
        qmp_path = Path(self.temp.name) / "qmp"
        gdb_path = Path(self.temp.name) / "gdb"
        cmd = [
            self.qemu_path, "-M", "none", "-cpu", self.cpu,
            "-m", self.ram, "-S", "-accel", "tcg,thread=single",
            "-display", "none", "-monitor", "none", "-serial", "none",
            "-no-user-config", "-nodefaults",
            "-qmp", f"unix:{qmp_path},server=on,wait=off",
            "-gdb", f"unix:{gdb_path},server=on,wait=off",
        ]
        for path, addr, _ in self.loads:
            cmd += ["-device", f"loader,file={path},addr=0x{addr:x},force-raw=on"]
        self.stderr = (self.output_dir / "qemu-stderr.log").open("wb")
        self.process = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=self.stderr)
        self.qmp = _QMP(_connect_unix(qmp_path, self.process, self.timeout), self.timeout)
        self.rsp = _RSP(_connect_unix(gdb_path, self.process, self.timeout), self.timeout)
        return self

    def __exit__(self, *args) -> None:
        if self.process is not None and self.process.poll() is None:
            if self.qmp:
                try:
                    self.qmp.command("quit", timeout=2)
                except Exception:
                    pass
            try:
                self.process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=2)
        if self.rsp:
            self.rsp.close()
        if self.qmp:
            self.qmp.close()
        if self.stderr:
            self.stderr.close()
        if self.temp:
            self.temp.cleanup()

    @staticmethod
    def _reg(r) -> int:
        if isinstance(r, str):
            aliases = {"sp": 13, "lr": 14, "pc": 15, "cpsr": 25}
            return aliases[r] if r in aliases else int(r[1:])
        return r

    def read_reg(self, r) -> int:
        return int.from_bytes(bytes.fromhex(self.rsp.request(f"p{self._reg(r):x}")), "little")

    def write_reg(self, r, val: int) -> None:
        rep = self.rsp.request(f"P{self._reg(r):x}={(val & 0xFFFFFFFF).to_bytes(4, 'little').hex()}")
        if rep != "OK":
            raise RuntimeError(f"Register write failed: {rep}")

    def read_mem(self, addr: int, size: int) -> bytes:
        res = bytearray()
        chunk_sz = max(1, (self.rsp.packet_size - 64) // 2)
        for off in range(0, size, chunk_sz):
            c = min(chunk_sz, size - off)
            res.extend(bytes.fromhex(self.rsp.request(f"m{addr + off:x},{c:x}")))
        return bytes(res)

    def write_mem(self, addr: int, data: bytes) -> None:
        data = bytes(data)
        chunk_sz = max(1, (self.rsp.packet_size - 64) // 2)
        for off in range(0, len(data), chunk_sz):
            c = data[off:off + chunk_sz]
            rep = self.rsp.request(f"M{addr + off:x},{len(c):x}:{c.hex()}")
            if rep != "OK":
                raise RuntimeError(f"Memory write failed @ 0x{addr + off:x}: {rep}")

    def breakpoint_add(self, addr: int, kind: int = 2) -> None:
        rep = self.rsp.request(f"Z0,{addr:x},{kind:x}")
        if rep != "OK":
            raise RuntimeError(f"Breakpoint add failed @ 0x{addr:x}: {rep}")

    def resume(self, timeout: float = 10.0) -> str:
        try:
            rep = self.rsp.request("c", timeout=timeout)
        except (TimeoutError, socket.timeout):
            self.rsp.interrupt(timeout=2)
            raise TimeoutError("Guest timed out") from None
        if not rep or rep[0] not in "STWX":
            raise RuntimeError("Unexpected GDB stop reply: " + rep)
        return rep


class S5QemuHarness:
    """High-level S5 firmware execution harness with dual-alias MMU, SD FS mock,
    native physical key dispatch, ISP LUT mock, and UI commit/EGL mocks."""

    def __init__(self, build_dir: Path, output_dir: Path, mod_bytes: bytes | None = None,
                 qemu_bin: str = "qemu-system-arm"):
        self.build_dir = Path(build_dir)
        self.output_dir = Path(output_dir)
        self.mod_bytes = mod_bytes if mod_bytes is not None else (self.build_dir / "S5_MOD.BIN").read_bytes()
        self.files: dict[str, bytes] = {"A:\\S5_MOD.BIN": self.mod_bytes}
        s5_mods_dir = self.build_dir / "S5_MODS"
        if s5_mods_dir.is_dir():
            for pf in sorted(s5_mods_dir.glob("*.S5P")):
                self.files[f"A:\\S5_MODS\\{pf.name}"] = pf.read_bytes()
        self.fds: dict[int, list] = {}
        self.fd = 100
        self.readonly = False
        self.write_fault: str | None = None
        self.fs_events: list[dict] = []
        self.stock: list[list[int]] = []
        self.isp: list[list[int]] = []
        self.wfm_calls: list[list[int]] = []
        self.forwarded: list[dict] = []
        self.fs_calls = 0
        self.commits = 0
        self.stock_rear_touch: list[list[int]] = []
        self.released_touch_msgs: list[int] = []
        self.cdnn_loads: list[list[int]] = []
        self.ceva_events: list[str] = []
        self.ceva_running = True
        self.egl_api = 0x30A1  # EGL_OPENVG_API
        self.vg_ctx = 0x11112222
        self.vg_finish_calls = 0
        self.vg_err = 0
        self.calls: list[dict] = []
        self.syms = parse_elf32_syms((self.build_dir / "s5_loader.o").read_bytes(), LOADER_CAVE_LOW)

        dec_dir = REPO_ROOT / "work" / "s5_v29_decrypted"
        self.emu = QemuArm(
            qemu_bin,
            self.output_dir,
            ram="512M",
            loads=[
                (self.build_dir / "03_program.bin", 0x06280000),
                (dec_dir / "05_postboot1.bin", 0x07267000),
                (self.build_dir / "07_postboot3.bin", 0x07707000),
            ],
        )

    def __enter__(self) -> "S5QemuHarness":
        self.e = self.emu.__enter__()
        for addr in [RET, UI_ENTRY + 4, RAW_DISPATCH, PARSE, OPEN, READ, WRITE, CLOSE, SEEK,
                     COMMIT, ISP, GET_DESC, AVIO_SET_WFM, ORIG_REAR_TOUCH, UI_RELEASE_MSG, 0x068099B6,
                     CEVA_IS_RUNNING, CEVA_STOP, CEVA_START, EGL_GET_THR, VG_GET_CTX,
                     VG_FLUSH, VG_FINISH, VG_GET_ERROR, EGL_QUERY_SURF,
                     VG_GETI, VG_SETI, VG_SETFV, VG_CLEAR,
                     VG_CREATE_IMG, VG_DESTROY_IMG, VG_SUBDATA, VG_SET_PIXELS, VG_WRITE_PIXELS] + QUERIES:
            self.e.breakpoint_add(addr)
        for addr in (4, 12, 16):
            self.e.breakpoint_add(addr, kind=4)

        # Configure ARMv7 L1 1MB section table @ 0x00100000:
        # - 0x00000000..0x7FFFFFFF -> identity
        # - 0x80000000..0x9FFFFFFF -> alias to physical 0x00000000..0x1FFFFFFF (512MB RAM)
        ttb = [
            (((i - 0x800) << 20) | 0x11C02) if 0x800 <= i < 0xA00 else ((i << 20) | 0x11C02)
            for i in range(4096)
        ]
        self.e.write_mem(0x00100000, struct.pack("<4096I", *ttb))
        self.e.write_mem(0x00010000, MMU_INIT_CODE)
        self.e.write_reg("cpsr", 0x600001D3)
        self.e.write_reg("lr", RET | 1)
        self.jump(0x00010000)
        self.e.resume(timeout=5)
        assert self.e.read_reg("pc") == RET, "MMU + dual-alias setup failed"

        # Seed default V-Log photo style & slot1 pointer
        self.e.write_mem(0x08CC1864, b"\x0b")
        self.e.write_mem(0x08A9D480, struct.pack("<I", 0x062B6C00))
        return self

    def __exit__(self, *args) -> None:
        self.emu.__exit__(*args)

    def jump(self, target: int) -> None:
        self.e.write_reg("pc", target & ~1)
        cpsr = self.e.read_reg("cpsr")
        self.e.write_reg("cpsr", (cpsr | 0x20) if (target & 1) else (cpsr & ~0x20))

    def ret(self, val: int | None = None) -> None:
        if val is not None:
            self.e.write_reg(0, val & 0xFFFFFFFF)
        self.jump(self.e.read_reg("lr"))

    def read_cstr(self, ptr: int) -> str:
        return self.e.read_mem(ptr, 128).split(b"\x00", 1)[0].decode("ascii", errors="replace")

    def state_byte(self, offset: int) -> int:
        return self.e.read_mem(STATE_ADDR + offset, 1)[0]

    def ready_drive(self, index: int, ready: bool = True) -> None:
        self.e.write_mem(DRIVES[index], struct.pack("<4H", index, 0, 1, 2 if ready else 0))

    def handle(self, pc: int) -> None:
        e = self.e
        if pc in (4, 12, 16):
            raise AssertionError(f"ARM exception vector 0x{pc:x} pc=0x{e.read_reg('pc'):x} lr=0x{e.read_reg('lr'):x}")
        if pc in QUERIES:
            self.ret(0)
        elif pc == RAW_DISPATCH:
            src, ptr = e.read_reg(0), e.read_reg(1)
            self.forwarded.append({"source": src, "ptr": hex(ptr), "loaded": e.read_mem(TABLE_ADDR + 8, 1)[0]})
            e.write_reg(0, ptr)
            self.jump(RAW_TRANSLATOR | 1)
        elif pc == UI_ENTRY + 4:
            self.stock.append([e.read_reg(i) for i in range(3)])
            sp = e.read_reg("sp")
            vals = struct.unpack("<6I", e.read_mem(sp, 24))
            for r, v in zip((4, 5, 6, 7, 8, 14), vals):
                e.write_reg(r, v)
            e.write_reg("sp", sp + 24)
            self.ret()
        elif pc == COMMIT:
            self.commits += 1
            self.ret()
        elif pc == ISP:
            self.isp.append([e.read_reg(i) for i in range(3)])
            self.ret()
        elif pc == AVIO_SET_WFM:
            h_arg = struct.unpack("<I", e.read_mem(e.read_reg("sp"), 4))[0]
            self.wfm_calls.append([e.read_reg(i) for i in range(4)] + [h_arg])
            self.ret()
        elif pc == GET_DESC:
            self.ret(0)
        elif pc == ORIG_REAR_TOUCH:
            pkt = e.read_reg(0)
            xy = struct.unpack("<HH", e.read_mem(pkt, 4))
            ev = struct.unpack("<H", e.read_mem(pkt + 8, 2))[0]
            self.stock_rear_touch.append([xy[0], xy[1], ev])
            self.ret()
        elif pc == UI_RELEASE_MSG:
            self.released_touch_msgs.append(e.read_reg(0))
            self.ret()
        elif pc == 0x068099B6:
            self.cdnn_loads.append([e.read_reg(0), e.read_reg(1), e.read_reg(2)])
            self.ret(0)
        elif pc == CEVA_IS_RUNNING:
            self.ret(1 if self.ceva_running else 0)
        elif pc == CEVA_STOP:
            self.ceva_events.append("stop")
            self.ceva_running = False
            self.ret(0)
        elif pc == CEVA_START:
            self.ceva_events.append("start")
            self.ceva_running = True
            self.ret(0)
        elif pc == EGL_GET_THR:
            e.write_mem(EGL_THR_STATE_VA, struct.pack("<4I", 0, 0, self.egl_api, 0))
            self.ret(EGL_THR_STATE_VA)
        elif pc == VG_GET_CTX:
            self.ret(self.vg_ctx)
        elif pc == VG_FLUSH:
            self.ret()
        elif pc == VG_FINISH:
            self.vg_finish_calls += 1
            self.ret()
        elif pc == VG_GET_ERROR:
            err = self.vg_err
            self.vg_err = 0
            self.ret(err)
        elif pc == EGL_QUERY_SURF:
            attr, out_p = e.read_reg(2), e.read_reg(3)
            e.write_mem(out_p, struct.pack("<i", 1024 if attr == 0x3057 else 768))
            self.ret(1)
        elif pc == VG_GETI:
            self.ret(1)
        elif pc == VG_CREATE_IMG:
            self.ret(1)
        elif pc in (VG_SETI, VG_SETFV, VG_CLEAR, VG_DESTROY_IMG, VG_SUBDATA, VG_SET_PIXELS, VG_WRITE_PIXELS):
            self.ret()
        elif pc in (PARSE, OPEN, READ, WRITE, CLOSE, SEEK):
            self.fs_calls += 1
            r0, r1, r2, r3 = [e.read_reg(i) for i in range(4)]
            self.fs_events.append({"pc": hex(pc), "args": [r0, r1, r2, r3]})
            if pc == PARSE:
                path = self.read_cstr(r0)
                e.write_mem(r1, struct.pack("<I", 1 if path.startswith("A:") else 2))
                e.write_mem(r2, struct.pack("<I", r0))
                e.write_mem(r3, b"\x00\x00")
                self.ret(0)
            elif pc == OPEN:
                path = self.read_cstr(r2)
                # Real 03_program.bin @ 0x067DBF0A..0x067DBF12 & fopen("wb") @ 0x063E3CA8..0x063E3CD8:
                #   0x0001 = O_RDONLY (0xA406 if missing)
                #   0x0402 = O_WRONLY | O_CREAT (creates new file; 0xA406 if already exists!)
                #   0x0802 = O_WRONLY | O_TRUNC (truncates existing file; 0xA406 if missing!)
                #   0x0002 = O_WRONLY (writes existing file; 0xA406 if missing!)
                #   0x0800 = legacy create-if-not-exists (0xA405 if exists)
                if (r3 & 1) and (r3 & 0x0D00):
                    self.ret(0xA403)
                    return
                is_read = (r3 & 0x000F) == 0x0001
                if is_read:
                    if path not in self.files:
                        self.ret(0xA406)
                        return
                else:
                    if self.readonly:
                        self.ret(0xA406)
                        return
                    if r3 == 0x0800:
                        if path in self.files:
                            self.ret(0xA405)
                            return
                        self.files[path] = b""
                    elif r3 == 0x0402:
                        if path in self.files:
                            self.ret(0xA406)
                            return
                        self.files[path] = b""
                    elif r3 == 0x0802:
                        if path not in self.files:
                            self.ret(0xA406)
                            return
                        self.files[path] = b""
                    elif r3 == 0x0002:
                        if path not in self.files:
                            self.ret(0xA406)
                            return
                    else:
                        self.files[path] = b""
                self.fd += 1
                self.fds[self.fd] = [path, 0]
                e.write_mem(r1, struct.pack("<I", self.fd))
                self.ret(0)
            elif pc == CLOSE:
                self.fds.pop(r0, None)
                self.ret(0)
            elif pc == SEEK:
                self.fds[r0][1] = r1
                self.ret(0)
            elif pc in (READ, WRITE):
                stat = struct.unpack("<I", e.read_mem(e.read_reg("sp") + 4, 4))[0]
                path, offset = self.fds[r0]
                if pc == READ:
                    data = self.files[path][offset:offset + r3]
                    e.write_mem(r1, data)
                else:
                    if self.write_fault == "error":
                        e.write_mem(stat, struct.pack("<II", 0, 0))
                        self.ret(0xA406)
                        return
                    data = e.read_mem(r1, r3)
                    if self.write_fault == "short":
                        data = data[:-1]
                    self.files[path] = self.files[path][:offset] + data + self.files[path][offset + len(data):]
                self.fds[r0][1] += len(data)
                e.write_mem(stat, struct.pack("<II", 0, len(data)))
                self.ret(0)
        else:
            raise AssertionError(f"Unhandled breakpoint 0x{pc:x}")

    def call(self, entry: int, *args: int, timeout: float = 30.0) -> int:
        e = self.e
        saved = [0x12340000 + 0x101 * i for i in range(8)]
        for r, val in zip(range(4, 12), saved):
            e.write_reg(r, val)
        for r, val in enumerate(args):
            e.write_reg(r, val)
        e.write_reg("sp", STACK)
        e.write_reg("lr", RET | 1)
        e.write_reg("cpsr", 0x600001D3)
        self.jump(entry | 1)
        start = time.monotonic()
        hits = 0
        while True:
            left = timeout - (time.monotonic() - start)
            if left <= 0 or hits >= 4000:
                raise TimeoutError(f"Call 0x{entry:x} exceeded boundary (hits={hits})")
            stop = e.resume(timeout=min(left, 30.0))
            pc = e.read_reg("pc")
            if pc == RET:
                break
            assert stop.startswith(("T05", "S05")), stop
            self.handle(pc)
            hits += 1
        assert e.read_reg("sp") == STACK, "SP corrupted"
        assert [e.read_reg(i) for i in range(4, 12)] == saved, "Callee-saved registers corrupted"
        ret = e.read_reg(0)
        self.calls.append({"entry": hex(entry), "ret": ret, "hits": hits})
        return ret

    def physical_key(self, mask: int = 8, bank: int = 0, action: int = 0) -> None:
        raw = bytearray(0x58)
        struct.pack_into("<I", raw, bank + (4, 8, 12)[action], mask)
        self.e.write_mem(BUFFER, raw)
        self.e.write_mem(BUFFER + 0x100, struct.pack("<4I", 0, 0, 0x11F001, BUFFER))
        assert self.call(RECEIVER, BUFFER + 0x100) == 1

    def open_control_center(self) -> int:
        return self.call(self.syms["ldr_setup_menu_handler"])

    def gui_key(self, key: int, action: int = 0) -> int:
        return self.call(UI_ENTRY, 0x0F000002, (action << 16) | key, 0)

    def raw_ui_key(self, mask: int = 8, bank: int = 0, action: int = 0) -> None:
        raw = bytearray(0x58)
        struct.pack_into("<I", raw, bank + (4, 8, 12)[action], mask)
        self.e.write_mem(BUFFER, raw)
        self.call(RAW_TRANSLATOR, BUFFER)

    def rear_touch(self, x: int, y: int, event: int = 1) -> None:
        pkt = bytearray(22)
        struct.pack_into("<HH", pkt, 0, x, y)
        struct.pack_into("<H", pkt, 8, event)
        self.e.write_mem(BUFFER + 0x200, pkt)
        self.e.write_mem(BUFFER + 0x100, struct.pack("<4I", 0, 0, 0x11F410, BUFFER + 0x200))
        assert self.call(RECEIVER, BUFFER + 0x100) == 1
