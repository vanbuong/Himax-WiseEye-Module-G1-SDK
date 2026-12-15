/**
 * @file mb_pingpong_proto.h
 * @brief Message layout shared by the CM55M and CM55S mailbox_pingpong apps.
 *
 * Keep this file identical in
 *   WE2_CM55M_APP_S/app/scenario_app/mailbox_pingpong/include/
 *   WE2_CM55S_APP_S/app/scenario_app/mailbox_pingpong/include/
 *
 * Mailbox resources used (see drivers/inc/hx_drv_mb.h):
 *  - Doorbell IRQ bits: each core has its own 32-bit IRQ status register.
 *    The sender sets bits with hx_drv_mb_trigger_cm55{m,s}_irq(); the
 *    receiver's callback gets the bits and MUST clear them with
 *    hx_drv_mb_clear_cm55{m,s}_irq(), because the driver ISR does not.
 *  - Share-data registers 0..23: 32-bit words that both cores can read and write.
 *  - HW mutexes 0..23: reading a mutex acquires it (status 1 = acquired),
 *    and writing releases it.
 */
#ifndef MB_PINGPONG_PROTO_H_
#define MB_PINGPONG_PROTO_H_

#include <stdint.h>
#include "hx_drv_mb.h"

/* Doorbell bits, CM55M -> CM55S */
#define MBX_EVT_PING        (1u << 0)

/* Doorbell bits, CM55S -> CM55M */
#define MBX_EVT_PONG        (1u << 0)
#define MBX_EVT_READY       (1u << 1)   /* CM55S has registered its callback */

/* Share-data register map */
#define MBX_SD_PING_SEQ     0   /* written by CM55M */
#define MBX_SD_PING_DATA    1   /* written by CM55M */
#define MBX_SD_PONG_SEQ     2   /* written by CM55S: echo of PING_SEQ */
#define MBX_SD_PONG_DATA    3   /* written by CM55S: ~PING_DATA */
#define MBX_SD_SHARED_CNT   4   /* both cores increment it, under MBX_MUTEX_CNT */
#define MBX_SD_COUNT        5   /* number of registers used above */

/* HW mutex numbers */
#define MBX_MUTEX_CNT       0

/* Spin until the HW mutex is acquired. */
static inline void mbx_mutex_lock(uint8_t n)
{
    MB_MUTEX_STATUS_E st;
    do {
        /* The driver writes only one byte of 'st', so reset it every time. */
        st = MB_MUTEX_STATUS_NOT_GET;
        hx_drv_mb_require_mutex(n, &st);
    } while (st != MB_MUTEX_STATUS_GET);
}

static inline void mbx_mutex_unlock(uint8_t n)
{
    hx_drv_mb_release_mutex(n);
}

/* Atomically add 1 to a share-data register, guarded by a HW mutex. */
static inline uint32_t mbx_locked_increment(uint8_t sd, uint8_t mutex)
{
    uint32_t v = 0;
    mbx_mutex_lock(mutex);
    hx_drv_mb_get_sharedata(sd, &v);
    v++;
    hx_drv_mb_set_sharedata(sd, v);
    mbx_mutex_unlock(mutex);
    return v;
}

#endif /* MB_PINGPONG_PROTO_H_ */
