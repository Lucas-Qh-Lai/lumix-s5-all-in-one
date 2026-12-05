#!/usr/bin/env python3
"""Verify pinned loader/boot bytes, optionally requiring one exact declared patch.

This checks the packaged artifact, including shared recovery validation, not
only the boot entry. It does not prove complete call coverage or recoverability.
"""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile

from pack_firmware import (DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL, ENTRY_SIZE,
                           OFFICIAL_SHA256, parse_entry, run_aes5)

POLICY = Path(__file__).with_name('boot_integrity_policy.json')
ECDSA_ADDRESS = 0x068C704E
ECDSA_STOCK = bytes.fromhex('21d0')
ECDSA_PATCHED = bytes.fromhex('23e0')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def program_checks(official, candidate, policy, permanent_ecdsa=False):
    if digest(official) != policy['official_program_sha256']:
        raise ValueError('Official program is not the pinned V2.9 baseline')
    base = int(policy['program_base'], 16)
    patch_off = ECDSA_ADDRESS - base
    if official[patch_off:patch_off + 2] != ECDSA_STOCK:
        raise ValueError('Unexpected original ECDSA instruction')
    checks = []
    for region in policy['program_regions']:
        start, end = int(region['start'], 16), int(region['end_exclusive'], 16)
        lo, hi = start - base, end - base
        if not 0 <= lo < hi <= len(official) or hi > len(candidate):
            raise ValueError('Protected program range is out of bounds')
        original, actual = official[lo:hi], candidate[lo:hi]
        if digest(original) != region['sha256']:
            raise ValueError('Protected baseline hash mismatch: ' + region['name'])
        expected = bytearray(original)
        declared_patch = None
        if permanent_ecdsa and start <= ECDSA_ADDRESS < end:
            off = ECDSA_ADDRESS - start
            if off + 2 > len(expected):
                raise ValueError('Protected range cuts through the declared ECDSA patch')
            expected[off:off + 2] = ECDSA_PATCHED
            declared_patch = dict(address=hex(ECDSA_ADDRESS), old=ECDSA_STOCK.hex(), new=ECDSA_PATCHED.hex())
        changed = [hex(start + i) for i, (a, b) in enumerate(zip(original, actual)) if a != b]
        checks.append(dict(name=region['name'], start=region['start'],
                           end_exclusive=region['end_exclusive'],
                           official_sha256=region['sha256'], expected_sha256=digest(expected),
                           actual_sha256=digest(actual), matches_official=actual == original,
                           declared_patch=declared_patch,
                           passed=actual == expected, changed_bytes=len(changed),
                           first_changed_addresses=changed[:16]))
    for rule in policy.get('forbidden_u16_values', []):
        addr = int(rule['address'], 16)
        off = addr - base
        bad = bytes.fromhex(rule['forbidden_hex'])
        ok = candidate[off:off + 2] != bad
        checks.append(dict(name=rule['name'], start=rule['address'],
                           end_exclusive=hex(addr + 2),
                           official_sha256='', expected_sha256='', actual_sha256=candidate[off:off + 2].hex(),
                           matches_official=candidate[off:off + 2] == official[off:off + 2],
                           declared_patch=None, passed=ok,
                           changed_bytes=0 if ok else 2,
                           first_changed_addresses=[] if ok else [hex(addr)]))
    return checks


def verify(candidate_path, official_path, tool, permanent_ecdsa=False):
    policy = json.loads(POLICY.read_text())
    official, candidate = official_path.read_bytes(), candidate_path.read_bytes()
    if digest(official) != OFFICIAL_SHA256 or OFFICIAL_SHA256 != policy['official_container_sha256']:
        raise ValueError('Official container is not the pinned V2.9 baseline')
    if len(candidate) != len(official):
        raise ValueError('Container size differs from the pinned layout')
    checks = []
    programs = {}
    with tempfile.TemporaryDirectory(prefix='s5-boot-integrity-') as tmp:
        for index in range(4):
            ref, rec = parse_entry(official, index), parse_entry(candidate, index)
            for field in ('index', 'name', 'table_off', 'offset', 'size', 'encoding', 'iv'):
                if ref[field] != rec[field]:
                    raise ValueError(f'Protected component layout changed: index {index}, {field}')
            if rec['encoding'] != 3 or rec['offset'] + rec['size'] > len(candidate):
                raise ValueError('Invalid protected component layout')
            decoded = {}
            for label, path, entry in [('official', official_path, ref), ('candidate', candidate_path, rec)]:
                dst = Path(tmp) / f'{label}-{index}.bin'
                run_aes5(tool, path, dst, entry['iv'], entry['offset'], entry['size'], False)
                data = dst.read_bytes()
                if digest(data) != entry['sha256']:
                    raise ValueError(f'{label} component hash mismatch: {entry["name"]}')
                decoded[label] = data
            if index == 3:
                programs = decoded
                continue
            pinned = policy['loader_components'][index]
            if (ref['name'], ref['size'], digest(decoded['official'])) != (
                    pinned['name'], pinned['size'], pinned['sha256']):
                raise ValueError('Loader does not match the pinned baseline')
            off, size, table = rec['offset'], rec['size'], rec['table_off']
            descriptor_equal = candidate[table:table + ENTRY_SIZE] == official[table:table + ENTRY_SIZE]
            ciphertext_equal = candidate[off:off + size] == official[off:off + size]
            plaintext_equal = decoded['candidate'] == decoded['official']
            checks.append(dict(name=ref['name'], size=size, expected_sha256=pinned['sha256'],
                               actual_sha256=digest(decoded['candidate']),
                               descriptor_equal=descriptor_equal, ciphertext_equal=ciphertext_equal,
                               passed=descriptor_equal and ciphertext_equal and plaintext_equal))
    regions = program_checks(programs['official'], programs['candidate'], policy, permanent_ecdsa)
    hard_locked_checks = []
    for hp in policy.get('hard_locked_partitions', []):
        idx = hp['index']
        ref, rec = parse_entry(official, idx), parse_entry(candidate, idx)
        desc_ok = candidate[rec['table_off']:rec['table_off'] + ENTRY_SIZE] == official[ref['table_off']:ref['table_off'] + ENTRY_SIZE]
        ciph_ok = candidate[rec['offset']:rec['offset'] + rec['size']] == official[ref['offset']:ref['offset'] + ref['size']]
        hard_locked_checks.append(dict(
            index=idx, name=hp['name'], lock=hp['lock'],
            descriptor_equal=desc_ok, ciphertext_equal=ciph_ok,
            passed=desc_ok and ciph_ok,
        ))
    magic_checks = []
    with tempfile.TemporaryDirectory(prefix='s5-magic-') as tmp:
        for mc in policy.get('partition_magic_checks', []):
            idx = mc['index']
            ref, rec = parse_entry(official, idx), parse_entry(candidate, idx)
            layout_ok = all(ref[f] == rec[f] for f in ('index', 'name', 'table_off', 'offset', 'size', 'encoding', 'iv'))
            if not layout_ok:
                magic_checks.append(dict(index=idx, name=mc['name'], passed=False, reason='layout_changed'))
                continue
            off = mc['offset']
            want = bytes.fromhex(mc['magic_hex'])
            if candidate[rec['offset']:rec['offset'] + rec['size']] == official[ref['offset']:ref['offset'] + ref['size']]:
                magic_checks.append(dict(index=idx, name=mc['name'], passed=True, source='stock_ciphertext'))
            else:
                dst = Path(tmp) / f'mc-{idx}.bin'
                run_aes5(tool, candidate_path, dst, rec['iv'], rec['offset'], rec['size'], False)
                plain = dst.read_bytes()
                magic_checks.append(dict(
                    index=idx, name=mc['name'],
                    passed=(plain[off:off + len(want)] == want),
                    source='decrypted_magic',
                ))
    passed = all(x['passed'] for x in checks + regions + hard_locked_checks + magic_checks)
    return dict(status='PASS' if passed else 'FAIL', policy_sha256=digest(POLICY.read_bytes()),
                validation_profile='permanent-ecdsa-exact-two-bytes' if permanent_ecdsa else 'stock',
                candidate=str(candidate_path), candidate_sha256=digest(candidate),
                official_sha256=digest(official), loaders=checks, program_regions=regions,
                hard_locked_partitions=hard_locked_checks, partition_magic_checks=magic_checks,
                limitations=policy['scope'])


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--candidate', type=Path, required=True)
    ap.add_argument('--official-bin', type=Path, default=DEFAULT_OFFICIAL_BIN)
    ap.add_argument('--aes-tool', type=Path, default=DEFAULT_TOOL)
    ap.add_argument('--report', type=Path, required=True)
    ap.add_argument('--permanent-ecdsa', action='store_true',
                    help='Require the authorized 21d0->23e0 signature branch; all other protected bytes stay stock')
    args = ap.parse_args()
    try:
        result = verify(args.candidate.resolve(), args.official_bin.resolve(), args.aes_tool.resolve(), args.permanent_ecdsa)
    except (ValueError, RuntimeError, OSError, KeyError, IndexError) as exc:
        result = dict(status='FAIL', error=str(exc), candidate=str(args.candidate))
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')
    print('Boot integrity:', result['status'])
    for item in result.get('loaders', []) + result.get('program_regions', []):
        label = 'PASS_DECLARED_PATCH' if item.get('declared_patch') else 'PASS'
        print((label if item['passed'] else 'FAIL'), item['name'], item['actual_sha256'])
    if result['status'] != 'PASS':
        if 'error' in result:
            print(result['error'])
        raise SystemExit(1)
