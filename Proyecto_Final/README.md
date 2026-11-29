# Drone tracker

Firmware for a drone tracking and telemetry node on the NUCLEO-WL55JC board,
built on Zephyr 4.4.2. It reads a GPS receiver, an MPU6050 IMU, a light sensor
and a Si7021 temperature and humidity sensor, estimates attitude, velocity and
position, decides whether the drone is idle, flying or in trouble, and sends the
result over the ST-LINK virtual COM port. The user button B1 selects one of four
modes: TEST, NORMAL, SIMU and ECO.

## Hardware

| Part | Interface | Pins |
| --- | --- | --- |
| Adafruit Ultimate GPS v3 (PA6H, MTK3339) | USART1, 9600 8N1 | GPS TX to PB7/D0 (USART1 RX); GPS RX to PB6/D1 (USART1 TX, used for PMTK commands); VIN at 5 V |
| MPU6050 accelerometer and gyroscope | I2C2 at 100 kHz, address 0x68 | SCL PA12, SDA PA11; INT (DATA_RDY) to PC2/D8 |
| Si7021 temperature and humidity | I2C2, address 0x40 | Shares the bus with the MPU6050 |
| KY-018 light sensor (LDR divider) | ADC1 channel 5, 12 bits | Signal to PB1/A0; supply (`+`) to PB2/A1, driven as a GPIO |
| RGB LED, active low | GPIO | Red PB5, green PB8, blue PB10 |
| User button B1 | GPIO (on board) | Mode selection |
| Output | LPUART1, 115200 8N1 | ST-LINK virtual COM port |

If a sensor holds SDA low, the I2C bus is released with nine SCL pulses and a
STOP condition. Without the INT wire the acquisition thread still works by
polling every 30 ms.

## Operating modes

B1 cycles TEST, NORMAL, SIMU, ECO and back to TEST. A mode change waits for the
current transmission to finish.

| Mode | Output | LED |
| --- | --- | --- |
| TEST | Readable report every 2 s: sensors, navigation, GPS, warnings, reset cause and watchdog state | Blue |
| NORMAL | Readable report every 5 s plus statistics over the last closed 30 s window | Green (IDLE), yellow (FLYING), red (PROBLEM) |
| SIMU | One `$SIMU1` frame every 100 ms and nothing else | Cyan |
| ECO | Readable report every 10 s and on each sub-state change, with the active power-saving measures | Magenta flash every 2 s (ACTIVE) or 10 s (STATIONARY); red flash on PROBLEM |

NORMAL statistics give the mean, minimum, maximum and sample count of light,
temperature, relative humidity, acceleration magnitude and angular rate
magnitude. Windows are `[t0, t0 + 30 s)` and restart when NORMAL is entered.

## Tracker state

The state is one of IDLE, FLYING and PROBLEM. PROBLEM has priority over the
other two.

- **PROBLEM** when a fault persists. After a 10 s start-up grace period:
  - no valid IMU sample for 250 ms, or IMU calibration still pending;
  - no valid light or Si7021 reading for 10 s;
  - no NMEA sentence for 10 s, unless the GPS was put in standby on purpose.

  The tracker leaves PROBLEM after 2 s without any of these causes. A missing
  GPS fix is not a fault: it only sets a flag.
- **FLYING** when motion is confirmed: for 300 ms, the acceleration magnitude
  differs from the resting value by more than 0.8 m/s², or the angular rate
  exceeds 8 °/s.
- **IDLE** again after 2 s with an angular rate under 3 °/s and a stable
  acceleration magnitude (variation under 0.3 m/s²). Rest is judged by
  stability rather than against 9.81 m/s², because the MPU6050 accelerometer
  offset drifts with temperature (about 10.28 m/s² at rest at 12 °C and 9.85
  at 21 °C on this board).

| Flag | Meaning |
| --- | --- |
| 0x0001 | IMU data invalid, saturated or older than 250 ms |
| 0x0002 | No GPS fix, or the last fix is older than 3 s |
| 0x0004 | Light reading invalid or clipped to the calibration range |
| 0x0008 | Si7021 reading invalid |
| 0x0010 | Impact detected (not implemented, always 0) |
| 0x0020 | IMU calibration pending |
| 0x0040 | Position is inertial only (always set) |
| 0x0080 | Yaw has no absolute reference (always set) |

## Architecture

Three threads, each with its own `task_wdt` channel. The hardware IWDG (2 s)
covers a failure of `task_wdt` itself.

| Thread | Priority | Woken by | Work |
| --- | --- | --- | --- |
| Acquisition (`src/acquisition`) | 3 | MPU6050 INT (50 Hz), at most every 30 ms | IMU at 50 Hz; light and Si7021 every 2 s; calibration, motion detection, navigation and NORMAL statistics |
| Main (`src/main.c`, `src/app`) | 4 | `k_timer` every 100 ms | B1 and modes, tracker state, ECO sub-state, LED, output on LPUART1 |
| GPS (`src/gps`) | 5 | NMEA line from the UART ISR (`k_msgq`), at most every 1 s | Checksum, GGA parsing, link and fix tracking, UTC; GPS standby |

- Threads share data only through copies (`acquisition_snapshot_get`,
  `gps_snapshot_get`), each protected by the owning service's mutex.
- Drivers (`src/drivers`) are written for this project on top of the Zephyr
  I2C, ADC and GPIO APIs. Output formats (`src/telemetry`) are pure functions.
- Output is sent with the asynchronous UART API over DMA. Production builds
  have no console, `printk` or logging; `src/build_checks.c` fails the build if
  any of them is enabled.
- The system timer is LPTIM1 clocked by the 32.768 kHz LSE crystal (4096 ticks
  per second, tickless), so time keeps running in Stop mode.

### Sensors and navigation

- The MPU6050 runs at ±4 g and ±500 °/s, 50 Hz output with a 20 Hz digital low
  pass filter and its temperature sensor off. Accelerometer offset and scale
  were measured in six orientations and are corrected in software.
- At start-up the board must stay still for 100 consecutive samples (2 s): the
  mean angular rate becomes the gyroscope bias and the mean acceleration
  becomes the reference gravity `g0`.
- Attitude is a quaternion integrated from the gyroscope. Acceleration is
  rotated into the start-up frame, `g0` is subtracted and the result is
  integrated twice into velocity and position. There is no external
  correction, so position drifts and flag 0x0040 is always set.
- The Si7021 is triggered without clock stretching (`0xF5`) and read 40 ms
  later; temperature comes from the same measurement (`0xE0`).
- Light is reported as a percentage between two calibrated ADC codes (dark
  4062, bright 128). It is a relative value, not lux.
- After 3 consecutive IMU errors, or 500 ms without a new sample, the bus is
  recovered and the MPU6050 re-initialised, at most once per second, keeping
  bias, `g0` and trajectory.

## ECO mode

ECO is the fourth mode. It lowers consumption while the drone is not moving and
returns to full operation as soon as it moves.

| Sub-state | Entered when | Measures |
| --- | --- | --- |
| ACTIVE | On entering ECO, and on any wake-up | LED flashes instead of staying on; the LDR divider is powered only during each reading |
| STATIONARY | 10 s in IDLE with a valid, calibrated IMU; the acceleration at that moment is stored as reference | GPS in standby (`$PMTK161,0`); MPU6050 accelerometer only at 10 Hz, gyroscope in standby on the internal oscillator; acquisition waits up to 150 ms per sample; CPU allowed into Stop1 once the GPS has been silent for 2 s |

- Wake-up from STATIONARY: the acceleration vector moves more than 0.5 m/s²
  from the reference (about 3° of tilt), the tracker enters PROBLEM, or the IMU
  becomes invalid. The GPS is woken with `$PMTK000`.
- The GPS thread re-sends a command, at most every 1.5 s, until the NMEA stream
  agrees with the requested state. The module keeps its standby across an MCU
  reset, so if it stays silent for 3 s without standby having been requested,
  it is woken.
- While the GPS is in standby by request, its silence does not count as a lost
  link.
- Stop1 is only allowed in STATIONARY. In the other modes and in ACTIVE the
  idle thread uses WFI only, because USART1 cannot wake the CPU from Stop and
  GPS bytes would be lost.
- Leaving ECO with B1 restores every setting.

Current drawn by the whole board from USB (Nucleo with ST-LINK, sensors, LED and
GPS), measured with a FNIRSI FNB58 at 100 samples per second:

| Condition | Outside ECO | ECO ACTIVE | ECO STATIONARY | Saving |
| --- | --- | --- | --- | --- |
| Indoors, no GPS fix, 20 °C | 90.0–90.9 mA | 88.7 mA | 59.95 mA (298.5 mW) | −33 to −34 % |
| Outdoors, GPS fix, 11–14 °C | 92.3 mA (TEST) | 96.8 mA | 59.58 mA (297.4 mW) | −35 % |

In STATIONARY the CPU spends 96–97 % of the time in Stop1. Outside STATIONARY
the GPS dominates: searching for satellites costs 5–7 mA more than holding a
fix. After waking with a fix, the GPS reports a new position after about 8 s.
The full measurement log is in [tests/board/eco](tests/board/eco/README.md).

## Output formats

### SIMU frame

221 bytes including `\r\n`, fixed width, one frame every 100 ms:

```
$SIMU1,SEQ,TMS,GF,SAT,LAT,LON,ALT,X,Y,Z,VX,VY,VZ,ROLL,PITCH,YAW,AX,AY,AZ,GX,GY,GZ,LIGHT,TEMP,HUM,STATE,FLAGS*CS
```

| Field | Content |
| --- | --- |
| SEQ, TMS | Frame counter and uptime in ms |
| GF, SAT | GPS fix (0/1) and satellites in use |
| LAT, LON, ALT | Last GPS position in degrees and metres |
| X, Y, Z / VX, VY, VZ | Inertial position (m) and velocity (m/s) in the start-up frame |
| ROLL, PITCH, YAW | Attitude in degrees (ZYX) |
| AX, AY, AZ / GX, GY, GZ | Acceleration (m/s²) and angular rate (°/s) |
| LIGHT, TEMP, HUM | Light (%), temperature (°C), relative humidity (%) |
| STATE, FLAGS | `IDLE____`, `FLYING__` or `PROBLEM_`, and the flags in hex |
| CS | XOR of every character between `$` and `*` |

Without a fix, GF is 0, SAT is 00 and the last known position is kept (zeros if
there was never one). NaN and infinite values are written as zero, and values
outside a field's range are clamped to its limit.

### Readable reports

TEST, NORMAL and ECO print fixed-column ASCII blocks (about 1.2–1.5 KB). Values
that were never measured are shown as `N/D`. A report that finds the UART still
busy with the previous one waits for the next 100 ms slot instead of being
dropped.

## Building and flashing

Requirements: Zephyr 4.4.2, Zephyr SDK 1.0.1, west 1.5 and CMake 3.20 or newer.
The Zephyr development branch (4.4.99) does not configure this project: it no
longer has the `stm32_lp_tick_source` node label and renamed the I2C timeout
option.

From this folder, with the Zephyr environment active:

```sh
west build -p auto -b nucleo_wl55jc . -d build -- -DCONF_FILE=confs/prj_nucleo_wl55jc.conf -DDTC_OVERLAY_FILE=boards/nucleo_wl55jc.overlay
west flash -d build
```

Then open the ST-LINK virtual COM port at 115200 8N1, or connect DroneSIMU to it
and select SIMU with B1.

## Tests

Host tests cover the pure C modules and the acquisition logic with the driver
and the clock replaced by fakes:

```sh
cmake -S tests/host -B build-host
cmake --build build-host --config Debug
ctest --test-dir build-host -C Debug --output-on-failure
```

There are ten suites: motion detection, estimator, IMU acquisition and
calibration, Si7021 acquisition, statistics, NMEA parser, SIMU frame, readable
reports, tracker state and ECO sub-states.

Board tests in `tests/board` are separate Zephyr applications that reuse the
production sources (light calibration, GPS, acquisition, watchdog, stack
margins). Their captures and the consumption measurements are kept in each
test's `results` folder. The scripts in `tests/tools` check SIMU frames with
DroneSIMU's own parser, read stack usage over SWD and convert FNB58 recordings.

## Repository layout

```
boards/           Devicetree overlay (pins, UARTs, I2C, ADC, LPTIM, Stop states)
confs/            Kconfig for production
include/          Shared data model and public service interfaces
src/acquisition/  Acquisition thread: IMU, light, Si7021, publication
src/algorithms/   Calibration, motion detection, estimator, statistics
src/app/          Modes, tracker state, ECO sub-states, power states, LED, output
src/drivers/      MPU6050, Si7021 and LDR drivers
src/gps/          GPS thread and NMEA parser
src/telemetry/    SIMU frame and readable reports
tests/host/       Host test suites
tests/board/      Board test applications and recorded evidence
tests/tools/      Capture and analysis scripts
docs/             Development notes and design decisions (in Spanish)
```

## Limitations

- Position and velocity come from integrating acceleration and drift quickly
  (tens of metres after one minute at rest). The GPS position is reported but
  not fused into the estimate.
- Yaw has no absolute reference and drifts slowly with the residual gyroscope
  bias.
- The light value is relative to the calibration of this particular mounting.
- Impact detection is not implemented; flag 0x0010 is always 0.
- Consumption figures include the ST-LINK and the sensor boards' power LEDs, so
  only differences between states are meaningful.

## Further documentation

- [Development notes: environment, configuration, decisions](docs/README_DESARROLLO.md)
- [Attitude and navigation estimate](docs/D3_ESTIMACION.md)
- [Tests and recorded evidence](tests/README.md)
