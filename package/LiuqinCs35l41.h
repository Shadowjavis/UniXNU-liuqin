/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* The four Cirrus Logic CS35L41 speaker amplifiers of the Xiaomi Pad 6 Pro (liuqin, SM8475), from liuqin-mainline.dts:
 *   i2c15 (QUP2 SE0, 0x880000): TL @ 0x43 (reset gpio1), TR @ 0x40 (reset gpio3)
 *   i2c17 (QUP2 SE2, 0x888000): BR @ 0x40 (reset gpio92), BL @ 0x41 (reset gpio87)
 * Internal boost 4000 mA / 1000 nH / 15 uF, ASP SDOUT Hi-Z 3. The protected board path uses tertiary TDM with four 32-bit
 * slots. The retained 16-bit direct I2S setup below is not enabled: it bypasses the speaker protection DSP.
 * Register map and sequences follow Linux include/sound/cs35l41.h, sound/soc/codecs/cs35l41.c and cs35l41-lib.c (v6.12).
 * Registers and values are 32-bit big-endian on the wire. A program is a list of steps; the runner turns each step into one bus
 * transfer (a read-modify-write takes two) and never waits: the owner performs the transfer and feeds the result back. */
#ifndef LIUQIN_CS35L41_H
#define LIUQIN_CS35L41_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CS35_DEVID 0x00000000u
#define CS35_REVID 0x00000004u
#define CS35_TEST_KEY 0x00000040u
#define CS35_PWR_CTRL1 0x00002014u          /* bit 0 GLOBAL_EN */
#define CS35_PWR_CTRL2 0x00002018u          /* bit 0 AMP_EN, bits 5:4 BST_EN */
#define CS35_PLL_CLK_CTRL 0x00002C04u
#define CS35_GLOBAL_CLK_CTRL 0x00002C0Cu
#define CS35_BSTCVRT_PEAK_CUR 0x00003808u
#define CS35_BSTCVRT_COEFF 0x00003810u
#define CS35_BSTCVRT_SLOPE_LBST 0x00003814u
#define CS35_BSTCVRT_DCM_CTRL 0x0000381Cu
#define CS35_VIMON_SPKMON_RESYNC 0x00004100u
#define CS35_VPVBST_FS_SEL 0x00004400u
#define CS35_SP_ENABLES 0x00004800u         /* bit 16 ASP_RX1_EN */
#define CS35_SP_FORMAT 0x00004808u
#define CS35_SP_HIZ_CTRL 0x0000480Cu
#define CS35_SP_FRAME_RX_SLOT 0x00004820u
#define CS35_SP_RX_WL 0x00004840u
#define CS35_DAC_PCM1_SRC 0x00004C00u
#define CS35_ASP_TX3_SRC 0x00004C28u
#define CS35_ASP_TX4_SRC 0x00004C2Cu
#define CS35_AMP_DIG_VOL_CTRL 0x00006000u
#define CS35_AMP_GAIN_CTRL 0x00006C04u
#define CS35_IRQ1_STATUS1 0x00010010u
#define CS35_IRQ1_STATUS2 0x00010014u
#define CS35_IRQ1_STATUS3 0x00010018u
#define CS35_IRQ1_STATUS4 0x0001001Cu
#define CS35_IRQ1_MASK1 0x00010110u
#define CS35_IRQ1_MASK2 0x00010114u
#define CS35_IRQ1_MASK3 0x00010118u
#define CS35_IRQ1_MASK4 0x0001011Cu
#define CS35_DSP1_CCM_CORE_CTRL 0x02BC1000u
#define CS35_DSP1_XM_ACCEL_PL0_PRI 0x02BC2020u
#define CS35_DSP1_YM_ACCEL_PL0_PRI 0x02BC20E0u

#define CS35_CHIP_ID 0x00035A40u
#define CS35_CHIP_ID_R 0x00035B40u
#define CS35_PUP_DONE 0x01000000u           /* IRQ1_STATUS1 */
#define CS35_PDN_DONE 0x00800000u
#define CS35_OTP_BOOT_DONE 0x00000002u      /* IRQ1_STATUS4 */
#define CS35_OTP_BOOT_ERR  0x80000000u      /* IRQ1_STATUS3 */

/* Identification has no register-write callback. Returns 1 only for a matching
 * part after OTP boot, 0 on timeout, bus error, wrong ID or an OTP fault. */
typedef int (*Cs35ReadRegister)(void *ctx, uint32_t reg, uint32_t *value);
typedef void (*Cs35Pause)(void *ctx);
int cs35_identify(void *ctx, Cs35ReadRegister read_reg, Cs35Pause pause_ms, uint32_t observed[4]);
#define CS35_OTPID 0x10u
#define CS35_OTP_MEM0 0x400u
/* The only permitted write is a key byte to CS35_TEST_KEY; trim and OTP registers are read only. */
typedef int (*Cs35KeyByte)(void *ctx, uint8_t value);
typedef struct {uint32_t id, fields, different; int status;} Cs35TrimSurvey;
int cs35_survey_trim(void *ctx, Cs35ReadRegister rd, Cs35KeyByte key, Cs35TrimSurvey *survey);
/* Status program reads IRQ1_STATUS1 (reads[0]) and IRQ1_STATUS3 (reads[1]). */
#define CS35_EINT2_PLL_LOCK 0x00000002u     /* IRQ1_STATUS3 bit 1 PLL_LOCK */
#define CS35_EINT1_ERRORS 0x800201C0u       /* IRQ1_STATUS1: amp short, temperature error, boost short / DCM UVP / OVP */

#define CS35_AMPS 4
#define CS35_GAIN_DEFAULT 10u               /* AMP_GAIN_CTRL PCM gain code (0..20) */
#define CS35_VOL_DEFAULT (-48)              /* AMP_DIG_VOL in 1/8 dB: -6 dB */

enum {Cs35Write = 1, Cs35Update = 2, Cs35Read = 3, Cs35DelayMs = 4};
typedef struct {uint8_t op; uint32_t reg, mask, value;} Cs35Step;

#define CS35_MAX_STEPS 48
/* Identify and configure one amplifier to play ASP RX1 slot `slot`, PCM gain code `gain`, digital volume `vol` (1/8 dB). */
unsigned cs35_init_program(Cs35Step *out, unsigned slot, unsigned gain, int vol);
unsigned cs35_power_up_program(Cs35Step *out);
unsigned cs35_power_down_program(Cs35Step *out);
unsigned cs35_status_program(Cs35Step *out);

/* Amplifier index -> bus, 7-bit address, reset GPIO, I2S slot (0 = left, 1 = right). */
static inline unsigned cs35_bus(unsigned amp) {return amp < 2 ? 0u : 1u;}
static inline uint8_t cs35_address(unsigned amp) {static const uint8_t a[CS35_AMPS] = {0x43, 0x40, 0x40, 0x41}; return a[amp & 3];}
static inline unsigned cs35_reset_gpio(unsigned amp) {static const uint8_t g[CS35_AMPS] = {1, 3, 92, 87}; return g[amp & 3];}
static inline unsigned cs35_slot(unsigned amp) {static const uint8_t s[CS35_AMPS] = {0, 1, 1, 0}; return s[amp & 3];}

typedef struct {
    const Cs35Step *steps;
    unsigned count, index;
    uint8_t phase;
    uint32_t pending;
    uint32_t reads[4];
    unsigned read_count;
} Cs35Run;
enum {Cs35Transfer = 1, Cs35Wait = 2, Cs35Finished = 3};
typedef struct {
    uint8_t bytes[8];
    uint32_t length;
    uint32_t read_length;
    uint32_t delay_ms;
} Cs35Action;
void cs35_run_start(Cs35Run *r, const Cs35Step *steps, unsigned count);
int cs35_run_next(Cs35Run *r, Cs35Action *a);
void cs35_run_result(Cs35Run *r, uint32_t value);
static inline uint32_t cs35_wire_value(uint32_t rx) {return (rx >> 24) | ((rx >> 8) & 0xff00u) | ((rx << 8) & 0xff0000u) | (rx << 24);}

#ifdef __cplusplus
}
#endif
#endif
