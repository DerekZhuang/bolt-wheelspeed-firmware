/**
 * @file    app_config.h
 * @brief   Every number the wheel speed firmware depends on, in one place.
 *
 * Values marked PLACEHOLDER are not measured yet. Change them here, rebuild,
 * and clear WS_PARAMS_ARE_PLACEHOLDERS so the CAN status bit stops warning
 * the dash and VCU that the speeds are not calibrated.
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* -------------------------------------------------------------------------
 * Board pinout (Rev 3, STM32C092FBP6, TSSOP20)
 *   Sensor 1  J2  PA0  TIM2_CH1  (AF3)
 *   Sensor 2  J3  PA1  TIM2_CH2  (AF3)
 *   CAN RX        PA11 FDCAN1_RX (AF4)
 *   CAN TX        PA12 FDCAN1_TX (AF4)
 *   SWDIO/SWCLK   PA13 / PA14
 * ------------------------------------------------------------------------- */

/* -------------------------------------------------------------------------
 * Wheel and target ring
 * ------------------------------------------------------------------------- */

/* 1 while any value below is still a placeholder. Sets WS_STATUS_UNCALIBRATED
 * in every WHEEL_SPEED frame. */
#define WS_PARAMS_ARE_PLACEHOLDERS   1

/* Rolling circumference in mm and pulses per wheel revolution (slots or teeth
 * on the target ring), per sensor input.
 * PLACEHOLDER: 600 mm tire (1885 mm around) and a 40-slot ring, the same
 * assumption as the November design rationale. Replace with the measured
 * ring. The diagnostic frame's edge counter gives the slot count directly:
 * turn the wheel exactly one revolution by hand and read the change. */
#define WS_S1_CIRCUMFERENCE_MM       1885u   /* PLACEHOLDER */
#define WS_S1_PULSES_PER_REV         40u     /* PLACEHOLDER */
#define WS_S2_CIRCUMFERENCE_MM       1885u   /* PLACEHOLDER */
#define WS_S2_PULSES_PER_REV         40u     /* PLACEHOLDER */

/* Which input is on which wheel. PLACEHOLDER: confirm against the harness. */
#define WS_FRONT_SENSOR              WS_SENSOR_1
#define WS_REAR_SENSOR               WS_SENSOR_2

/* -------------------------------------------------------------------------
 * Speed measurement
 * ------------------------------------------------------------------------- */

/* TIM2 counts at 1 MHz (48 MHz / 48), so captures are in microseconds.
 * The counter is 32-bit and wraps every 71.6 minutes, which the math handles. */
#define WS_TIMER_HZ                  1000000u

/* Speed is averaged over the edges seen in this window (at least one period).
 * Shorter reacts faster, longer smooths uneven slot spacing. */
#define WS_AVG_WINDOW_US             20000u

/* No edge for this long means the wheel has stopped and the speed reads 0.
 * With the placeholder ring this is about 0.34 km/h. */
#define WS_STOP_TIMEOUT_US           500000u

/* Edges closer together than this speed allows are treated as noise and
 * dropped (chatter on a slot edge, EMI). Physically impossible for the bike. */
#define WS_MAX_SPEED_KMH             300u

/* A wheel reading 0 while the other reads at least this fast, for at least
 * this long, gets its SUSPECT bit. Advisory only: a wheelie or a locked wheel
 * can do this too, so the speed is still sent as measured. */
#define WS_SUSPECT_OTHER_KMH         20u
#define WS_SUSPECT_TIME_MS           3000u

/* -------------------------------------------------------------------------
 * CAN
 * ------------------------------------------------------------------------- */

/* 500 kbit/s classic CAN, the same rate as the team's CAN-Sim test bench. */
#define CAN_BITRATE                  500000u

/* FDCAN kernel clock is PCLK = 48 MHz (HSI48, no crystal).
 * 48 MHz / 1 / (1 + 83 + 12) = 500 kbit/s, sample point 84/96 = 87.5 %.
 * SJW is set equal to TSEG2, the most resync range this timing allows,
 * because the internal oscillator is only trimmed to about 1 %. */
#define CAN_KERNEL_CLOCK_HZ          48000000u
#define CAN_NOMINAL_PRESCALER        1u
#define CAN_NOMINAL_TSEG1            83u
#define CAN_NOMINAL_TSEG2            12u
#define CAN_NOMINAL_SJW              12u

#if (CAN_KERNEL_CLOCK_HZ / (CAN_NOMINAL_PRESCALER * (1u + CAN_NOMINAL_TSEG1 + CAN_NOMINAL_TSEG2))) != CAN_BITRATE
#error "CAN bit timing does not give CAN_BITRATE"
#endif

/* PLACEHOLDER IDs: not in the team's CAN cheat sheet yet. Chosen next to the
 * other team-built boards (GPCM 0x700, PDU 0x701 to 0x706) and clear of the
 * BMS (0x6B0 to 0x6B4) and motor controller (0x0A0 to 0x0C2) IDs that
 * CAN-Sim lists. Get real IDs assigned before this goes on the bike. */
#define CAN_ID_WHEEL_SPEED           0x710u
#define CAN_ID_WHEEL_SPEED_DIAG      0x711u

#define CAN_WHEEL_SPEED_PERIOD_MS    10u     /* 100 Hz */
#define CAN_DIAG_EVERY_N_FRAMES      10u     /* 10 Hz  */

/* After a bus-off, wait this long before starting the recovery sequence so a
 * shorted or unpowered bus is not hammered. */
#define CAN_BUSOFF_RETRY_MS          100u

/* -------------------------------------------------------------------------
 * Watchdog
 * ------------------------------------------------------------------------- */

/* IWDG runs from the ~32 kHz LSI: /32 prescaler gives ~1 kHz, so the reload
 * value is roughly in ms. The main loop refreshes it every pass. */
#define IWDG_RELOAD_MS               200u

#endif /* APP_CONFIG_H */
