# mailbox_pingpong: dual-core mailbox demo

A minimal example of the two WiseEye2 cores talking through the hardware
mailbox (`drivers/inc/hx_drv_mb.h`). The CM55M (big core) sends a PING every
second. The CM55S (small core) answers with a PONG. Both cores also add 1 to a
shared counter that a hardware mutex protects.

| Core  | Source                                                      | Console                |
|-------|-------------------------------------------------------------|------------------------|
| CM55M | `WE2_CM55M_APP_S/app/scenario_app/mailbox_pingpong/`        | UART0 (PB0/PB1)        |
| CM55S | `WE2_CM55S_APP_S/app/scenario_app/mailbox_pingpong/`        | UART1 (PB6 RX, PB7 TX) |

## Build and flash

In the top-level `makefile`:

```make
CORE_SETTING = DUAL_CORE
APP_TYPE     = mailbox_pingpong
```

Then build and pack the image:

```
make clean
make all
make flash      # packs both ELFs into we2_ota_tool/img/output.img
```

Flash `output.img` with the OTA tool, as described in
`_Documents/3_OTA_User_Guide_V1.1.pdf`.

## Protocol

The register and bit map is in `include/mb_pingpong_proto.h`. That file is
identical on both cores.

```
CM55M                                         CM55S
-----                                         -----
clear share-data 0..4, register MB callback
release CM55S (SCU reset -> normal -> run)  ->  boots, registers MB callback
                                            <-  doorbell READY (bit1)
loop every 1 s:
  lock mutex0; SD4++; unlock
  SD0 = seq, SD1 = data
  doorbell PING (bit0)                      ->  lock mutex0; SD4++; unlock
                                                SD2 = SD0, SD3 = ~SD1
                                            <-  doorbell PONG (bit0)
  check SD2 == seq, SD3 == ~data, SD4 grew by 2 since the last round
```

Expected output on the CM55M console:

```
[CM55M] mailbox_pingpong start
[CM55M] CM55S released, waiting for READY...
[CM55M] CM55S is READY
[CM55M] PING 1 -> PONG 1 data=0x5afffffe cnt=2  (ok 1 / fail 0)
[CM55M] PING 2 -> PONG 2 data=0x5afffffd cnt=4  (ok 2 / fail 0)
```

## Mailbox driver notes

The driver ships only in compiled form (`prebuilt_libs/*/libdriver.a`). These
details come from its disassembly:

* **Interrupt:** each core's mailbox uses interrupt 7. `board_init()` calls
  `hx_drv_mb_init()` and enables that interrupt.
* **The callback must clear the interrupt.** `MB_CM55x_IRQ_Handler` reads the
  status, passes it to your callback and returns. It clears the status only
  when no callback is registered, and then it also prints an error. Always call
  `hx_drv_mb_clear_cm55{m,s}_irq(event)` in the callback.
* **Register a callback before the other core rings you.** A doorbell that
  arrives before then is cleared and lost. That is why CM55S sends READY and
  CM55M waits for it before the first PING.
* **Share-data:** 24 registers of 32 bits (index 0..23). Values larger than
  that belong in a buffer in shared SRAM. Pass its address through a register,
  and clean or invalidate the D-cache around the buffer on CM55M.
* **Mutex:** 24 hardware mutexes. `hx_drv_mb_require_mutex()` reads the
  register, which tries to take the mutex. `*status == MB_MUTEX_STATUS_GET`
  means the core got it. The driver writes only one byte of `*status`, so
  initialise the variable before each call (see `mbx_mutex_lock()`).
  `hx_drv_mb_release_mutex()` writes 1 to release it.
* The callbacks run in interrupt context. Keep them short: clear the status,
  set a flag, and do the work in the main loop.

## Notes

* Only CM55M runs the I2C slave command handler (`app_i2c_cmd.c`, copied from
  `sample_code_app`). The OTA tool uses it to put the board into update mode,
  so the demo can still be re-flashed. CM55S does not touch the I2C slave.
* CM55M sets the board pin-mux before it releases CM55S. CM55S then switches
  PB6/PB7 to UART1 for its console, so the SPI pins are not available in this
  demo.
* CM55S busy-polls for PINGs. To save power you can sleep instead, using
  `__disable_irq(); if (!events) __WFI(); __enable_irq();`. Check the PMU
  settings first, so that WFI does not start a deep-sleep sequence.
