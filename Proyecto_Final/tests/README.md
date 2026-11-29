# Ensayos

## Host (sin placa)

Código C puro y módulos de adquisición con el driver y el reloj simulados.
Desde `Proyecto_Final`:

    cmake -S tests/host -B build-host
    cmake --build build-host --config Debug
    ctest --test-dir build-host -C Debug --output-on-failure

| Suite | Qué comprueba |
| --- | --- |
| `test_motion.c` | Confirmación de movimiento (300 ms) y reposo (2 s), histéresis, cancelación y reposo estable lejos de g (offset por temperatura) que pasa a ser la referencia. |
| `test_estimator.c` | Reposo con la placa inclinada sin deriva (resta de g0), giros de 90° en cada eje y su composición, Euler explícito (p = 0,49 m tras 1 s a 1 m/s²) y dt = 0. |
| `test_acquisition_imu.c` | Calibración (100 muestras: sesgo y g0 como medias; vale un \|a\| estable lejos de g), NO_NEW, errores, saturación, huecos > 50 ms, navegación con dt reales desde una postura inclinada y recuperación (3 errores o 500 ms sin muestra → reinicio, máx. 1/s, sin perder sesgo, g0 ni trayectoria). |
| `test_acquisition_environment.c` | Cadencia de 2 s, 40 ms desde el final de F5, retención del par, revalidación tras fallos y tras un error de bus de la IMU (regresión Si7021 del 03/11). |
| `test_statistics.c` | Ventanas `[t0, t1)` en ms, cierre a los 30 s exactos, valores repetidos, n = 0, cierre sin muestras y begin/end. |
| `test_nmea.c` | Parser NMEA puro (`src/gps/nmea.c`): checksum, GGA con fix, GP/GN, hemisferios S/W, sin fix con campos vacíos, campos corruptos ignorados y frases que no son GGA. |
| `test_simu_frame.c` | Vector oficial del enunciado (XOR 3F), sin fix, valores fuera de rango, NaN y TMS de 11 cifras. |
| `test_human_report.c` | Informes TEST/NORMAL/ECO: avisos y causa de reinicio en texto, N/D, tabla de estadísticas, bloque ECO y falta de espacio. |
| `test_tracker_status.c` | Flags, gracias iniciales, prioridad de PROBLEM, recuperación tras 2 s y GPS en standby sin PROBLEM. |
| `test_eco.c` | Subestados de ECO: 10 s en IDLE para ESTACIONARIO, racha que se reinicia, IMU sin calibrar o inválida, despertar por \|a − a_ref\| > 0,5 m/s² o PROBLEM, y salida de ECO. |

Las suites de formato también se han ejecutado en `qemu_cortex_m3` con
picolibc (el `printf` que usa la placa).

## Placa

Cada ensayo es una aplicación aparte que reutiliza las fuentes reales y abre
consola en LPUART1 (115200 8N1). Producción no la tiene.

| Ensayo | Comando | Para qué |
| --- | --- | --- |
| `board/light` | `west build -b nucleo_wl55jc tests/board/light -d build-light` | Códigos ADC brutos del LDR para calibrar (`capturar_ldr.py`). |
| `board/gps` | `west build -b nucleo_wl55jc tests/board/gps -d build-gps` | Servicio GPS real: enlace, fix, posición y UTC cada segundo. |
| `board/watchdog` | `west build -b nucleo_wl55jc tests/board/watchdog -d build-wdt -- -DWDT_CASE=acquisition` | Firmware de producción más un bloqueo de un hilo a los 10 s: comprueba el reinicio por `task_wdt` y por el IWDG ([resultados](board/watchdog/README.md)). |
| `board/stacks` | Producción con `-DEXTRA_CONF_FILE=tests/board/stacks/stacks.conf` y `tests/tools/read_stacks.py` | Margen real de cada pila leído por SWD con el firmware en marcha ([resultados](board/stacks/README.md)). |
| `board/acquisition` | `west build -b nucleo_wl55jc tests/board/acquisition -d build-acquisition` | Servicio de adquisición real con un observador de snapshots y órdenes `b`/`e` de sesión. |

## Consumo

Medidor USB FNIRSI FNB58 entre el PC y la Nucleo: mide toda la placa (ST-LINK
incluido), así que valen las diferencias entre estados, no el valor absoluto.
Su software guarda las grabaciones en `.cfn`; `tests/tools/cfn_to_csv.py` las
pasa a CSV (V, mA, mW, mAh) y promedia los tramos que se le indiquen:

    python tests/tools/cfn_to_csv.py medida.cfn --window 20:60 --window 75:128

Con `--seconds-csv` y `--svg` guarda la media de cada segundo y una gráfica con
los tramos sombreados.

Modo ECO, medido el 28/11/2026 ([ensayo completo](board/eco/README.md)):

| Estado | Fuera de ECO | ECO-ACTIVO | ECO-ESTACIONARIO |
| --- | --- | --- | --- |
| Corriente USB (toda la placa) | 90,0–90,9 mA | 88,7 mA | 59,95 mA (−33 a −34 %) |
| Potencia | 447–451 mW | 440 mW | 298,5 mW |

## Evidencia registrada

| Registro | Contenido |
| --- | --- |
| [Deriva D3](../docs/D3_ESTIMACION.md) y `board/sensors/results/` (firmware de ensayo retirado) | 600 s en reposo: \|v\| = 284,24 m/s y \|p\| = 55 567,65 m al final; giro de 90° en Z; orientación relativa. |
| [GPS con fix en DroneSIMU](board/gps/results/GPS_con_fix_DroneSIMU_20261129.png) | Captura de DroneSIMU en SIMU, 29/11/2026: `fix=1, sats=06`, tramas válidas sin errores de parser ni timeout. Latitud y longitud recortadas a un decimal. |
| [Calibración LDR](board/light/results/Calibracion_LDR_20261102.md) | Referencias 4062 (oscuridad) y 128 (linterna a 5 cm), 3,3 V sin pull-down. |
| [Ensayo D4](board/acquisition/results/Ensayo_D4_20261102.md) | Arranque, movimiento, luz, sesiones y ausencia/retoma de cada sensor. |
| [Tiempos D4](board/acquisition/results/Tiempos_Adquisicion_D4_20261102.md), [I2C](board/acquisition/results/I2C_D4_20261102.md), [Si7021](board/acquisition/results/Si7021_Diagnostico_20261103.md) | Medidos con la versión `bc0797f` (antes de simplificar la recuperación): vuelta nominal máx. 3,2 ms, bus retenido y la corrección del Si7021. |

## Comprobado en placa el 16/11/2026 (antes del modo ECO)

Firmware de producción de entonces, con tres modos y los informes en formato
`CLAVE=valor`, capturando LPUART1 desde el PC. Lo que cambió después (cuarto
modo, temporizador LPTIM, informes en bloques) está repetido en el
[ensayo ECO](board/eco/README.md#regresión-tras-e3):

- TEST: 68 informes cada 2000 ms (TMS) en dos capturas, sin reinicios en 160 s.
- B1: TEST → NORMAL → SIMU con el subsistema `input`.
- NORMAL: informes cada 5000 ms; ventana de 30 s con n = 15 en luz, T y HR y
  n = 1496 en |a| y |w| (de 1500 posibles a 50 Hz).
- Pin INT del MPU6050 en D8 (despertar por DATA_RDY): con el cable, n = 1498 en
  |a| por ventana de 30 s. Al soltarlo en marcha, la ventana de transición da
  1327 y las siguientes 940 (sondeo de respaldo cada ~32 ms: 30 ms de espera más
  la vuelta), con `IMU=OK`, FLAGS 00C2 y sin reinicios. PC2 leído por SWD:
  entrada con pull-down y EXTI2 en flanco de subida. Las demás pruebas de esta
  lista se hicieron con el `k_timer` de 20 ms anterior.
- TX de LPUART1 con la API asíncrona de UART y DMA: TEST 45 informes cada
  2000 ms; SIMU 1178 tramas de 221 bytes, checksum y SEQ correctos, TMS a
  100 ms exactos, sin reinicios; NORMAL 15 informes, los 9 con ventana completos
  (541–544 bytes, n = 1498 en |a| y |w| y 15 en luz, T y HR).
- SIMU: 632 tramas seguidas, todas de 221 bytes, checksum correcto, SEQ sin
  saltos desde 00000 e intervalo de TMS de 100 ms exactos (mínimo y máximo),
  incluida la primera al entrar en el modo. GF = 0 y SAT = 00 sin fix, FLAGS 00C2.
- GPS sin fix en interior: enlace vivo (NMEA cada ~0,4 s), UTC válida y estado IDLE.
- Watchdog: suspendiendo adquisición, GPS o main se reinicia por `task_wdt`
  (`RESET=0x3`); con las interrupciones bloqueadas reinicia el IWDG (`RESET=0x11`).
- DroneSIMU v0.3: su parser (versión reconstruida y verificada contra el bytecode)
  acepta todas las tramas de la placa, 632 de una captura y 201 en vivo, con 0
  errores y SEQ sin saltos; en vivo llegan 10,01 tramas/s al PC (intervalo TMS
  100 ms; llegada al PC entre 78 y 125 ms por el buffer USB). Las líneas TEST y
  NORMAL se ignoran, como hace el simulador. Se repite con
  `tests/tools/check_dronesimu.py`. En la interfaz de `DroneSIMU.exe` sobre COM5:
  tramas válidas, sin errores de parser ni timeouts, y toda la telemetría y las
  vistas del dron ([captura](../docs/img/DroneSIMU_placa_20261116.png)).
- Pilas tras recorrer los tres modos y una recuperación del MPU: main 54 % libre
  (1420 de 3072 B), adquisición 77 %, GPS 64 %, workqueue 80 %, interrupciones 90 %
  e idle 75 % ([detalle](board/stacks/README.md)).
- Giros de 90°: yaw +89,9° (error < 0,1° al volver); de canto −88,9° y −91,3° frente
  a 89,5° y 92,1° medidos con el acelerómetro; error al volver ~1,2° (tabla en
  [D3](../docs/D3_ESTIMACION.md)).
- Deriva en 600 s de reposo sin tocar la placa: 0,26 m a 10 s, 41,6 m a 60 s y
  73,7 km a 600 s, sin reinicios ni movimiento falso (tabla en
  [D3](../docs/D3_ESTIMACION.md)).

### Desconexión de sensores (informes TEST cada 2 s, sin reinicios)

| Sensor | Desconexión | Detección | Recuperación |
| --- | --- | --- | --- |
| MPU6050 | ~12 s | `IMU=invalida`, flag 0x0001 y PROBLEM en el primer informe; posición congelada en el último valor | `IMU=OK` sin recalibrar y la posición sigue desde donde estaba; PROBLEM se quita 2 s después. El Si7021 sigue válido |
| GPS | ~10 s | La edad del NMEA sube y a los 10 s hay PROBLEM; el flag 0x0002 ya estaba por falta de fix | NMEA de nuevo a ~0,8 s y PROBLEM se quita 2 s después |
| Si7021 (SDA suelto) | ~30 s | Temp/HR `[invalido]`, flag 0x0008 y PROBLEM a los 10 s sin dato bueno; se conserva el último par | Par válido nuevo al reconectar (se revalida el sensor) y PROBLEM se quita 2 s después |
| LDR (VCC suelto) | ~20 s | Luz recortada a 100 %, `[aviso]` y flag 0x0004; sin PROBLEM (la lectura es válida) | Valor normal en el siguiente intento (2 s) |
| LDR (señal suelta) | ~10 s | No se distingue: la entrada queda flotando y da valores intermedios | Limitación conocida del montaje sin pull-down |

| Bus I2C retenido (SDA o SCL a GND, ~25–30 s cada una) | IMU inválida (0x0001) en la primera trama, PROBLEM a los 250 ms y ambiente inválido (0x0008) en su siguiente medida | Al soltar, IMU y ambiente válidos en ~1 s sin recalibrar; PROBLEM se quita 2 s después |

Durante las retenciones las tramas SIMU siguieron saliendo cada 100 ms (1345 tramas,
intervalo máximo 100 ms) y no hubo ningún reinicio: con el timeout I2C de 10 ms la
vuelta de adquisición sigue acotada y ningún hilo deja de alimentar su watchdog.

Soltar solo el VCC del Si7021 no basta para verlo fallar: puede seguir alimentado a
través de las resistencias pull-up del bus.

## Pendiente en placa

- Retenciones breves (< 1 s) del bus y reset silencioso del MPU (sin errores, solo deja de
  dar muestras); están cubiertos por los ensayos de host, no en placa.
- Soltar el MPU6050 en ECO-ACTIVO.
