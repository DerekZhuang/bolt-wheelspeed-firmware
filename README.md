# bolt wheel speed firmware

firmware for my wheel speed board on BOLT (VT electric motorcycle team). reads a hall sensor at each wheel and puts front + rear wheel speed on CAN for the dash, VCU (traction control) and the logger. motor controller doesnt broadcast rpm so this board is the only place wheel speed comes from

status: builds, unit tests pass, NOT run on hardware yet. rev 3 is laid out but not fabbed (dec 2026). keep this updated

board writeup: https://derekzhuang.github.io/projects/bolt-wheel-speed.html

## hardware (rev 3)

| | |
|---|---|
| mcu | STM32C092FBP6 (M0+, 48MHz, 128K flash, tssop20) |
| clock | internal HSI48, no crystal |
| sensors | 2x infineon TLE4922, open drain, powered off the protected 12V rail, pulled up to 3v3 on board |
| sensor 1 | J2, PA0, TIM2_CH1 |
| sensor 2 | J3, PA1, TIM2_CH2 (todo confirm in rev 3 schematic) |
| can | FDCAN1 on PA11/PA12, classic 500k |
| debug | swd PA13/PA14 + NRST on P1 |
| pcb | altium, 2 layer, 1.6 x 1.55 in |

## what it does

- TIM2 free running 32 bit @ 1MHz, input capture latches the count on every sensor edge so isr latency doesnt matter. ~5us digital filter on each input for spikes
- speed from time between edges, NOT counting edges in a window (way too coarse at low speed). averages whatever edges landed in the last 20ms, so lots of edges at speed, 1 full period when rolling slow
- drops to 0 smoothly when the wheel stops instead of freezing on the last number. once the gap since the last edge is longer than the avg period it reports the max the wheel could be doing. 500ms no edge = 0
- edges closer than 300 km/h allows = noise, dropped + flagged in the status byte
- one wheel at 0 while the other is >20 km/h for 3s -> SUSPECT bit (probably dead sensor)
- WHEEL_SPEED @ 100hz (front, rear, status, counter) and WHEEL_SPEED_DIAG @ 10hz (raw edge freq + counts for bench testing). details in [docs/can-messages.md](docs/can-messages.md), dbc in [docs/wheel_speed.dbc](docs/wheel_speed.dbc)
- recovers from bus-off by itself, waits 100ms between tries
- iwdg ~200ms resets the chip if the main loop hangs. frozen when the debugger halts

## todo before it goes on the bike

all placeholders in [app_config.h](firmware/WheelSpeedBoard/Core/Inc/app_config.h). UNCALIBRATED bit stays set in every frame until i set WS_PARAMS_ARE_PLACEHOLDERS to 0

- [ ] slot count of each ring (`WS_Sx_PULSES_PER_REV`), placeholder 40. diag frame counts it: note edge count, turn wheel exactly 1 rev, read again
- [ ] rolling circumference (`WS_Sx_CIRCUMFERENCE_MM`), placeholder 1885mm (600mm tire). measure w/ weight on it: mark tire, roll 1 turn, tape measure
- [ ] which input is front/rear (`WS_FRONT_SENSOR` / `WS_REAR_SENSOR`)
- [ ] real CAN ids from the cheat sheet, 0x710/0x711 are made up rn
- [ ] confirm sensor 2 is actually on PA1 in the rev 3 schematic
- [ ] can timing on HSI. HSI48 is only trimmed to ~1% from 0-85C (ST AN5857). sjw is maxed so it should handle ~1% if everything else is on a crystal but thats close to the edge. test on the real bus hot + cold, watch for error frames. crystal = hw fix if it ever acts up

## bench test (no bike)

1. 12V to the board, can adapter at 500k, 120 ohm at the far end
2. spin the ring w/ a drill in front of a sensor, watch WHEEL_SPEED_DIAG. freq steady, edge count climbing. try air gaps up to ~3mm
3. GLITCH bits flickering = noise getting thru, check air gap / harness / pullup

## build + flash

command line (tested w/ arm gcc 13.2, ubuntu 24.04):

```
make -C firmware/WheelSpeedBoard          # build/WheelSpeedBoard.elf .hex .bin
make -C firmware/WheelSpeedBoard flash    # needs STM32_Programmer_CLI + st-link
```

cubeide: File > Import > Existing Projects into Workspace > `firmware/WheelSpeedBoard/STM32CubeIDE`. project files are copied from the underglow project, havent opened them in cubeide yet. if import breaks just make a new STM32C092FBPx project and drop in Core/

no .ioc. init code follows the cubemx layout + USER CODE markers but its hand written. if i want cubemx later: HSI48, TIM2 IC on CH1+CH2 (psc 47, filter 15), FDCAN1 classic 500k, IWDG /32 reload 200, keep my code inside USER CODE blocks

## testing

- host unit tests (speed math + can packing), no board: `make -C test`. covers 2-250 km/h, timer wrap, decel/stop, noise rejection, accel, saturation, suspect logic, byte layout. built w/ asan + ubsan
- github actions runs the tests + firmware build every push
- hardware: nothing yet. add scope caps + can logs once the board exists. only real results

## generated vs written

- from ST, untouched: Drivers/ (HAL + CMSIS), system_stm32c0xx.c, startup file, syscalls.c, sysmem.c, stm32c0xx_hal_conf.h (only turned on IWDG). linker script + cubeide project files adapted from underglow
- written for this board: wheel_speed.c/.h, can_msgs.c/.h, app_config.h, init + app code in main.c, msp/it files, test/, dbc, docs. first draft by claude (AI). TODO update this once ive gone through it and changed stuff myself

keep this honest. reviewers can tell and it covers me in interviews

## layout

```
firmware/WheelSpeedBoard/   firmware (makefile + cubeide project)
  Core/Inc/app_config.h     every tunable: wheel, ring, can ids, timing
  Core/Src/wheel_speed.c    speed from capture timestamps (no HAL, unit tested)
  Core/Src/can_msgs.c       can frame packing (no HAL, unit tested)
  Core/Src/main.c           init, 100hz loop, can send, bus-off recovery
test/                       host unit tests
docs/                       can message spec + dbc
```

## credits / license

part of BOLT Electric @ VT. board + firmware by Ziheng "Derek" Zhuang. license todo, match underglow, ask the team if they want it restricted. ST drivers keep their own licenses in Drivers/
