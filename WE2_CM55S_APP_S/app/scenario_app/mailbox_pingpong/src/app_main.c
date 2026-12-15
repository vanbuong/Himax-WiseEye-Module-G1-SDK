/**
 * @file app_main.c
 * @brief mailbox_pingpong demo, CM55S (small core) side.
 *
 * Flow:
 *   1. Register the CM55S mailbox callback, then ring MBX_EVT_READY on CM55M.
 *   2. For every MBX_EVT_PING:
 *        - add 1 to the shared counter under the HW mutex
 *        - write PONG_SEQ = PING_SEQ and PONG_DATA = ~PING_DATA
 *        - ring MBX_EVT_PONG on CM55M
 *
 * Console: UART1 on PB6 (RX) / PB7 (TX).
 */
#include <stdint.h>
#include "WE2_device.h"
#include "WE2_debug.h"
#include "board.h"
#include "hx_drv_mb.h"
#include "hx_drv_scu.h"
#include "hx_drv_scu_export.h"
#include "app_main.h"
#include "mb_pingpong_proto.h"

/* Doorbell bits received from CM55M, set in IRQ context. */
static volatile uint32_t s_rx_events;

/* Called from MB_CM55S_IRQ_Handler (IRQ context). */
static void cm55s_mb_cb(uint32_t event)
{
    hx_drv_mb_clear_cm55s_irq(event);   /* the driver does not clear it */
    s_rx_events |= event;
}

static uint32_t take_events(uint32_t mask)
{
    uint32_t got;
    __disable_irq();
    got = s_rx_events & mask;
    s_rx_events &= ~got;
    __enable_irq();
    return got;
}

void app_main(void)
{
    uint32_t handled = 0;

    hx_drv_scu_set_PB6_pinmux(SCU_PB6_PINMUX_UART1_RX);
    hx_drv_scu_set_PB7_pinmux(SCU_PB7_PINMUX_UART1_TX);

    dbg_printf(DBG_LESS_INFO, "\n[CM55S] mailbox_pingpong start\n");

    /* 1. Register first, then tell CM55M it may start pinging. */
    hx_drv_mb_register_cm55s_cb(cm55s_mb_cb);
    hx_drv_mb_trigger_cm55m_irq(MBX_EVT_READY);

    /* 2. Serve PINGs. Polling keeps it simple; see the README for a WFI variant. */
    while (1) {
        uint32_t seq = 0, data = 0;

        if (!take_events(MBX_EVT_PING))
            continue;

        mbx_locked_increment(MBX_SD_SHARED_CNT, MBX_MUTEX_CNT);

        hx_drv_mb_get_sharedata(MBX_SD_PING_SEQ, &seq);
        hx_drv_mb_get_sharedata(MBX_SD_PING_DATA, &data);
        hx_drv_mb_set_sharedata(MBX_SD_PONG_SEQ, seq);
        hx_drv_mb_set_sharedata(MBX_SD_PONG_DATA, ~data);
        hx_drv_mb_trigger_cm55m_irq(MBX_EVT_PONG);

        handled++;
        dbg_printf(DBG_LESS_INFO, "[CM55S] PING %u data=0x%08x -> PONG (%u handled)\n",
                   seq, data, handled);
    }
}
