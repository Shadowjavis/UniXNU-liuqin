/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Host regression: reject a failed or unfinished OTP boot before accepting a part. */
#include "../LiuqinCs35l41.h"
#include <assert.h>
struct sim { unsigned polls, waits, ready_at, id_reads; uint32_t id, rev, status3, fail_reg; };
static int rd(void *ctx, uint32_t reg, uint32_t *v) {
    struct sim *s = ctx;
    if (reg == s->fail_reg) return 0;
    switch (reg) {
    case CS35_IRQ1_STATUS4: *v = ++s->polls >= s->ready_at ? CS35_OTP_BOOT_DONE : 0; break;
    case CS35_IRQ1_STATUS3: *v = s->status3; break;
    case CS35_DEVID: *v = s->id; ++s->id_reads; break;
    case CS35_REVID: *v = s->rev; break;
    default: assert(0);
    }
    return 1;
}
static void pause_ms(void *ctx) { ++((struct sim *)ctx)->waits; }
int main(void) {
    uint32_t obs[4];
    struct sim s = {.ready_at=4, .id=CS35_CHIP_ID, .rev=0xb2, .fail_reg=UINT32_MAX};
    assert(cs35_identify(&s, rd, pause_ms, obs) && s.waits == 3 && obs[0] == CS35_CHIP_ID);
    s.rev = 0xb3; assert(!cs35_identify(&s, rd, pause_ms, obs));
    s.id = CS35_CHIP_ID_R; assert(cs35_identify(&s, rd, pause_ms, obs));
    s.id = 0; assert(!cs35_identify(&s, rd, pause_ms, obs));
    s.status3 = CS35_OTP_BOOT_ERR; s.id_reads = 0;
    assert(!cs35_identify(&s, rd, pause_ms, obs) && !s.id_reads && obs[3] == CS35_OTP_BOOT_ERR);
    s.polls = s.waits = 0; s.ready_at = 102; s.status3 = 0;
    assert(!cs35_identify(&s, rd, pause_ms, obs) && s.waits == 100 && !s.id_reads);
    s.ready_at = 1; s.fail_reg = CS35_IRQ1_STATUS3;
    assert(!cs35_identify(&s, rd, pause_ms, obs) && !s.id_reads);
}
