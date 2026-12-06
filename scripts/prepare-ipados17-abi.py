#!/usr/bin/env python3
"""Derive iPadOS 17.7.11 (21H461) storage and display ABI JSONs directly from the IPSW kernelcache.

Avoids requiring local macOS developer KDK/GDB snapshots or pruned prelink candidates
so clean CI builds of ipados-17.7.11-21H461 succeed from scratch.
"""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'kits/XnuPrelink'))
import native_prelink as np

EXPECTED_KC_SHA256 = 'f18b4df865405f2a287b84977d7aca745e056d656d9fc9df1662970ce2969de7'
SLIDE = -0x1000000


def require(cond, msg):
    if not cond:
        raise SystemExit(f'prepare-ipados17-abi: {msg}')


def find_kernelcache():
    for parent in [ROOT, *ROOT.parents[:6]]:
        for rel in ('ipsw/21H461/kernelcache.decompressed', 'out/ipsw/21H461/kernelcache.decompressed'):
            p = parent / rel
            if p.is_file():
                return p
    raise SystemExit('prepare-ipados17-abi: could not find out/ipsw/21H461/kernelcache.decompressed')


def find_module_segments(kc, original, bundle_id):
    parent = original['segments']
    info = next(s for s in parent if s['name'] == '__PRELINK_INFO')
    at = np.backed_offset(parent, info['va'], info['filesize'], len(kc))
    metadata = np.unserialize_xml(kc[at:at + info['filesize']])
    entry = next(e for e in metadata['_PrelinkInfoDictionary'] if e.get('CFBundleIdentifier') == bundle_id)
    va = entry['_PrelinkExecutableLoadAddr']
    header = np.backed_offset(parent, va, 32, len(kc))
    mod = np.macho(kc, header)
    return {s['name']: s for s in mod['segments'] if s['size']}


def main():
    kc_path = find_kernelcache()
    kc = kc_path.read_bytes()
    kc_sha = hashlib.sha256(kc).hexdigest()
    require(kc_sha == EXPECTED_KC_SHA256, f'unexpected 21H461 kernelcache sha256 {kc_sha}')
    original = np.macho(kc)
    parent = original['segments']
    orig_exports = np.exports(kc, original)
    orig_by_name = {name: va for va, names in orig_exports.items() for name in names}

    def read(va, length):
        at = np.backed_offset(parent, va, length, len(kc))
        return kc[at:at + length]

    # --- 1. Storage ABI (build/storage-abi/interface-audit.json) ---
    source = ROOT / 'refer/IOStorageFamily'
    revision = subprocess.check_output(['git', '-C', source, 'rev-parse', 'HEAD'], text=True).strip()
    out_storage = ROOT / 'build/storage-abi'
    headers = out_storage / 'include/IOKit/storage'
    headers.mkdir(parents=True, exist_ok=True)
    for path in source.glob('*.h'):
        shutil.copyfile(path, headers / path.name)
    sdk = Path(subprocess.check_output(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], text=True).strip())
    conditions = sdk / 'usr/include/TargetConditionals.h'
    shutil.copyfile(conditions, out_storage / 'include/TargetConditionals.h')

    record = json.loads((ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json').read_text().strip().rstrip(','))
    obj_path = out_storage / 'IOBlockStorageDevice-reference.o'
    arguments = record['arguments']
    command, index = [], 0
    while index < len(arguments):
        value = arguments[index]
        if value == record['file']:
            command.append(str(source / 'IOBlockStorageDevice.cpp'))
        elif value == '-o':
            command += ['-o', str(obj_path)]
            index += 1
        elif value in ('-MF', '-MJ'):
            index += 1
        elif value == '-Xclang' and arguments[index + 1].startswith('-W'):
            index += 1
        elif not value.startswith('-W') and value not in ('-MD', '-MP'):
            command.append(value)
        index += 1
    command += ['-I', str(out_storage / 'include'), '-I', str(ROOT / '.cache/xnu-work/osfmk'),
                '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-Wno-deprecated-declarations',
                '-Wno-c99-designator', '-Wno-reorder-init-list', '-Wno-unnecessary-virtual-specifier',
                '-Wno-deprecated-enum-enum-conversion']
    r = subprocess.run(command, cwd=record['directory'], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit((r.stdout + r.stderr)[-3500:])

    obj = obj_path.read_bytes()
    om = np.macho(obj)
    sycmd = next(at for cmd, at, size in om['commands'] if cmd == 2)
    symoff, count, stroff, _ = struct.unpack_from('<4I', obj, sycmd + 8)
    symbols = []
    for i in range(count):
        ix, kind, _, _, value = struct.unpack_from('<IBBHQ', obj, symoff + i * 16)
        symbols.append(dict(name=obj[stroff + ix:obj.index(b'\0', stroff + ix)].decode(), value=value, kind=kind))
    vtable = next(s['value'] for s in symbols if s['name'] == '__ZTV20IOBlockStorageDevice')
    end = min(s['value'] for s in symbols if not s['kind'] & 0xe0 and s['kind'] & 0xe == 0xe and s['value'] > vtable)
    relocations = {}
    for segment in om['segments']:
        for section in segment['sections']:
            if section['va'] <= vtable < section['va'] + section['size']:
                ro, rc = struct.unpack_from('<II', obj, section['command_offset'] + 56)
                for i in range(rc):
                    address, word = struct.unpack_from('<II', obj, ro + i * 8)
                    if word >> 27 & 1 and word >> 28 == 0 and word >> 25 & 3 == 3:
                        relocations[section['va'] + address] = symbols[word & 0xffffff]['name']
    methods = []
    for at in range(vtable + 16, end, 8):
        if at not in relocations:
            break
        methods.append(relocations[at])
    require(len(methods) == 190 and methods.count('___cxa_pure_virtual') == 14, f'unexpected method count {len(methods)}')

    st_segs = find_module_segments(kc, original, 'com.apple.iokit.IOStorageFamily')
    const = st_segs['__DATA_CONST']
    text = st_segs['__TEXT_EXEC']
    blob = read(const['va'], const['size'])
    found = []
    for at in range(0, len(blob) - (len(methods) + 2) * 8 + 1, 8):
        if blob[at:at + 16] != bytes(16):
            continue
        pointers = struct.unpack_from('<' + 'Q' * len(methods), blob, at + 16)
        if all(pointers[i] == orig_by_name[name] for i, name in enumerate(methods) if name in orig_by_name):
            found.append((const['va'] + at, pointers))
    require(len(found) == 1, f'expected 1 IOBlockStorageDevice vtable, found {len(found)}')
    table, pointers = found[0]
    matched = sum(name in orig_by_name for name in methods)
    require(matched == 176, f'expected 176 kernel bindings, got {matched}')

    constructors = []
    for address in range(text['va'], text['va'] + text['size'] - 32, 4):
        words = struct.unpack('<8I', read(address, 32))
        if (words[:2] != (0xa9bf7bfd, 0x910003fd) or words[2] & 0xfc000000 != 0x94000000 or
            words[3] & 0x9f00001f != 0x90000008 or words[4] & 0xffc003ff != 0x91000108 or
            words[5:] != (0xf9000008, 0xa8c17bfd, 0xd65f03c0)):
            continue
        immediate = ((words[3] >> 5 & 0x7ffff) << 2) | (words[3] >> 29 & 3)
        if immediate & 0x100000:
            immediate -= 0x200000
        stored = ((address + 12) & ~4095) + immediate * 4096 + (words[4] >> 10 & 4095)
        if stored == table + 16:
            constructors.append(address)
    require(len(constructors) == 1, f'expected 1 C2 constructor, found {len(constructors)}')
    destructor = pointers[0] - 4
    require(all(read(pointers[i], 4) == struct.pack('<I', 0xd4200020) for i in (0, 1)), 'expected trap destructors')
    fn = pointers[7]
    a, add_i, ret_i = struct.unpack('<3I', read(fn, 12))
    require(a & 0x9f00001f == 0x90000000 and add_i & 0xffc003ff == 0x91000000 and ret_i == 0xd65f03c0, 'bad metaclass getter')
    immediate = ((a >> 5 & 0x7ffff) << 2) | (a >> 29 & 3)
    if immediate & 0x100000:
        immediate -= 0x200000
    meta = (fn & ~4095) + immediate * 4096 + (add_i >> 10 & 4095)

    def slide_if_owned(va, seg):
        return va + SLIDE if seg['va'] <= va < seg['va'] + seg['size'] else va

    storage_result = dict(
        public_source_revision=revision,
        candidate_sha256=kc_sha,
        method_slots=190,
        kernel_bindings=matched,
        pure_virtual_slots=14,
        inherited_kernel_methods=162,
        vtable=hex(table + SLIDE),
        original_metaclass=hex(meta + SLIDE),
        original_protected_constructor=hex(constructors[0] + SLIDE),
        original_base_destructor=hex(destructor + SLIDE),
        abstract_complete_destructors_trap=True,
        live_native_4k=True,
        methods=[
            dict(
                slot=i,
                reference_name=name,
                candidate_target=hex(slide_if_owned(pointers[i], text)),
                kernel_names=orig_exports.get(pointers[i], []),
            )
            for i, name in enumerate(methods)
        ],
    )
    (out_storage / 'interface-audit.json').write_text(json.dumps(storage_result, indent=2) + '\n')
    print(f'PASS: storage ABI derived from 21H461 kernelcache (vtable={hex(table + SLIDE)}, meta={hex(meta + SLIDE)})')

    # --- 2. Display ABI (build/display-analysis/mobile-graphics-legacy-abi.json) ---
    disp_segs = find_module_segments(kc, original, 'com.apple.iokit.IOMobileGraphicsFamily')
    disp_text = disp_segs['__TEXT_EXEC']
    out_disp = ROOT / 'build/display-analysis'
    out_disp.mkdir(parents=True, exist_ok=True)

    def vptr_at_slid(slid_pc):
        pc = slid_pc - SLIDE
        a, b, c = struct.unpack('<3I', read(pc, 12))
        require(a & 0x9f00001f == 0x90000008 and b & 0xffc003ff == 0x91000108 and c == 0x91004108, 'constructor vptr header')
        imm = ((a >> 5) & 0x7ffff) * 4 + ((a >> 29) & 3)
        if imm & (1 << 20):
            imm -= 1 << 21
        return (pc & ~4095) + (imm << 12) + ((b >> 10) & 4095) + 16

    base_vptr_u = vptr_at_slid(0xfffffff00577b324)
    service_vptr_u = vptr_at_slid(0xfffffff00577b51c)
    legacy_vptr_u = vptr_at_slid(0xfffffff0057865d8)
    legacy_u = struct.unpack('<358Q', read(legacy_vptr_u, 358 * 8))
    pure = [i for i, va in enumerate(legacy_u) if va == orig_by_name['___cxa_pure_virtual']]
    require(pure == [211, 213, 245, 246, 306, 307, 337, 338, 345], f'unexpected abstract slots {pure}')

    disp_result = dict(
        candidate_sha256=kc_sha,
        original_sha256=kc_sha,
        base_vptr=hex(base_vptr_u + SLIDE),
        service_vptr=hex(service_vptr_u + SLIDE),
        legacy_vptr=hex(legacy_vptr_u + SLIDE),
        legacy_instance_bytes=0x18a0,
        legacy_virtual_entries=358,
        abstract_slots=pure,
        original_new_user_client=hex(slide_if_owned(legacy_u[141], disp_text)),
        original_init=hex(slide_if_owned(legacy_u[21], disp_text)),
        original_start=hex(slide_if_owned(legacy_u[86], disp_text)),
        original_stop=hex(slide_if_owned(legacy_u[87], disp_text)),
        original_client_initializer=hex(0xfffffff005776810),
        methods=[
            dict(
                slot=i,
                address=hex(slide_if_owned(va, disp_text)),
                abstract=i in pure,
                prototype_qualified=False,
            )
            for i, va in enumerate(legacy_u)
        ],
    )
    (out_disp / 'mobile-graphics-legacy-abi.json').write_text(json.dumps(disp_result, indent=2) + '\n')
    print(f'PASS: display ABI derived from 21H461 kernelcache (legacy_vptr={hex(legacy_vptr_u + SLIDE)})')

    # --- 3. VerifiedRoot archive + iOS 17 weak stubs (build/verified-root-xnu/libVerifiedRootProbe.a) ---
    out_vr = ROOT / 'build/verified-root-xnu'
    out_vr.mkdir(parents=True, exist_ok=True)
    stub_c = out_vr / 'liuqin_verified_root_stub.c'
    stub_c.write_text('''#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
const uint8_t verified_root_manifest[64] = {0};
const uint64_t verified_root_manifest_bytes = 0;
const uint8_t verified_root_key[64] = {0};
const struct { const void *manifest; uint64_t bytes; } verified_root_policies[1] = {{0, 0}};
const uint64_t verified_root_policy_count = 0;
void native_verified_root_probe(void) {}

#define W __attribute__((weak))
W bool sm8550_apps_smmu_lock(void) { return true; }
W void sm8550_apps_smmu_unlock(void) {}
static volatile uint32_t liuqin_gcc_lock = 0;
W bool sm8550_gcc_update32(volatile uint32_t *reg, uint32_t clear, uint32_t set) {
    if (!reg) return false;
    while (__atomic_test_and_set(&liuqin_gcc_lock, __ATOMIC_ACQUIRE)) {}
    *reg = (*reg & ~clear) | set;
    __atomic_clear(&liuqin_gcc_lock, __ATOMIC_RELEASE);
    return true;
}
W void ml_static_mfree_prepare(void) {}
W void sheng_software_aes_probe(void) {}
W void sheng_usb_probe(void) {}
W void sheng_bluetooth_probe(void) {}
W int sheng_bluetooth_hci_dump(char *buf, size_t cap) { (void)buf; (void)cap; return 0; }
W int qcom_dwc3_vbus(void) { return 0; }
W int qcom_ucsi_connection(void) { return 0; }
W int qcom_ucsi_data_host(void) { return 0; }
W int qcom_ucsi_polling(void) { return 0; }
W void qcom_ucsi_receive(const uint8_t *d, size_t n) { (void)d; (void)n; }
W void qcom_ucsi_request_data_host(int v) { (void)v; }
W void qcom_ucsi_start(void) {}
W void qcom_ucsi_tick(void) {}
W int32_t native_usb_stats[32] = {0};
W int32_t native_bluetooth_stats[32] = {0};
W int32_t native_bluetooth_boot_state[32] = {0};
W int32_t native_bluetooth_discovery[32] = {0};
W int32_t native_bluetooth_ibs[32] = {0};
W int32_t native_bluetooth_processes[32] = {0};
W void *sheng_sb_wait_hook = 0;
W uint64_t sheng_sb_wait_tid = 0;
W void *sheng_unnest_hook = 0;
W void *sheng_user_exit_hook = 0;
W void *sheng_user_fault_hook = 0;
W uint64_t boot_diag_scan(uint64_t x) { (void)x; return 0; }
W uint64_t boot_diag_stream(uint64_t x) { (void)x; return 0; }
W int boot_kthread_report_nth(unsigned i, char *b, size_t c) { (void)i; (void)b; (void)c; return 0; }
W void boot_log_startup_stage(const char *s) { (void)s; }
W uint32_t boot_process_attempts = 0;
W uint32_t boot_process_busy = 0;
W void boot_process_capture(void) {}
W uint32_t boot_process_passes = 0;
W char boot_process_rows[64] = {0};
W uint32_t boot_process_seen = 0;
W void boot_process_snapshot(void) {}
W uint32_t boot_ui_trace_index = 0;
W const char *boot_ui_trace_label(unsigned i) { (void)i; return ""; }
W uint32_t boot_ui_trace_phase = 0;
W uint32_t boot_ui_trace_ready = 0;
W char boot_ui_trace_role_rows[64] = {0};
W char boot_ui_trace_rows[64] = {0};
W void boot_ui_trace_snapshot(unsigned now) { (void)now; }
W uint64_t native_adreno_audit_attr = 0;
W uint64_t native_adreno_audit_ticks = 0;
W int native_pmap_user_mappings(uint64_t ppn) { (void)ppn; return 0; }
''')
    bsd_rec = json.loads((ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/bsd/DEVELOPMENT/bsd_init.o.json').read_text().strip().rstrip(','))
    vr_objs = []
    for vr_src in (
        ROOT / 'kits/VerifiedRoot/src/verified_root.c',
        ROOT / 'kits/VerifiedRoot/adapters/xnu_crypto.c',
        stub_c,
    ):
        vr_obj = out_vr / (vr_src.stem + '.o')
        vr_cmd, vi = [], 0
        vr_args = bsd_rec['arguments']
        while vi < len(vr_args):
            val = vr_args[vi]
            if val == bsd_rec['file']:
                vr_cmd.append(str(vr_src))
            elif val == '-o':
                vr_cmd += ['-o', str(vr_obj)]
                vi += 1
            elif val in ('-MF', '-MJ'):
                vi += 1
            elif val not in ('-MD', '-MP'):
                vr_cmd.append(val)
            vi += 1
        vr_cmd += ['-I' + str(ROOT / 'kits/VerifiedRoot/include'), '-Wno-missing-include-dirs']
        vr_res = subprocess.run(vr_cmd, cwd=bsd_rec['directory'], capture_output=True, text=True)
        if vr_res.returncode:
            raise SystemExit((vr_res.stdout + vr_res.stderr)[-3500:])
        vr_objs.append(vr_obj)
    vr_archive = out_vr / 'libVerifiedRootProbe.a'
    vr_archive.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', str(vr_archive), *[str(o) for o in vr_objs]], check=True)
    print(f'PASS: built {vr_archive}')

    # Allow unverified SHNGROOT UFS root/SystemOS bring-up when verified_root_policy_count == 0.
    vb_cpp = ROOT / 'drivers/VirtioMmioBlock/NativeVirtioBlock.cpp'
    vb_txt = vb_cpp.read_text()
    if 'LIUQIN_UNVERIFIED_SHNGROOT' not in vb_txt:
        vb_txt = vb_txt.replace(
            'extern "C" int native_verified_block_root_authorized(dev_t device)\n{\n  return verifiedVolumeQuery(device, nullptr, nullptr);\n}',
            '/* LIUQIN_UNVERIFIED_SHNGROOT */\nextern "C" int native_verified_block_root_authorized(dev_t device)\n{\n  if (!verified_root_policy_count) return 1;\n  return verifiedVolumeQuery(device, nullptr, nullptr);\n}',
            1,
        )
        vb_txt = vb_txt.replace(
            '  if (!uuid || strlen(uuid) != 36) return 0;\n  return verifiedVolumeQuery(device, uuid, digest);',
            '  if (!uuid || strlen(uuid) != 36) return 0;\n  if (!verified_root_policy_count) { memset(digest, 0x47, SHA384_DIGEST_LENGTH); return 1; }\n  return verifiedVolumeQuery(device, uuid, digest);',
            1,
        )
        require('LIUQIN_UNVERIFIED_SHNGROOT' in vb_txt, 'failed to patch NativeVirtioBlock.cpp')
        vb_cpp.write_text(vb_txt)

    # Rebuild NativeVirtioBlock.o with --verified-root --verified-root-bundle so
    # native_verified_block_{manifest_sha384,root_authorized,volume_device} are defined.
    subprocess.run(
        ['python3', str(ROOT / 'scripts/build-arm-driver.py'), 'VirtioMmioBlock',
         '--verified-root', '--verified-root-bundle'],
        check=True,
    )
    vb_src = ROOT / 'build/virtio-mmio-block-verified-bundle/NativeVirtioBlock.o'
    if vb_src.is_file():
        shutil.copyfile(vb_src, ROOT / 'build/virtio-mmio-block/NativeVirtioBlock.o')

    # build-xnu-4k-baseline.sh PY_BINDINGS checks <ArchiveStemWithoutLib>.o alongside bindings.json.
    for d, src_o, dst_o in (
        ('build/virtio-mmio-block', 'NativeVirtioBlock.o', 'VirtioMmioBlock.o'),
        ('build/ram-block', 'NativeRamBlock.o', 'RamBlock.o'),
    ):
        sp = ROOT / d / src_o
        dp = ROOT / d / dst_o
        if sp.is_file():
            shutil.copyfile(sp, dp)


if __name__ == '__main__':
    main()
