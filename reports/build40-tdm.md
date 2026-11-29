# Build 40: the muted tertiary TDM sink on liuqin

[Full CI](https://github.com/menglilongxia/UniXNU-liuqin-ipados27/actions/runs/46252035881) built revision `18506dce96fe2b7b738c623f7f6302f68b95dce9`.
The 6 GiB RAM image had SHA-256 `4f1587b4bcac07734cab639af03ef543eed070bb07a40538f30e419b29fa9617`. The payload, installed Data UUID and packaged ADT were verified before temporary boot.

Fresh SHLOG tag `liuqin-tdm-cfg`, boot ID `0xcf644bc0c`: 320 s, 161 slots, zero log write errors. Stage 55 in 384 ms; all four chips matched the earlier identity and OTP boot status, no I2C errors. DSP ready, five replies, `[audio tdm] open=0 cfg=0 close=0 token=5`. No periods were sent or returned, no DSP audio buffer was mapped, and no playback service ran. Final display counters: 6,988 direct flips, zero copies and zero DPU failures; these counts do not measure sustained refresh rate.

This confirms DSP acceptance of the isolated tertiary TDM endpoint. It does not establish serial clocks, protected amplifier operation or audible playback. No partition was flashed.
