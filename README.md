# UniXNU-liuqin (Xiaomi Pad 6 Pro)

Official **UniXNU Format 2** device repository for **Xiaomi Pad 6 Pro** (`liuqin`, Qualcomm SM8475 / Snapdragon 8+ Gen 1, 12GB + 512GB) running **standalone iPadOS 27.0.1 (`24A446`, `arm64e`, `xnu-12377.121.6`)**.

For full hardware inputs, technical findings, and device-verified evidence, see the authoritative porting record in [porting.toml](porting.toml) and [reports/build73-daily-driver.md](reports/build73-daily-driver.md).

## Hardware Status (`ipados-27.0.1-24A446`)

| Subsystem | Status | Notes |
| --- | --- | --- |
| **UEFI & Standalone Boot** | Verified | `uefi-sheng` (`WaipioPkg`) + `SimpleFbDxe`, Android v4 `boot.img` (161 MiB, fits 192 MiB `boot_a`), works on HyperOS without vendor DXE blobs |
| **CPU & Scheduler** | Verified | 8-core SMP (`smp=7`), 1.92 GHz E / 2.75 GHz Gold / 3.19 GHz Prime / 1.80 GHz L3, Edge cross-cluster scheduler (`armcpu-edge=1`) |
| **Memory** | Verified | 6 GiB owned XNU window on 12 GB LPDDR5 |
| **Storage (UFS 3.1)** | Verified | `ShengUfs` LUN 0, verified OS/SystemOS/App Cryptex + **440 GiB persistent APFS Data** (`data-persist=2`) |
| **Display & Backlight** | Verified | 1800×2880 flicker-free GPU presentation (`dpu-scanout=0`, `fb-gpu=1`) + KTZ8866 brightness slider (`BacklightMode.dylib`) |
| **GPU (Adreno 730)** | Verified | GMU 730.1 + ZAP + Turnip/Metal @ 900 MHz (`gpu-power=9`, `gpu-metal=1`) |
| **Fast Boot (`SoftwareAES`)** | Verified | 24A446 `IOAESAccelerator` unblocks `AppleImage4` on `/defaults` (`IOKit busy 0` at 50 s, eliminates 240 s boot stall) |
| **Touch & Buttons** | Verified | Novatek NT36532 dual-cascade 16-bit full-screen multi-touch (`touch-fw=0` CSOT / `touch-fw=1` Tianma) + PMIC power/volume buttons |
| **Wi-Fi (QCA6490)** | Verified | PCIe0 + MHI + `ath11k`, 2.4/5 GHz scan, WPA2, DHCP IPv4 (`rx_flush` + `kEvScanDone`), 0 drops |
| **Audio (Quad Speakers)** | Verified | 4×CS35L41 + ADSP AudioReach + `ShengAudio.driver` HAL + Volume HUD |
| **Battery & USB OTG** | Verified | ADSP PMIC GLINK battery telemetry + charging state + DWC3 USB OTG |
| **Bluetooth / Sleep / IMU** | Planned / Unsupported | QCA6490 UART BT & `platform-sleep=1` planned; no ADSP SSC gyroscope driver (use AssistiveTouch Rotate) |

## Panel Vendor Note (`touch-fw`)

Xiaomi Pad 6 Pro ships with two NT36532 dual-chip cascade LCD panels:
- **Tianma (天马, `pid=0x5974`)**: `touch-fw=1` (default in `board.toml`)
- **CSOT (华星, `pid=0x5973`)**: `touch-fw=0`

Using the wrong vendor firmware causes left/right half-screen touch inversion; simply switch `touch-fw=0` or `touch-fw=1` in `board.toml`.

## Building (`macos-26` GitHub Actions)

1. Fork or clone this repository and add the repository secret `UNIXNU_UNIQUE_CHIP_ID` (8 hex digits).
2. Adjust `[userdata]` (`last_lba`) and `data_gib` in `board.toml` if your tablet is the 128 GB or 256 GB SKU (default is 512 GB, `data_gib = 440`).
3. Trigger `.github/workflows/macos-build.yml` (`workflow_dispatch`) and download the `liuqin-ipados27-bootimg` artifact.

## Safe Testing & Standalone Installation

1. **Test non-destructively in RAM first** (never overwrites any partition):
   ```bash
   fastboot --set-active=a
   fastboot boot boot.img
   ```
2. **Initialize the persistent APFS Data volume once**: pass `data-reset=1` on the first boot (or use the UEFI menu reset option), then boot normally with `data-persist=2`.
3. **Standalone PC-free installation (optional)**: back up your stock `boot_a` partition first, verify its SHA-256, and then flash:
   ```bash
   fastboot --set-active=a
   fastboot flash boot_a boot.img
   fastboot reboot
   ```
   To restore stock HyperOS at any time, flash your backed-up stock `boot_a.img` back to `boot_a`.

## References

- [UniXNU Documentation](https://unixnu.com/)
- [Device Porting Record (`porting.toml`)](porting.toml)
- [Build 73 Verification Report](reports/build73-daily-driver.md)
