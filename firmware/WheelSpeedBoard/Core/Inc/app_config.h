/*
 * app_config.h
 * all the numbers for the wheel speed board in one spot
 * anything marked PLACEHOLDER = not measured yet. fix it, rebuild, set
 * WS_PARAMS_ARE_PLACEHOLDERS to 0 so the uncalibrated bit stops going out
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* pinout rev 3, STM32C092FBP6 tssop20
 *   sensor 1   J2   PA0    TIM2_CH1  af3
 *   sensor 2   J3   PA1    TIM2_CH2  af3
 *   can rx          PA11   FDCAN1_RX af4
 *   can tx          PA12   FDCAN1_TX af4
 *   swd             PA13 / PA14
 */

/* ---- wheel / ring ---- */

/* 1 = still have placeholders below -> UNCALIBRATED bit set in every frame */
#define WS_PARAMS_ARE_PLACEHOLDERS   1

/* circumference (mm) + pulses per rev (slots on the ring), per input
 * PLACEHOLDER: 600mm tire (1885mm around), 40 slot ring, same guess as the nov design doc
 * slot count: diag frame edge counter, turn wheel exactly 1 rev by hand, read the diff */
#define WS_S1_CIRCUMFERENCE_MM       1885u   /* PLACEHOLDER */
#define WS_S1_PULSES_PER_REV         40u     /* PLACEHOLDER */
#define WS_S2_CIRCUMFERENCE_MM       1885u   /* PLACEHOLDER */
#define WS_S2_PULSES_PER_REV         40u     /* PLACEHOLDER */

/* which input is which wheel. PLACEHOLDER, check harness */
#define WS_FRONT_SENSOR              WS_SENSOR_1
#define WS_REAR_SENSOR               WS_SENSOR_2

/* ---- speed measurement ---- */

/* tim2 @ 1MHz (48MHz/48) so captures are in us
 * 32 bit, wraps every ~71.6 min, math handles it */
#define WS_TIMER_HZ                  1000000u

/* average edges in this window, always at least 1 period
 * shorter = faster response, longer = smooths uneven slots */
#define WS_AVG_WINDOW_US             20000u

/* no edge this long -> wheel stopped, reads 0. ~0.34 km/h w/ placeholder ring */
#define WS_STOP_TIMEOUT_US           500000u

/* edges closer than this speed allows = noise (slot edge chatter, emi), dropped */
#define WS_MAX_SPEED_KMH             300u

/* one wheel at 0 while the other is >= this for >= this long -> SUSPECT bit
 * just a hint, wheelie / locked wheel looks the same. speed still sent as is */
#define WS_SUSPECT_OTHER_KMH         20u
#define WS_SUSPECT_TIME_MS           3000u

/* ---- can ---- */

/* 500k classic, same as the team CAN-Sim bench */
#define CAN_BITRATE                  500000u

/* fdcan clock = pclk = 48MHz (HSI48, no crystal)
 * 48MHz / 1 / (1+83+12) = 500k, sample point 84/96 = 87.5%
 * sjw = tseg2 (max resync) bc HSI is only trimmed to ~1% */
#define CAN_KERNEL_CLOCK_HZ          48000000u
#define CAN_NOMINAL_PRESCALER        1u
#define CAN_NOMINAL_TSEG1            83u
#define CAN_NOMINAL_TSEG2            12u
#define CAN_NOMINAL_SJW              12u

#if (CAN_KERNEL_CLOCK_HZ / (CAN_NOMINAL_PRESCALER * (1u + CAN_NOMINAL_TSEG1 + CAN_NOMINAL_TSEG2))) != CAN_BITRATE
#error "CAN bit timing does not give CAN_BITRATE"
#endif

/* PLACEHOLDER ids, not in the cheat sheet yet
 * put them next to the other team boards (gpcm 0x700, pdu 0x701-0x706)
 * clear of bms 0x6B0-0x6B4 and motor controller 0x0A0-0x0C2 from CAN-Sim
 * need real ones before it goes on the bike */
#define CAN_ID_WHEEL_SPEED           0x710u
#define CAN_ID_WHEEL_SPEED_DIAG      0x711u

#define CAN_WHEEL_SPEED_PERIOD_MS    10u     /* 100hz */
#define CAN_DIAG_EVERY_N_FRAMES      10u     /* 10hz */

/* wait this long after bus-off before recovering, dont hammer a dead/shorted bus */
#define CAN_BUSOFF_RETRY_MS          100u

/* ---- watchdog ---- */

/* iwdg off LSI ~32kHz, /32 = ~1kHz so reload ~= ms. main loop kicks it every pass */
#define IWDG_RELOAD_MS               200u

#endif /* APP_CONFIG_H */
