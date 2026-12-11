# iPadOS 17.7.11 (21H461) on Xiaomi Pad 6 Pro - branch status

> Based on [menglilongxia/UniXNU-liuqin-ipados27](https://github.com/menglilongxia/UniXNU-liuqin-ipados27) (build 91 baseline) and [UniXNU-sheng](https://github.com/UniXNU/UniXNU-sheng).


Branch `ipados17` of this repository targets **iPadOS 17.7.11 (21H461, `xnu-11215`)**
on the Xiaomi Pad 6 Pro (`liuqin`, SM8475, 12 GB LPDDR5 + 256 GB UFS 3.1, CSOT panel).

The 27 line lives on the [ipados27](https://github.com/Shadowjavis/UniXNU-liuqin/tree/ipados27) branch; this branch is iPadOS 17 only.

## What works (hardware-verified on this unit, 2026-12-12)

| Subsystem | Status | Evidence |
| --- | --- | --- |
| UEFI + BootShim + DarwinBoot | Verified | `ANDROID!` v4 `boot.img`, single DTB, `fastboot boot` only (no flash) |
| XNU boot (21H461 kernel) | Verified | BootLog `uptime=310s`, `state=2`, `rounds=155`; GPU `st=9`, `metal pub=4/1` |
| Root volume mount | Verified | `Got boot device = ... DawnUpdate21H461 ... OS@1`, `mount-complete` |
| Persistent Data (210 GiB) | Verified | `disk1s1 mounting volume Data` / `mount-complete`; `dev_init block count 55050240` (210 GiB) |
| Userland launch | Verified | `launchd` → `Early boot complete` (40.9 s) → `SpringBoard[27]` (42 s) → `backboardd` Metal (`opens=4`) |
| Touch (CSOT, `pid=0x5973`) | Verified | `touch=4/6088`, `touch-reports=1351`, 16-bit full-screen reports |
| Wi-Fi (QCA6490) | Verified | `[wifi] st=10 ... bss=33`, `ath11k` scanning |
| Audio (4× CS35L41 + WCD938x) | Verified | `[audio] st=60`, `amps=0xf` |
| Data volume initialization | Verified | one `data-reset=1` boot: `data-persist=2` + 210 GiB seed store, then normal boot keeps it (`resumed`, no reset) |

## What does not work yet — the UI never presents

The system boots, the Data volume is mounted and writable, every daemon starts, the
GPU/Metal stack is up — but the screen keeps showing the boot diagnostics page
and **no UI ever appears**.

BootLog rows (310 s boot, GPU healthy):

```
[display] st=10 ok=0 rej=0/0 gpu_fb=0/0x0 copy=0 ... gpu=0/0 cpu=0/0
[dpu]     flips=0 fb=0
SWAP calls=0 accepted=0 reason=0 COPY calls=0 ...
CLIENT calls=5 pid=90 type=0 status=00000000 class=IOMobileFramebufferUserClient
```

- The UI (pid 90, `IOMobileFramebufferUserClient`) **opens the framebuffer 5 times
  successfully (`status=0`) but never submits a swap** (`SWAP calls=0`).
- `native_legacy_stage=10`, `native_legacy_pm_stage=4` — the offline legacy display
  probe finished its own lifecycle, but it is an **offline instrument**
  (`Bounded offline original lifecycle instrument; no desktop claim.` in
  `package/LegacyDisplayProbe.cpp`), not a desktop display path.
- Consequences: `boot_progress_display_owned` stays 0, so the diagnostic banner
  keeps painting the GOP framebuffer and `display ok=0`.

### Dead ends explored

| Attempt | Result |
| --- | --- |
| Remove `boot-progress=2` (nobanner build) | **UEFI menu never appears**, stuck on green/blue/magenta bars; the rebuilt UEFI FD differs from the working one by 922 KB, and `boot_progress_bind` is the 17-kernel's framebuffer/console bind — removing it breaks early boot |
| `boot-progress=0` (same-length patch of the working `boot.img`) | Same bars stuck; confirms `boot-progress` must be 1 or 2 |
| `boot-progress=1` (armed) | Banner is still drawn (title `UniXNU boot diagnostics ...`), UI starvation unchanged |
| `banner=0` | Only disables touch_overlay/crash_banner; `draw()` has no banner switch |
| `boot-diag-resume=<n>` | Needs `boot_progress_display_owned` first, which never happens because UI never swaps |
| Data volume suspicion | Ruled out: `nobanner` dies in UEFI (BootLog never updates), kernel never starts, Data is never touched |
| 16 GB/12 GB UEFI memory-map (community `uefi-sheng#10`) | Present (12 GiB unit boots, ~6.4 GiB usable) — not the UI blocker |
| Author's own 17 build (`47645415127`) | Same limitation; his last 17 commit is "log Metal marks, GPU fence progress, and Submit/Wait" — he is still debugging this path |

## Panel Vendor Note (`touch-fw`)

Xiaomi Pad 6 Pro ships with two NT36532 dual-chip cascade LCD panels:

- **Tianma (天马, `pid=0x5974`)**: `touch-fw=1`
- **CSOT (华星, `pid=0x5973`)**: `touch-fw=0` (this branch's `board.toml` uses `0` for the CSOT unit)

Using the wrong vendor firmware causes left/right half-screen touch inversion; simply switch `touch-fw=0` or `touch-fw=1` in `board.toml` (the boot image must be rebuilt).

## Boot arguments that matter on this unit

```
-v debug=0x14e kt_fixed_zones=120 -no_slto_panic ml-timeout-lock-panic-scale=40
offline-legacy-register=1 offline-legacy-gop=1 offline-legacy-unit-scale=2
offline-legacy-pm=1 offline-legacy-validate=1 offline-legacy-transfer=1
offline-legacy-cpu-present=1 offline-legacy-phase=4
offline-mobile-graphics-client=1 offline-mobile-graphics-load=1 offline-apfs-load=1
boot-progress=2 -apfs_shared_datavolume offline-key-events=1 native-ufs-root=1
pmgr=2 aks=1 offline-hid-input=1 offline-hid-home=1 touch=4 touch-hid=1 touch-fw=0
buttons=1 backlight=1 cpufreq=4 cpufreq-l3=1 smp=1 dpu-scanout=0 gpu-power=9
gpu-metal=1 gpu-dcvs=1 gpu-dcvs-min=5 gpu-dcvs-boost-ms=1200 thermal=1
thermal-level=1 fb-gpu=1 banner=0 gpu-addon=1 log=1 build-tag=liuqin-ios17
adsp=2 battery=1 audio=5 wifi=1 board-clock=3 vsync=120 vsync-fixed=1
armcpu-self-ipi=1 armcpu-edge=1 data-persist=2 sheng-data-persist=2 staged-apps=1
disable-watchdogd=1 lite=1
```

- `data_gib = 210` in `board.toml` (the store window must be ≤ partition − 1 GiB reserve
  ≈ 224.8 GiB on the 225.09 GiB userdata; larger values are refused with `size`).
- `touch-fw=0` for the CSOT panel (`pid=0x5973`); `1` is Tianma (`pid=0x5974`).
- The Data store is initialized once with `data-reset=1`; afterwards boot normally
  (never keep `data-reset=1` in the image or every boot wipes it).
- **Only `fastboot boot`** has been used — nothing was flashed except `boot_a` and a
  full `userdata` image in this session.

## Images

| File | Purpose |
| --- | --- |
| `boot17-near-perfect-data210.img` | normal boot (Data preserved, 210 GiB store, `boot-progress=2`); boots to userland/SpringBoard in 42 s, UI still absent |
| `boot17-init-datareset.img` | one-shot Data initialization boot (`data-reset=1`); flash with a fresh `userdata` to create the 210 GiB store, then return to the normal image |
| `userdata-17-v1.img.part01..05` | SHNGROOT userdata image (8.74 GiB, OS + SystemOS) split into 5 x 1.9 GiB parts because of the 2 GiB release-asset limit. Reassemble: `cat userdata-17-v1.img.part* > userdata-17-v1.img`, then `fastboot flash userdata userdata-17-v1.img` (needed only for the Data-init pass). |

Both are `fastboot boot` images (RAM only). `boot_a` is flashed only when asked.

## Next step

Either the legacy display backend must implement the desktop swap lifecycle
(UI must reach `IOMobileFramebufferLegacy::kickSwapQueue`/`completeCurrentSwap`),
or this branch waits for the author to finish the Metal/swap bring-up he is
still logging. The 27 branch (build 73) remains the daily-driver candidate.
