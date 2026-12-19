# BOLT Wheel Speed Board Firmware

Firmware for the wheel speed sensor board on BOLT Electric's (Virginia Tech) electric motorcycle. The board reads a Hall effect speed sensor at each wheel and puts front and rear wheel speed on the bike's CAN bus for the dash, the VCU (traction control) and the data logger. The motor controller does not broadcast motor RPM, so this board is where wheel speed comes from.

> Status: firmware written, builds, and passes host unit tests. Not yet run on hardware: Rev 3 of the board is laid out but not fabricated (Dec 2026). Update this line every time it changes.

Board write-up with layouts and design notes: [derekzhuang.github.io/projects/bolt-wheel-speed.html](https://derekzhuang.github.io/projects/bolt-wheel-speed.html)

## Hardware (Rev 3)

| Item | Detail |
|---|---|
| MCU | STM32C092FBP6 (Cortex-M0+, 48 MHz, 128 KB flash, TSSOP20) |
| Clock | Internal HSI48, no crystal |
| Sensors | 2x Infineon TLE4922 active Hall speed sensors, open-drain output, powered from the protected 12 V rail, pulled up to 3.3 V on the board |
| Sensor 1 | J2, PA0, TIM2_CH1 |
| Sensor 2 | J3, PA1, TIM2_CH2 (TODO: confirm against the Rev 3 schematic) |
| CAN | FDCAN1 on PA11/PA12, classic CAN at 500 kbit/s |
| Debug | SWD (PA13/PA14) and NRST on P1 |
| PCB | Altium Designer, 2 layers, 1.6 x 1.55 in |

## What the firmware does

- **Timestamps every sensor edge in hardware.** TIM2 runs as a free 32-bit counter at 1 MHz and latches the count on each edge (input capture), so the measurement does not depend on interrupt latency. A 5 us digital filter on each input rejects short spikes.
- **Measures speed from the time between edges**, not by counting edges in a fixed window, which is too coarse at low speed. Each update averages the edges from the last 20 ms, so it uses many edges at speed and one full period when rolling slowly.
- **Falls to zero smoothly when the wheel stops** instead of freezing on the last value: once the gap since the last edge is longer than the average period, it reports the most the wheel could be doing. After 500 ms with no edge it reads 0.
- **Drops impossible edges.** Edges closer together than 300 km/h allows are counted as noise and flagged in the status byte.
- **Flags a likely dead sensor.** If one wheel reads 0 while the other has been above 20 km/h for 3 s, its SUSPECT bit is set.
- **Sends WHEEL_SPEED at 100 Hz** (front, rear, status, rolling counter) and **WHEEL_SPEED_DIAG at 10 Hz** (raw edge frequency and edge counts for bench testing). See [docs/can-messages.md](docs/can-messages.md) and the DBC in [docs/wheel_speed.dbc](docs/wheel_speed.dbc).
- **Recovers from CAN bus-off on its own**, waiting 100 ms before each attempt.
- **Independent watchdog** (about 200 ms) resets the chip if the main loop stops. It is frozen while the debugger has the core halted.

## Before it goes on the bike

Every value below is a placeholder in [`app_config.h`](firmware/WheelSpeedBoard/Core/Inc/app_config.h). The UNCALIBRATED bit stays set in every frame until `WS_PARAMS_ARE_PLACEHOLDERS` is cleared.

- [ ] **Slot count of each target ring** (`WS_Sx_PULSES_PER_REV`). Placeholder: 40. The DIAG frame counts it for you: note the edge count, turn the wheel exactly one revolution, read it again.
- [ ] **Rolling circumference of each tire** (`WS_Sx_CIRCUMFERENCE_MM`). Placeholder: 1885 mm (600 mm tire). Measure it rolling under load: mark the tire, roll one turn, measure the distance.
- [ ] **Which input is front and which is rear** (`WS_FRONT_SENSOR`, `WS_REAR_SENSOR`).
- [ ] **CAN IDs** from the team CAN cheat sheet. Placeholders: 0x710 and 0x711.
- [ ] **CAN timing on the internal oscillator.** HSI48 is factory trimmed to about 1 % between 0 and 85 °C (ST AN5857). The bit timing here uses the widest resync jump it can, which tolerates roughly 1 % if the other nodes run on crystals. That is close to the limit, so run it on the real bus hot and cold and watch for error frames. A crystal is the hardware fix if it ever misbehaves.

## Bench test without the bike

1. Power the board from 12 V and connect a CAN adapter at 500 kbit/s with a 120 ohm terminator at the far end.
2. Spin the target ring with a drill in front of a sensor and watch WHEEL_SPEED_DIAG. The frequency should be steady and the edge count should climb. Try air gaps up to about 3 mm.
3. A flickering FRONT_GLITCH or REAR_GLITCH bit means noise is getting through: check the air gap, the harness and the pull-up.

## Build and flash

**Command line** (tested with Arm GNU Toolchain 13.2 on Ubuntu 24.04):

```
make -C firmware/WheelSpeedBoard          # build/WheelSpeedBoard.elf, .hex, .bin
make -C firmware/WheelSpeedBoard flash    # needs STM32_Programmer_CLI and an ST-LINK
```

**STM32CubeIDE:** File > Import > Existing Projects into Workspace, and pick `firmware/WheelSpeedBoard/STM32CubeIDE`. The project files were adapted from the underglow board's project and have not been opened in CubeIDE yet. If the import fails, make a new STM32C092FBPx project and add the files in `Core/`.

There is no `.ioc` file. The init code follows CubeMX's layout and `USER CODE` markers, but it was written by hand. If CubeMX is needed later, recreate the settings (HSI48, TIM2 input capture on CH1 and CH2 with prescaler 47 and filter 15, FDCAN1 classic 500k, IWDG /32 reload 200) and keep the code inside the `USER CODE` blocks.

## Testing

- **Host unit tests** for the speed math and CAN packing, run on a PC with no board: `make -C test`. They cover constant speeds from 2 to 250 km/h, the 32-bit timer wrapping, deceleration and stop, noise rejection, acceleration, saturation, the SUSPECT logic and the byte layout. Built with AddressSanitizer and UndefinedBehaviorSanitizer.
- **GitHub Actions** runs the unit tests and the firmware build on every push.
- **On hardware:** nothing yet. TODO: add scope captures and CAN logs once the board exists. Only list results you actually have.

## What is generated and what is written for this project

- From ST (unchanged): `Drivers/` (HAL and CMSIS), `system_stm32c0xx.c`, the startup file, `syscalls.c`, `sysmem.c`, `stm32c0xx_hal_conf.h` (IWDG enabled). Linker script and CubeIDE project files adapted from the underglow project.
- Written for this board: `wheel_speed.c/.h`, `can_msgs.c/.h`, `app_config.h`, the init and application code in `main.c`, the MSP and interrupt files, `test/`, the DBC and the docs. Drafted with an AI assistant (Claude). TODO: update this line once you have reviewed and changed it.

State this plainly. Reviewers can tell, and it protects you in interviews.

## Repo layout

```
firmware/WheelSpeedBoard/   Firmware (Makefile and STM32CubeIDE project)
  Core/Inc/app_config.h     Every tunable value: wheel, ring, CAN IDs, timing
  Core/Src/wheel_speed.c    Speed from capture timestamps (no HAL, unit tested)
  Core/Src/can_msgs.c       CAN frame packing (no HAL, unit tested)
  Core/Src/main.c           Peripheral init, 100 Hz loop, CAN send, bus-off recovery
test/                       Host unit tests
docs/                       CAN message spec and DBC
```

## Credits and license

Part of BOLT Electric at Virginia Tech. Board and firmware by Ziheng "Derek" Zhuang. License: TODO (match the underglow repo; ask the team if they want it restricted). ST's drivers keep their own licenses in `Drivers/`.
