#!/usr/bin/env python3
"""Fault injection against package-level boot immutability (no hardware writes)."""
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

from pack_firmware import DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL, parse_entry, run_aes5
from verify_boot_integrity import POLICY, verify, program_checks


class BootIntegrityTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix='s5-boot-guard-tests-')
        cls.root = Path(cls.temp.name)
        cls.official = DEFAULT_OFFICIAL_BIN.read_bytes()
        cls.plain = {}
        for index in range(4):
            entry = parse_entry(cls.official, index)
            out = cls.root / f'original-{index}.bin'
            run_aes5(DEFAULT_TOOL, DEFAULT_OFFICIAL_BIN, out, entry['iv'],
                     entry['offset'], entry['size'], False)
            cls.plain[index] = out.read_bytes()

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def changed_package(self, index, offset):
        """Make a self-consistent component hash and CRC, so those cannot mask
        a missing immutable-baseline check."""
        entry = parse_entry(self.official, index)
        data = bytearray(self.plain[index])
        data[offset] ^= 1
        plain = self.root / f'modified-plain-{index}-{offset:x}.bin'
        cipher = self.root / f'modified-cipher-{index}-{offset:x}.bin'
        plain.write_bytes(data)
        run_aes5(DEFAULT_TOOL, plain, cipher, entry['iv'], 0, len(data), True)
        pkg = bytearray(self.official)
        pkg[entry['offset']:entry['offset'] + entry['size']] = cipher.read_bytes()
        start = entry['table_off'] + 0x1C
        pkg[start:start + 32] = hashlib.sha256(data).digest()
        struct.pack_into('<I', pkg, 0x40, zlib.crc32(pkg[0x200:]) & 0xFFFFFFFF)
        path = self.root / 'mutation.bin'
        path.write_bytes(pkg)
        return path

    def test_official_passes(self):
        self.assertEqual(verify(DEFAULT_OFFICIAL_BIN, DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL)['status'], 'PASS')

    def test_rehashed_loader_changes_rejected(self):
        for index in range(3):
            with self.subTest(loader=index + 1):
                path = self.changed_package(index, 0)
                report = verify(path, DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL)
                self.assertEqual(report['status'], 'FAIL')
                self.assertFalse(report['loaders'][index]['passed'])

    def test_rehashed_program_changes_rejected(self):
        policy = json.loads(POLICY.read_text())
        base = int(policy['program_base'], 16)
        for address in (0x06280000, 0x063C8BE2, 0x063CA7A6, 0x065451F2,
                        0x06867D12, 0x068C704E):
            with self.subTest(address=hex(address)):
                path = self.changed_package(3, address - base)
                report = verify(path, DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL)
                self.assertEqual(report['status'], 'FAIL')
                self.assertTrue(any(not row['passed'] for row in report['program_regions']))

    def test_loader_metadata_change_rejected(self):
        pkg = bytearray(self.official)
        entry = parse_entry(pkg, 0)
        pkg[entry['table_off'] + 0x4C] ^= 1
        path = self.root / 'metadata.bin'
        path.write_bytes(pkg)
        report = verify(path, DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL)
        self.assertEqual(report['status'], 'FAIL')
        self.assertFalse(report['loaders'][0]['descriptor_equal'])

    def test_loader_layout_change_rejected(self):
        pkg = bytearray(self.official)
        entry = parse_entry(pkg, 0)
        pkg[entry['table_off'] + 0x0C] ^= 1
        path = self.root / 'layout.bin'
        path.write_bytes(pkg)
        with self.assertRaisesRegex(ValueError, 'layout changed'):
            verify(path, DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL)

    def test_explicit_ecdsa_profile_accepts_only_exact_patch(self):
        policy = json.loads(POLICY.read_text())
        base = int(policy['program_base'], 16)
        program = bytearray(self.plain[3])
        off = 0x068C704E - base
        program[off:off + 2] = bytes.fromhex('23e0')
        strict = program_checks(self.plain[3], program, policy)
        self.assertEqual(sum(not x['passed'] for x in strict), 1)
        authorized = program_checks(self.plain[3], program, policy, True)
        self.assertTrue(all(x['passed'] for x in authorized))
        self.assertEqual(sum(not x['matches_official'] for x in authorized), 1)
        self.assertEqual(sum(x['changed_bytes'] for x in authorized), 2)
        missing = program_checks(self.plain[3], self.plain[3], policy, True)
        self.assertFalse(all(x['passed'] for x in missing))

    def test_ecdsa_profile_still_rejects_other_boot_changes(self):
        policy = json.loads(POLICY.read_text())
        base = int(policy['program_base'], 16)
        for address in (0x063C8BE2, 0x063CA7A6, 0x065451F2, 0x06867D12,
                        0x068C704E, 0x068C7050):
            with self.subTest(address=hex(address)):
                program = bytearray(self.plain[3])
                off = 0x068C704E - base
                program[off:off + 2] = bytes.fromhex('23e0')
                program[address - base] ^= 1
                result = program_checks(self.plain[3], program, policy, True)
                self.assertFalse(all(x['passed'] for x in result))


if __name__ == '__main__':
    unittest.main()
