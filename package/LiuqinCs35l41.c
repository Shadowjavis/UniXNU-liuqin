/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include "LiuqinCs35l41.h"

int cs35_identify(void *ctx, Cs35ReadRegister read_reg, Cs35Pause pause_ms, uint32_t obs[4])
{
    for (unsigned i = 0; i < 4; i++) obs[i] = 0;
    for (unsigned i = 0; i <= 100; i++) {
        if (!read_reg(ctx, CS35_IRQ1_STATUS4, &obs[2])) return 0;
        if (obs[2] & CS35_OTP_BOOT_DONE) break;
        if (i == 100) return 0;
        pause_ms(ctx);
    }
    if (!read_reg(ctx, CS35_IRQ1_STATUS3, &obs[3]) || (obs[3] & CS35_OTP_BOOT_ERR)) return 0;
    if (!read_reg(ctx, CS35_DEVID, &obs[0]) || !read_reg(ctx, CS35_REVID, &obs[1])) return 0;
    return obs[0] == ((obs[1] & 1u) ? CS35_CHIP_ID_R : CS35_CHIP_ID);
}

/* Hardware field locations, cross-checked against the Cirrus CS35L41 otp_map_1/2.
 * Entries are ordered by destination for one read per register. Source bit offsets
 * are absolute in the 32-word factory image, starting at word 2 bit 16. */
typedef struct {uint32_t reg; uint16_t bit; uint8_t shift, width;} TrimField;
static const TrimField trim_fields[] = {
    {0x2030,80,0,4}, {0x2030,84,7,1}, {0x208c,85,24,6}, {0x2090,95,10,4},
    {0x2090,91,14,4}, {0x300c,99,11,4}, {0x394c,103,23,2}, {0x3950,105,0,7},
    {0x3950,112,8,7}, {0x3950,119,16,8}, {0x3950,127,24,8}, {0x3954,135,0,7},
    {0x3954,142,8,7}, {0x3954,149,16,8}, {0x3954,157,24,8}, {0x3958,165,0,7},
    {0x3958,172,8,7}, {0x3958,179,16,8}, {0x3958,187,24,8}, {0x395c,195,0,7},
    {0x395c,202,8,7}, {0x395c,209,16,8}, {0x395c,217,24,8}, {0x4000,711,11,1},
    {0x400c,704,0,7}, {0x410c,703,7,1}, {0x4160,233,0,7}, {0x4160,248,16,10},
    {0x416c,225,0,8}, {0x416c,240,8,8}, {0x416c,258,16,12}, {0x416c,270,28,1},
    {0x4170,271,0,6}, {0x4170,277,6,1}, {0x4170,278,8,6}, {0x4170,284,14,1},
    {0x4170,285,16,9}, {0x4360,294,0,5}, {0x4360,299,6,9}, {0x4448,308,0,8},
    {0x4448,316,8,8}, {0x4448,324,16,8}, {0x4448,332,24,8}, {0x444c,340,0,3},
    {0x6e30,343,0,5}, {0x6e30,348,8,5}, {0x6e30,353,16,5}, {0x6e30,358,24,5},
    {0x6e34,363,0,5}, {0x6e34,368,8,5}, {0x6e34,373,16,5}, {0x6e34,378,24,5},
    {0x6e38,383,0,5}, {0x6e38,388,8,5}, {0x6e38,393,16,5}, {0x6e38,398,24,5},
    {0x6e3c,403,0,5}, {0x6e3c,408,8,5}, {0x6e3c,413,16,5}, {0x6e3c,418,24,5},
    {0x6e40,423,0,5}, {0x6e40,428,8,5}, {0x6e40,433,16,5}, {0x6e40,438,24,5},
    {0x6e44,443,0,5}, {0x6e48,448,0,10}, {0x6e48,458,10,10}, {0x6e48,468,20,10},
    {0x6e4c,478,0,10}, {0x6e4c,488,10,10}, {0x6e4c,498,20,10}, {0x6e50,508,0,10},
    {0x6e50,518,10,10}, {0x6e50,528,20,10}, {0x6e54,538,0,10}, {0x6e54,548,10,10},
    {0x6e54,558,20,10}, {0x6e58,568,0,10}, {0x6e58,578,10,10}, {0x6e58,588,20,10},
    {0x6e5c,598,0,10}, {0x6e5c,608,10,10}, {0x6e5c,618,20,10}, {0x6e60,628,0,10},
    {0x6e60,638,10,10}, {0x6e60,648,20,10}, {0x6e64,658,0,10}, {0x7068,694,0,9},
    {0x7418,668,7,5}, {0x741c,673,0,5}, {0x741c,678,11,4}, {0x741c,682,19,4},
    {0x7434,686,17,1}, {0x7434,687,18,7}, {0x17040,712,0,8}, {0x17040,720,8,8},
    {0x17040,728,16,8}, {0x17040,736,24,8}, {0x17044,744,0,24},
};

static unsigned field_value(const uint32_t otp[32], const TrimField *f)
{
    const unsigned word = f->bit / 32, shift = f->bit % 32;
    uint32_t v = otp[word] >> shift;
    if (shift + f->width > 32) v |= otp[word + 1] << (32 - shift);
    return v & ((1u << f->width) - 1u);
}

int cs35_survey_trim(void *ctx, Cs35ReadRegister rd, Cs35KeyByte key, Cs35TrimSurvey *s)
{
    *s = (Cs35TrimSurvey){0};
    uint32_t p1, p2, otp[32], any = 0, all = ~0u, saved = 0, reg = 0;
    if (!rd(ctx, CS35_PWR_CTRL1, &p1) || !rd(ctx, CS35_PWR_CTRL2, &p2)) return s->status = -1;
    if ((p1 & 1u) || (p2 & 0x31u)) return s->status = -2; /* global, amp or boost enabled */
    int rc = -3;
    if (!key(ctx, 0x55) || !key(ctx, 0xaa)) goto relock;
    rc = -4;
    if (!rd(ctx, CS35_OTPID, &s->id)) goto relock;
    if (s->id != 1 && s->id != 2 && s->id != 3 && s->id != 6 && s->id != 8) {rc = -5; goto relock;}
    rc = -6;
    for (unsigned i = 0; i < 32; ++i) if (!rd(ctx, CS35_OTP_MEM0 + 4*i, &otp[i])) goto relock;
    for (unsigned i = 0; i < 32; ++i) {
        uint32_t again;
        if (!rd(ctx, CS35_OTP_MEM0 + 4*i, &again) || otp[i] != again) {rc = -7; goto relock;}
    }
    for (unsigned i = 0; i < sizeof trim_fields / sizeof *trim_fields; ++i) {
        const TrimField *f = &trim_fields[i];
        if (f->reg == 0x4000 && (s->id == 1 || s->id == 8)) continue; /* reserved on map 1 */
        const unsigned fv = field_value(otp, f), mask = (1u << f->width) - 1;
        any |= fv; all &= (fv == mask ? ~0u : 0u);
        if (reg != f->reg) {
            if (!rd(ctx, f->reg, &saved)) {rc = -8; goto relock;}
            reg = f->reg;
        }
        ++s->fields;
        s->different += ((saved >> f->shift) & mask) != fv;
    }
    rc = (!any || all) ? -9 : 0;
relock:
    /* Always try both relock bytes, even on a transfer error. Caller asserts reset on exit. */
    { int first = key(ctx, 0xcc); if (!key(ctx, 0x33) || !first) rc = -10; }
    return s->status = rc;
}

typedef struct {Cs35Step *p; unsigned n;} P;
static void w(P *p, uint32_t reg, uint32_t value) {if (p->n < CS35_MAX_STEPS) p->p[p->n++] = (Cs35Step){Cs35Write, reg, 0, value};}
static void u(P *p, uint32_t reg, uint32_t mask, uint32_t value) {if (p->n < CS35_MAX_STEPS) p->p[p->n++] = (Cs35Step){Cs35Update, reg, mask, value & mask};}
static void r(P *p, uint32_t reg) {if (p->n < CS35_MAX_STEPS) p->p[p->n++] = (Cs35Step){Cs35Read, reg, 0, 0};}
static void d(P *p, uint32_t ms) {if (p->n < CS35_MAX_STEPS) p->p[p->n++] = (Cs35Step){Cs35DelayMs, 0, 0, ms};}
static void unlock(P *p) {w(p, CS35_TEST_KEY, 0x55u); w(p, CS35_TEST_KEY, 0xaau);}
static void lock(P *p) {w(p, CS35_TEST_KEY, 0xccu); w(p, CS35_TEST_KEY, 0x33u);}

unsigned cs35_init_program(Cs35Step *out, unsigned slot, unsigned gain, int vol)
{
    P p = {out, 0};
    if (gain > 20u) gain = 20u;
    if (vol > 0) vol = 0;
    if (vol < -816) vol = -816;
    r(&p, CS35_DEVID);
    r(&p, CS35_REVID);
    r(&p, CS35_IRQ1_STATUS4);                       /* OTP_BOOT_DONE */
    /* cs35l41_register_errata_patch (rev B0 / B2 tables are identical), under the test key. */
    unlock(&p);
    w(&p, CS35_VIMON_SPKMON_RESYNC, 0);
    w(&p, 0x00004310u, 0);
    w(&p, CS35_VPVBST_FS_SEL, 0);
    w(&p, CS35_BSTCVRT_DCM_CTRL, 0x51u);
    w(&p, CS35_DSP1_YM_ACCEL_PL0_PRI, 0);
    w(&p, CS35_DSP1_XM_ACCEL_PL0_PRI, 0);
    w(&p, CS35_PWR_CTRL2, 0);
    w(&p, CS35_AMP_GAIN_CTRL, 0);
    w(&p, CS35_ASP_TX3_SRC, 0);
    w(&p, CS35_ASP_TX4_SRC, 0);
    w(&p, CS35_DSP1_CCM_CORE_CTRL, 0);
    lock(&p);
    /* Interrupts stay masked: the owner polls the status registers. */
    w(&p, CS35_IRQ1_MASK1, 0xffffffffu);
    w(&p, CS35_IRQ1_MASK2, 0xffffffffu);
    w(&p, CS35_IRQ1_MASK3, 0xffffffffu);
    w(&p, CS35_IRQ1_MASK4, 0xffffffffu);
    /* cs35l41_boost_config: 1.0 uH (LBST 0), 15 uF (CBST range 0), 4000 mA peak; BST_EN = 2 (internal boost). */
    u(&p, CS35_BSTCVRT_COEFF, 0xffffu, 0x24u | 0x24u << 8);
    u(&p, CS35_BSTCVRT_SLOPE_LBST, 0xff03u, 0x75u << 8);
    u(&p, CS35_BSTCVRT_PEAK_CUR, 0x7fu, (4000u - 1600u) / 50u + 0x10u);
    u(&p, CS35_PWR_CTRL2, 0x30u, 2u << 4);
    /* cirrus,asp-sdout-hiz = 3. */
    u(&p, CS35_SP_HIZ_CTRL, 0x3u, 0x3u);
    /* Serial port: clock consumer, I2S (ASP_FMT 2), normal polarity, 16-bit RX slots and words; 48 kHz. */
    u(&p, CS35_SP_FORMAT, 0xff000000u | 0x700u | 0x40u | 0x10u | 0x4u | 0x1u, 16u << 24 | 2u << 8);
    u(&p, CS35_SP_RX_WL, 0x3fu, 16u);
    u(&p, CS35_GLOBAL_CLK_CTRL, 0x1fu, 0x03u);
    /* cs35l41_component_set_sysclk: PLL from SCLK (source 0) at 1.536 MHz (code 0x1B). */
    u(&p, CS35_PLL_CLK_CTRL, 0x800u, 0x800u);
    u(&p, CS35_PLL_CLK_CTRL, 0x7e0u, 0x1bu << 5);
    u(&p, CS35_PLL_CLK_CTRL, 0x10u, 0);
    u(&p, CS35_PLL_CLK_CTRL, 0x7u, 0);
    u(&p, CS35_PLL_CLK_CTRL, 0x800u, 0);
    u(&p, CS35_PLL_CLK_CTRL, 0x10u, 0x10u);
    /* DAC plays ASPRX1 directly; this amplifier's slot; PCM gain; digital volume. */
    u(&p, CS35_DAC_PCM1_SRC, 0x7fu, 0x08u);
    u(&p, CS35_SP_FRAME_RX_SLOT, 0x3fu, slot);
    u(&p, CS35_AMP_GAIN_CTRL, 0x3e0u, gain << 5);
    u(&p, CS35_AMP_DIG_VOL_CTRL, 0x7ffu << 3, ((uint32_t)vol & 0x7ffu) << 3);
    return p.n;
}

/* SND_SOC_DAPM_PRE_PMU of the Linux driver for an internally boosted part: ASPRX1 on, pup patch, GLOBAL_EN, wait PUP_DONE, amp on. */
unsigned cs35_power_up_program(Cs35Step *out)
{
    P p = {out, 0};
    u(&p, CS35_SP_ENABLES, 1u << 16, 1u << 16);
    unlock(&p);
    w(&p, 0x00002084u, 0x002f1aa0u);
    lock(&p);
    u(&p, CS35_PWR_CTRL2, 1u, 1u);
    u(&p, CS35_PWR_CTRL1, 1u, 1u);
    d(&p, 5);
    r(&p, CS35_IRQ1_STATUS1);
    w(&p, CS35_IRQ1_STATUS1, CS35_PUP_DONE);
    return p.n;
}

unsigned cs35_power_down_program(Cs35Step *out)
{
    P p = {out, 0};
    u(&p, CS35_PWR_CTRL1, 1u, 0);
    d(&p, 5);
    w(&p, CS35_IRQ1_STATUS1, CS35_PDN_DONE);
    unlock(&p);
    w(&p, 0x00002084u, 0x002f1aa3u);
    lock(&p);
    u(&p, CS35_PWR_CTRL2, 1u, 0);
    u(&p, CS35_SP_ENABLES, 1u << 16, 0);
    return p.n;
}

unsigned cs35_status_program(Cs35Step *out)
{
    P p = {out, 0};
    r(&p, CS35_IRQ1_STATUS1);
    r(&p, CS35_IRQ1_STATUS3);
    w(&p, CS35_IRQ1_STATUS1, 0xffffffffu);
    w(&p, CS35_IRQ1_STATUS3, 0xffffffffu);
    return p.n;
}

void cs35_run_start(Cs35Run *r, const Cs35Step *steps, unsigned count)
{
    r->steps = steps; r->count = count; r->index = 0; r->phase = 0; r->read_count = 0; r->pending = 0;
    for (unsigned i = 0; i < 4; ++i) r->reads[i] = 0;
}

static void be32(uint8_t *b, uint32_t v) {b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v;}

int cs35_run_next(Cs35Run *r, Cs35Action *a)
{
    a->length = a->read_length = a->delay_ms = 0;
    if (r->index >= r->count) return Cs35Finished;
    const Cs35Step *s = &r->steps[r->index];
    if (r->phase == 4) {
        be32(a->bytes, s->reg); be32(a->bytes + 4, r->pending); a->length = 8;
        r->phase = 2;
        return Cs35Transfer;
    }
    switch (s->op) {
    case Cs35DelayMs:
        a->delay_ms = s->value;
        r->index++;
        return Cs35Wait;
    case Cs35Write:
        be32(a->bytes, s->reg); be32(a->bytes + 4, s->value); a->length = 8;
        r->phase = 2;
        return Cs35Transfer;
    case Cs35Update:
    case Cs35Read:
        be32(a->bytes, s->reg); a->length = 4; a->read_length = 4;
        r->phase = s->op == Cs35Update ? 1 : 3;
        return Cs35Transfer;
    default:
        r->index = r->count;
        return Cs35Finished;
    }
}

void cs35_run_result(Cs35Run *r, uint32_t value)
{
    if (r->index >= r->count) return;
    const Cs35Step *s = &r->steps[r->index];
    if (r->phase == 1) {
        r->pending = (value & ~s->mask) | s->value;
        if (r->pending == value) {r->phase = 0; r->index++;} else r->phase = 4;
        return;
    }
    if (r->phase == 3 && r->read_count < 4) r->reads[r->read_count++] = value;
    r->phase = 0;
    r->index++;
}
