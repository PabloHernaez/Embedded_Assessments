# Desarrollo del firmware

## Entorno

| Componente | Versión / revisión |
| --- | --- |
| Placa / target | NUCLEO-WL55JC / `nucleo_wl55jc/stm32wl55xx` |
| Zephyr | 4.4.2, commit `dccb09599635bdff17633fa7e9dab014b91dce90` |
| SDK / ARM GNU | 1.0.1 / 14.3.0 |
| Python / west | 3.12.10 / 1.5.0 |
| CMake / Ninja / DTC | 4.4.3 / 1.13.2 / 1.6.1 |

Cada uno instala Zephyr, el SDK y las herramientas en su equipo con estas
versiones. `.vscode/`, `scripts/` y las notas locales quedan fuera de Git.
Las diapositivas del curso citan «4.4.99», que es el número de la rama `main`
de desarrollo, no una versión publicada. El proyecto se fija en 4.4.2: con el
`main` de noviembre de 2026 no configura, porque allí la etiqueta
`stm32_lp_tick_source` ya no existe y la opción del timeout I2C se llama
`I2C_TRANSFER_TIMEOUT_MS`.

## Compilación

Desde `Proyecto_Final`, con el entorno de Zephyr activo (Windows o Ubuntu):

```sh
west build -p auto -b nucleo_wl55jc . -d build -- -DCONF_FILE=confs/prj_nucleo_wl55jc.conf -DDTC_OVERLAY_FILE=boards/nucleo_wl55jc.overlay
```

`-p always` regenera desde cero. Los ensayos y las pruebas de host están en
[tests/README.md](../tests/README.md).

## Estructura

| Ruta | Contenido | Responsable |
| --- | --- | --- |
| `include/` | Tipos (`model.h`) y las operaciones públicas | Compartido |
| `src/drivers` | MPU6050, Si7021 y LDR | David (D2) |
| `src/algorithms` | Calibración, movimiento, estimador y estadísticas (C puro) | David (D3/D4) |
| `src/acquisition` | Hilo de adquisición y publicación | David (D4) |
| `src/gps` | Hilo GPS y parser NMEA | Pablo (P1) |
| `src/telemetry` | Trama SIMU e informe legible | Pablo (P2) |
| `src/main.c`, `src/app` | Modos, estado, LED, salida UART; modo ECO (`eco.c`) y estados Stop (`power.c`) | Pablo (P3); ECO: David |

| Header | Operaciones |
| --- | --- |
| `acquisition_api.h` | `acquisition_snapshot_get`, `acquisition_stats_begin`, `acquisition_stats_end`, `acquisition_set_profile` |
| `gps_api.h` | `gps_snapshot_get`, `gps_set_standby` |
| `simu_frame.h` | `simu_frame_encode` |
| `human_report.h` | `human_report_format` |

## Configuración

`confs/prj_nucleo_wl55jc.conf` y `boards/nucleo_wl55jc.overlay`:

- LPUART1 (VCP) a 115200 solo para los reportes: sin consola, printk, logs
  ni banner; `src/build_checks.c` lo comprueba al compilar (GR5/SM6).
  TX con la API asíncrona de UART por DMA (DMAMUX canal 0, petición 22).
- USART1 a 9600 con RX en PB7 (pull-up) para el GPS; UART por interrupciones.
  TX en PB6 (D1) hacia el RX del GPS, para los comandos PMTK de standby.
- I2C2 a 100 kHz (PA12 SCL / PA11 SDA), timeout de 10 ms por transferencia
  y recuperación de bus por GPIO.
- ADC1 canal 5 (PB1), 12 bits, referencia interna, para el LDR. El `+` del
  divisor va a PB2 (A1, `light-power-gpios`): en ECO solo se alimenta al leer.
- INT del MPU6050 (DATA_RDY, pulso activo alto) en D8/PC2, flanco de subida.
  Sin ese cable la adquisición sigue sondeando cada 30 ms.
- RGB activo bajo en PB5/PB8/PB10; B1 de la placa.
- Temporizador del sistema LPTIM1 con el cristal LSE (32768 Hz), tickless a
  4096 ticks/s, y timeouts de 64 bits. Sigue contando en Stop. 100 ms son 410
  ticks: los periodos salen un 0,1 % largos (TEST cada 2002 ms, SIMU 100/101 ms).
- `CONFIG_PM=y` con Stop2 deshabilitado en el overlay; `src/app/power.c` solo
  permite Stop0/Stop1 en ECO-ESTACIONARIO.
- `task_wdt` con IWDG de respaldo (2 s), `hwinfo` para la causa de reinicio.
- `printf` con coma flotante de picolibc para los formatos.

## Decisiones y limitaciones

- **Bajo consumo (GR6).** En TEST, NORMAL y SIMU no hay esperas activas: los
  hilos bloquean en el pin INT del MPU, un timer o una cola y el idle ejecuta
  WFI (TX por DMA, Si7021 sin hold); la adquisición despierta solo cuando hay
  muestra nueva, el sensor de temperatura del MPU está apagado y el calentador
  del Si7021 también; no hay hilo de logs. Ahí la CPU no entra en Stop: la RX
  del GPS por USART1 no despierta del Stop y se perderían bytes.
- **Modo ECO (ADVANCED).** Cuarto modo de B1, después de SIMU. En ACTIVO el LED
  destella en lugar de quedar fijo y el LDR solo se alimenta al leer; tras 10 s
  en IDLE con la IMU calibrada pasa a ESTACIONARIO: GPS en standby, IMU solo
  acelerómetro a 10 Hz (`imu_set_low_power`) y, con el GPS ya callado 2 s, CPU
  en Stop1. Despierta al cambiar la aceleración más de 0,5 m/s² respecto a la de
  entrada, con PROBLEM o con la IMU inválida. Al salir de ECO todo vuelve a ser
  como en los otros modos. Medido con el FNB58 en el USB (toda la placa):
  90,0–90,9 mA fuera de ECO, 88,7 mA en ACTIVO y 59,95 mA en ESTACIONARIO
  (−33 a −34 %), [ensayo](../tests/board/eco/README.md).
- **Orientación y navegación.** Un solo marco: los ejes del sensor al terminar la
  calibración. `q` empieza en identidad (SR4) y se integra con Euler; la aceleración
  se rota con `q` y se le resta `g0`, la gravedad medida en reposo. Z es altura si
  la placa arranca nivelada ([DEC-D3-02](D3_ESTIMACION.md)).
- **Deriva.** Velocidad y posición se integran sin corrección (FLAGS 0x0040)
  y el yaw no tiene referencia absoluta (0x0080). Con el diseño anterior, en
  600 s en reposo: |v| = 284 m/s, |p| = 55,6 km. Con el actual: 0,26 m a 10 s,
  42 m a 60 s y 73,7 km a 600 s ([D3](D3_ESTIMACION.md)). Mucho mejor en los
  primeros minutos; a 10 min la domina el sesgo residual del giro.
- **Reposo y temperatura.** El offset del acelerómetro cambia con la
  temperatura (|a| en reposo 9,85 m/s² a 21 °C y 10,28 a 12 °C), así que la
  calibración y el detector de movimiento juzgan el reposo por estabilidad
  del módulo y del giro, no contra g ([DEC-D3-03](D3_ESTIMACION.md)).
- **LDR.** Referencias medidas con el montaje actual (3,3 V, sin pull-down
  de 47 kΩ); hay que repetirlas si cambia el montaje. No mide lux.
- **Recuperación de la IMU.** Tras 3 errores seguidos o 500 ms sin muestra
  nueva se recupera el bus y se reinicializa, como mucho una vez por
  segundo, conservando sesgo, g0 y trayectoria. El Si7021 se revalida tras
  cualquier error del bus compartido.
- **Standby del GPS.** `gps_set_standby` pide `$PMTK161,0` o despertarlo
  (`$PMTK000`); el hilo GPS envía el comando y lo repite, como mucho cada
  1,5 s, mientras lo que llega por NMEA no coincida con lo pedido. En standby
  `GpsSnapshot.standby` evita que el silencio cuente como enlace perdido. El
  módulo conserva el standby aunque el micro se reinicie: si calla 3 s sin
  haberlo pedido, se despierta.
- **Impactos.** No se detectan: «impact/crash detection» es una de las
  ampliaciones ADVANCED de la guía y la asignada al grupo es ECO. El flag
  0x0010 de la trama SIMU queda siempre a 0.

## Pendientes

- Soltar el MPU6050 en ECO-ACTIVO (en ESTACIONARIO y en TEST ya está ensayado).
- Revisión cruzada de los cambios de simplificación (D1–D4 por Pablo, P1–P3 por David).
- Reproducir el build en el segundo equipo con Zephyr 4.4.2.
