/**
 * @file app_main.c
 * @brief mailbox_pingpong demo, CM55M (big core) side.
 *
 * Flow:
 *   1. Set the board pin-mux and start the I2C command handler. The handler
 *      also serves the OTA tool, so the board can still be re-flashed.
 *      Then clear the share-data registers and register the CM55M mailbox callback.
 *   2. Release CM55S from reset.
 *   3. Wait until CM55S rings MBX_EVT_READY.
 *   4. Once a second:
 *        - add 1 to the shared counter under the HW mutex
 *        - write PING_SEQ/PING_DATA, then ring MBX_EVT_PING on CM55S
 *        - wait for MBX_EVT_PONG and check PONG_SEQ/PONG_DATA and the counter
 *
 * Console: UART0 on PB0/PB1 (ISM028-03M), the same as the other samples.
 * Only CM55M serves the I2C slave; CM55S leaves it alone.
 */
#include <stdint.h>
#include "WE2_device.h"
#include "WE2_debug.h"
#include "board.h"
#include "hx_drv_mb.h"
#include "hx_drv_scu.h"
#include "hx_drv_scu_export.h"
#include "app_main.h"
#include "app_board.h"
#include "app_i2c_cmd.h"
#include "mb_pingpong_proto.h"

#define READY_TIMEOUT_MS    5000
#define PONG_TIMEOUT_MS     100
#define PING_PERIOD_MS      1000

/* Doorbell bits received from CM55S, set in IRQ context. */
static volatile uint32_t s_rx_events;

/* Called from MB_CM55M_IRQ_Handler (IRQ context). */
static void cm55m_mb_cb(uint32_t event)
{
    hx_drv_mb_clear_cm55m_irq(event);   /* the driver does not clear it */
    s_rx_events |= event;
}

/* Fetch and clear the requested event bits without racing the ISR. */
static uint32_t take_events(uint32_t mask)
{
    uint32_t got;
    __disable_irq();
    got = s_rx_events & mask;
    s_rx_events &= ~got;
    __enable_irq();
    return got;
}

/* Sleep in 1 ms steps, keeping the I2C command / OTA handler serviced. */
static void idle_ms(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t++) {
        app_i2c_cmd_polling(USE_DW_IIC_SLV_0);
        board_delay_ms(1);
    }
}

/* Poll for an event bit, 1 ms steps. Returns 1 on success, 0 on timeout. */
static int wait_event(uint32_t mask, uint32_t timeout_ms)
{
    for (uint32_t t = 0; t <= timeout_ms; t++) {
        if (take_events(mask))
            return 1;
        idle_ms(1);
    }
    return 0;
}

void app_main(void)
{
    uint32_t seq = 0, ok = 0, fail = 0, last_cnt = 0;

    /* 1. Board pins (CM55S re-muxes PB6/PB7 to its UART1 after it starts). */
    app_board_pinmux_settings();
    app_i2c_cmd_init(USE_DW_IIC_SLV_0);

    dbg_printf(DBG_LESS_INFO, "\n[CM55M] mailbox_pingpong start\n");

    /* Known mailbox state before CM55S starts. */
    for (uint8_t i = 0; i < MBX_SD_COUNT; i++)
        hx_drv_mb_set_sharedata(i, 0);
    mbx_mutex_unlock(MBX_MUTEX_CNT);
    hx_drv_mb_clear_cm55m_irq(0xFFFFFFFFu);
    hx_drv_mb_clear_cm55s_irq(0xFFFFFFFFu);
    hx_drv_mb_register_cm55m_cb(cm55m_mb_cb);

    /* 2. Release CM55S (it runs the image packed as cm55s_s_application). */
    hx_drv_scu_set_cm55s_state(SCU_CM55S_STATE_RESET);
    hx_drv_scu_set_cm55s_state(SCU_CM55S_STATE_NORMAL);
    hx_drv_scu_set_CM55S_CPUWAIT(SCU_CM55_CPU_RUN);
    dbg_printf(DBG_LESS_INFO, "[CM55M] CM55S released, waiting for READY...\n");

    /* 3. Do not ping before CM55S has its callback, or the doorbell is lost. */
    if (!wait_event(MBX_EVT_READY, READY_TIMEOUT_MS)) {
        dbg_printf(DBG_LESS_INFO, "[CM55M] no READY from CM55S after %d ms. "
                   "Was the image built with CORE_SETTING=DUAL_CORE?\n", READY_TIMEOUT_MS);
        while (1)
            idle_ms(1000);
    }
    dbg_printf(DBG_LESS_INFO, "[CM55M] CM55S is READY\n");

    /* 4. Ping-pong loop. */
    while (1) {
        uint32_t data, pong_seq = 0, pong_data = 0, cnt = 0;

        seq++;
        data = 0xA5000000u | seq;

        mbx_locked_increment(MBX_SD_SHARED_CNT, MBX_MUTEX_CNT);

        take_events(MBX_EVT_PONG);   /* drop any stale PONG */
        hx_drv_mb_set_sharedata(MBX_SD_PING_SEQ, seq);
        hx_drv_mb_set_sharedata(MBX_SD_PING_DATA, data);
        hx_drv_mb_trigger_cm55s_irq(MBX_EVT_PING);

        if (!wait_event(MBX_EVT_PONG, PONG_TIMEOUT_MS)) {
            fail++;
            dbg_printf(DBG_LESS_INFO, "[CM55M] PING %u: no PONG (timeout)\n", seq);
        } else {
            hx_drv_mb_get_sharedata(MBX_SD_PONG_SEQ, &pong_seq);
            hx_drv_mb_get_sharedata(MBX_SD_PONG_DATA, &pong_data);
            mbx_mutex_lock(MBX_MUTEX_CNT);
            hx_drv_mb_get_sharedata(MBX_SD_SHARED_CNT, &cnt);
            mbx_mutex_unlock(MBX_MUTEX_CNT);

            /* Each core adds 1 per round, so cnt grows by 2 per good round. */
            if (pong_seq == seq && pong_data == ~data && cnt == last_cnt + 2) {
                ok++;
                dbg_printf(DBG_LESS_INFO, "[CM55M] PING %u -> PONG %u data=0x%08x cnt=%u  (ok %u / fail %u)\n",
                           seq, pong_seq, pong_data, cnt, ok, fail);
            } else {
                fail++;
                dbg_printf(DBG_LESS_INFO, "[CM55M] PING %u: bad PONG seq=%u data=0x%08x (want 0x%08x) cnt=%u (want %u)\n",
                           seq, pong_seq, pong_data, ~data, cnt, last_cnt + 2);
            }
            last_cnt = cnt;
        }

        idle_ms(PING_PERIOD_MS);
    }
}
