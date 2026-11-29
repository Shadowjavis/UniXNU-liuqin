# Build 39: 6 GiB desktop and amplifier identification

On 2026-11-29 the same Xiaomi Pad 6 Pro was RAM-booted with two variants of
[build 39](https://github.com/menglilongxia/UniXNU-liuqin-ipados27/actions/runs/46246853936).
Only two bytes in the Apple device tree's DarwinBoot memory-size field differ.
The UEFI, kernel and boot arguments are identical. Neither boot slot was flashed.

| Window | Image SHA-256 | Observed result |
| --- | --- | --- |
| 8 GiB | `bcbdb3b413fbeb8259a416aba48a12e4acad3411dc9d731f1d39c3a2c70ca833` | Green handoff bar, no observed desktop; prior b36d SHLOG remained. |
| 6 GiB | `04a06362f518b991654bdef433fdd1cf84902ce2b87df11aac71e44060b05dbf` | User confirmed desktop. New SHLOG: liuqin-amp-id, boot ID 0x4a92b471, uptime 212 s, 107 slots, zero log write errors. |

The final slot reported 3,978 direct flips, zero display copies and zero DPU
failures. The amplifier probe completed in 17 ms: stage 41, mask 0xf and
zero I2C errors. All four returned device ID 0x35a40, revision 0xb2,
IRQ1_STATUS4 0x3 and IRQ1_STATUS3 0x20000000. Output was disabled
(`audio=16`, no transmitted audio periods). This verifies identification
and OTP boot, not speaker playback. The exact instruction where the
8 GiB variant stopped is not established.
