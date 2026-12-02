# Build 73 Real-Hardware Verification Report (`liuqin`)

- **Device**: Xiaomi Pad 6 Pro (`liuqin`, Qualcomm SM8475, 12GB LPDDR5 + 512GB UFS 3.1, Tianma NT36532 panel `pid=0x5974`)
- **OS Profile**: `ipados-27.0.1-24A446` (`arm64e`, `xnu-12377.121.6`)
- **Source Commit**: `9ac08a50a0b3f953d1938344d9f751cc77947046`
- **CI Run**: [macOS iPadOS 27 Build (liuqin) #73](https://github.com/menglilongxia/UniXNU-liuqin-ipados27/actions/runs/46781317288)
- **Captured SHLOG**: `liuqin-b73-00000008ea16a815` (uptime 308s, 155 slots, 0 write errors, SHA-256 `b2864809479b45e007b1c88097c1dd5a26ad0c6a6602c41064414fc833f7955b`)

## Verified Hardware Telemetry (Slot 154, `t=308s`)

- **Boot & IOKit**: `[iokit] 50 s IOKit busy 0:` — `SoftwareAES` (`IOAESAccelerator`) unblocked `AppleImage4` on `/defaults`, eliminating the 240-second IOKit quiet timeout.
- **CPU & Scheduler**: `[hw] smp=7`, `[cpu] d0:e1 c1228 d1:e1 c2745 d2:e1 c2995 v20@3187 L3:e1 v15@1804`, `ipi=1973794/1972524`, `armcpu-edge=1` active.
- **GPU & Metal**: `[gpu] st=9 rc=0 mhz=900 gmu=0x40000007/0x20010000 mtl=5/0x0/1`, `[metal] pub=38/33 ... e:0x0/s:0`.
- **Display & Backlight**: `[display] st=10 ok=4481 rej=0/0 gpu=4475/0 cpu=5/0` (`dpu-scanout=0`, zero page-switch/Today-View flicker), `[hw] bl=4/1009/req=43/wr=2047/err=0`.
- **Touch & Buttons**: `[touch] ver=0x19 pid=0x5974 abs=18000x28800 bit16=1` (`touch-fw=1`, Tianma dual-cascade full-screen accurate multi-touch), `[hw] btn=3/407/434/0`.
- **Storage**: 440 GiB persistent APFS Data volume on 512 GB UFS LUN 0 (`data-persist=2`), 0 errors.
- **Wi-Fi (QCA6490 `ath11k`)**: `[wifi] st=10 rc=0 pci=0x110317cb/0x10817cb msi=43412 fw=4 ath=6/0 sta=6 ch=102 bss=48`, `en0 address 192.168.6.204`, `packets in 19739 out 14292`, `input stalls 0`, `rx no buffer 0`, `tx refused 0`, `largest batch 3`.
- **Audio (4×CS35L41 + ADSP AudioReach)**: `[audio] st=60 dsp=0 ans=1832 tx=1812/1812 amps=0xf/lock=0xf/err=0x0`, `[audio-hal] loads=1 writes=1139 frames=392960`.
- **Power & USB**: `[io] usb=12/id=0x33313130/smmu=0x480002/pwr=1 adsp=13/err=0/fw=23300 bat=4/46%/mv=3715/ma=-2680`.

## Standalone `boot_a` Flash Verification

- Stock `boot_a` (`/dev/sde14`, 192 MiB) backed up read-only with verified SHA-256 `0b8ea119c8ea3e81b5f4116cc991230e3d9d8afc7945222aa1adc882588806d4`.
- Repacked Build 73 daily-driver image (`log=0`, 160 MiB FAT32 payload, total 161.00 MiB, SHA-256 `a7dca44611547ce4cea3dbe24d87f1b29a874bbbaa57c4f101cd67285d836d04`) flashed to `boot_a` via `fastboot flash boot_a` and confirmed standalone PC-free boot into iPadOS 27.0.1.
