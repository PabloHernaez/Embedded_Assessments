# Ensayo del modo ECO: reducción de consumo

Registro de las pruebas en placa del modo ECO (ADVANCED) del 28/11/2026: qué se
midió, cómo, con qué firmware y qué salió. Cada etapa del modo se midió por
separado, así que la tabla de progresión E1 → E2 → E3 muestra cuánto aporta
cada medida.

## Resultado

Corriente media del USB, que alimenta toda la placa (Nucleo, ST-LINK, sensores,
LED y GPS), a 4,96 V:

| Estado | Referencia fuera de ECO | ECO-ACTIVO | ECO-ESTACIONARIO | Ahorro en ESTACIONARIO |
| --- | --- | --- | --- | --- |
| E1: GPS en *standby* | 90,4 mA | — | 68,0 mA (338 mW) | −22,4 mA (−25 %) |
| E2: + IMU solo acelerómetro y LDR alimentado al leer | 90,7 mA | 88,6 mA | 63,6 mA (317 mW) | −27,0 mA (−30 %) |
| E3: + CPU en Stop1 | 90,0–90,9 mA | 88,7 mA | **59,95 mA (298,5 mW)** | **−30,0 a −30,9 mA (−33 a −34 %)** |
| E4: firmware de master, con fix, 11–14 °C | 92,3–92,8 mA (TEST y NORMAL con fix) | 96,6 mA | **59,58 mA (297,4 mW)** | **−32,8 mA (−35 %)** |

- Fuera de ECO, la placa consume entre 447 y 451 mW. Quieta en ECO baja a **298,5 mW**.
- La referencia de E3 depende de la grabación: 90,0 mA en el tramo largo (250 s) de
  la primera y 90,9 mA en la repetición tras desconectar el USB.
- En estas medidas, ECO-ACTIVO además dejaba el GPS solo con la frase GGA. Ese
  nivel se quitó después (auditoría de sencillez) porque no tenía ahorro medible.
  No cambia ESTACIONARIO, donde el GPS está en *standby*.
- En ECO-ACTIVO el ahorro es pequeño, unos 2 mA, porque el GPS sigue encendido.
  Lo que ahorra ahí es el LED, que pasa de fijo a destellos, y el LDR alimentado
  solo al leer.
- El resultado de E3 es repetible. Dos grabaciones distintas, una antes y otra
  después de desconectar el USB, dan 59,95 mA en ESTACIONARIO. Dos tramos de la
  misma grabación dan 59,95 y 59,98 mA.

Aporte de cada etapa en ESTACIONARIO:

| Etapa | Qué cambia | Ahorro |
| --- | --- | --- |
| E1 | GPS (Adafruit Ultimate GPS v3, PA6H) en *standby* con `$PMTK161,0` | ≈ 22 mA |
| E2 | Giroscopio del MPU6050 en *standby*, 10 Hz, divisor del KY-018 apagado entre lecturas | 4,4 mA |
| E3 | CPU en Stop1 el 97 % del tiempo en lugar de WFI a 48 MHz | 3,7 mA |

## Método

- **Instrumento:** medidor USB FNIRSI FNB58 entre el PC y la Nucleo, registrando
  a 100 muestras/s tensión, corriente, potencia, carga y energía (objetos VBUS,
  IBUS, PBUS, CAP y NRG del software de FNIRSI).
- **Conversión:** las grabaciones `.cfn` se convierten con
  [`tests/tools/cfn_to_csv.py`](../../tools/cfn_to_csv.py), que también promedia
  los tramos. La potencia es V·I muestra a muestra, y CAP coincide con la
  integral de la corriente. NRG no se usa: vale exactamente 1/4 de la energía
  integrada.
- **Qué mide:** toda la placa, ST-LINK incluido. Por eso solo se comparan
  **diferencias entre estados dentro de la misma grabación**, no valores
  absolutos.
- **Estados:** se llega a ellos con B1 (TEST → NORMAL → SIMU → ECO). ESTACIONARIO
  llega solo, con la placa quieta 10 s en IDLE, y se sale de él inclinando la
  placa. Cada estado se mantuvo entre 20 y 250 s. Los tramos se identificaron
  por el nivel de corriente y por la secuencia de saltos, que coincide con la de
  las capturas serie (abajo). Los tramos de transición no se promedian.
- **Condiciones:**
  - Placa quieta sobre la mesa, en interior, con luz ambiente.
  - GPS sin fix: en interior nunca lo tiene.
  - Montaje de siempre, más el `+` del KY-018 en A1 (PB2) y el RX del GPS en D1 (PB6).
- **Firmware de cada medida:** la rama de desarrollo de ECO (`feat/eco`), en la
  que cada etapa se añadió y se midió por separado antes de integrarla en
  `master`. Sus commits no están en este repositorio: E1 en `5962ed1`, E2 con el
  contenido de `4a28480` (aún con 1 ms de estabilización del LDR en lugar de
  5 ms, que no cambia el consumo medio) y E3 en `96c84a5`. La versión de
  `master` aplica los mismos registros del MPU6050, el mismo pin del LDR y la
  misma política de Stop; su comportamiento en placa está en
  [Integración en master](#integración-en-master-29112026).

## Grabaciones

Los ficheros `.cfn` originales están fuera del repositorio, porque pesan entre
1,2 y 2,5 MB cada uno. Aquí quedan las medias por segundo en CSV y las gráficas
generadas a partir de ellos. Los tramos sombreados de cada gráfica son los
promediados.

### E1: GPS en *standby*

![E1](results/ECO_E1_consumo_20261128.svg)

| Tramo (s) | Estado | Corriente | Potencia | Muestras |
| --- | --- | --- | --- | --- |
| 20–60 | GPS activo | 90,44 mA | 448,5 mW | 4000 |
| 75–128 | ESTACIONARIO | 68,04 mA | 338,3 mW | 5300 |
| 172–188 | ESTACIONARIO | 66,94 mA | 332,8 mW | 1600 |
| 210–285 | GPS activo | 90,16 mA | 447,3 mW | 7500 |

El salto ocurre en cuanto el GPS recibe `$PMTK161,0`, alrededor de 1 s después
de entrar en ESTACIONARIO. Los picos de 93–95 mA son destellos del LED y
pulsaciones de B1.

### E2: IMU solo acelerómetro y LDR alimentado al leer

![E2](results/ECO_E2_consumo_20261128.svg)

| Tramo (s) | Estado | Corriente | Potencia | Muestras |
| --- | --- | --- | --- | --- |
| 0–11 | Fuera de ECO | 90,68 mA | 450,1 mW | 1099 |
| 125–142 | Fuera de ECO | 90,65 mA | 450,0 mW | 1700 |
| 84–102 | ECO-ACTIVO | 88,64 mA | 440,2 mW | 1800 |
| 248–268 | ECO-ACTIVO | 88,64 mA | 440,0 mW | 2000 |
| 50–77 | ESTACIONARIO | 63,63 mA | 316,7 mW | 2700 |
| 204–240 | ESTACIONARIO | 63,63 mA | 316,7 mW | 3600 |
| 105–117 | ESTACIONARIO, tramo corto | 64,59 mA | 321,5 mW | 1200 |

Los reposos cortos (105–117 s y 276–282 s) quedan 1 mA por encima.
Probablemente no llegaron a estabilizarse, así que para la comparación solo se
usan tramos de más de 25 s. Los picos de ~0,7 mA cada 10 s en ESTACIONARIO son el destello
magenta del LED.

### E3: CPU en Stop1

![E3](results/ECO_E3_consumo_20261128.svg)

| Tramo (s) | Estado | Corriente | Potencia | Muestras |
| --- | --- | --- | --- | --- |
| 0–10 | Fuera de ECO | 91,41 mA | 453,6 mW | 999 |
| 290–540 | Fuera de ECO | 90,00 mA | 446,8 mW | 25000 |
| 11–19 | ECO-ACTIVO | 88,83 mA | 440,9 mW | 800 |
| 179–200 | ECO-ACTIVO | 88,74 mA | 440,6 mW | 2100 |
| 25–173 | ESTACIONARIO | 59,95 mA | 298,5 mW | 14800 |
| 207–220 | ESTACIONARIO | 59,98 mA | 298,7 mW | 1300 |

### E3 tras desconectar y reconectar el USB

Esta repetición descarta que la depuración del ST-LINK, que puede mantener
relojes encendidos en Stop, falseara la medida. La captura serie muestra el
arranque en frío (`RESET=0x00000005`, encendido + pin).

![E3 tras ciclo USB](results/ECO_E3_tras_ciclo_USB_consumo_20261128.svg)

| Tramo (s) | Estado | Corriente | Potencia | Muestras |
| --- | --- | --- | --- | --- |
| 0–50 | TEST | 90,86 mA | 451,0 mW | 4999 |
| 228–246 | TEST | 90,67 mA | 450,2 mW | 1800 |
| 198–218 | ECO-ACTIVO | 88,70 mA | 440,4 mW | 2000 |
| 70–192 | ESTACIONARIO | 59,95 mA | 298,5 mW | 12200 |

### E4: firmware de master, con fix y en frío (29/11/2026)

Repetición con el firmware de `master` (ECO integrado y reposo por estabilidad),
junto a una ventana abierta, entre 11,8 y 14,2 °C y con fix de 4–6 satélites. La
grabación empieza con el reinicio de la placa, así que sus segundos coinciden
con el `t` de los informes de la
[captura serie](results/ECO_GPS_con_fix_en_frio_20261129.txt): las tres
entradas en ESTACIONARIO (170,7, 208,4 y 224,5 s) caen en los tres bajones.

![E4](results/ECO_E4_consumo_20261129.svg)

| Tramo (s) | Estado | Corriente | Potencia | Muestras |
| --- | --- | --- | --- | --- |
| 2–36 | TEST, GPS aún sin fix | 97,45 mA | 484,7 mW | 3400 |
| 70–83 | TEST con fix | 92,54 mA | 460,6 mW | 1300 |
| 90–122 | NORMAL con fix | 92,79 mA | 461,8 mW | 3200 |
| 128–140 | SIMU | 95,84 mA | 476,9 mW | 1200 |
| 142–160 | SIMU | 102,40 mA | 509,2 mW | 1800 |
| 162–170 | ECO-ACTIVO | 96,58 mA | 480,5 mW | 800 |
| 175–188 | **ESTACIONARIO** | **59,58 mA** | **297,4 mW** | 1300 |
| 192–208 | ECO-ACTIVO, tras el *standby* | 96,84 mA | 481,8 mW | 1600 |
| 237–304 | TEST, el fix va y viene | 99,33 mA | 494,1 mW | 6700 |
| 307–459 | TEST con fix | 92,31 mA | 459,5 mW | 15200 |
| 490–545 | SIMU | 96,13 mA | 478,4 mW | 5500 |
| 570–630 | SIMU | 95,91 mA | 477,3 mW | 6000 |

- **ESTACIONARIO da lo mismo que en E3:** 59,58 mA frente a 59,95 mA, con otro
  firmware (el de `master`), otra temperatura y el GPS con fix antes del
  *standby*. Frente a TEST con fix (92,3–92,5 mA) son −32,8 mA (−35 %).
- **Fuera de ESTACIONARIO, el GPS manda.** Con fix estable gasta unos 5–7 mA
  menos que mientras busca satélites: TEST pasa de 97,5 mA sin fix a 92,5 mA
  con fix, y vuelve a 99,3 mA cuando el fix va y viene. El salto de SIMU a los
  142 s (95,8 → 102,4 mA) y ECO-ACTIVO por encima de TEST (96,6 frente a
  92,5 mA) coinciden con cambios en los satélites (de 4 a 6), así que entre
  esos modos no se pueden comparar diferencias menores que eso.
- **SIMU** (LED cian, dos colores encendidos) queda en 95,8–96,1 mA con el GPS
  estable.
- Desde los 460 s la placa siguió en pruebas de SIMU sin captura serie; esos
  tramos se asignaron por nivel.

## Comportamiento del firmware en cada medida

Las capturas serie (LPUART1, 115200) de [results](results) muestran que cada
estado aplicaba lo que se mide. Son anteriores al formato actual de los
informes, así que aparecen como líneas `CLAVE=valor`. Hoy esa misma
información sale en el bloque «Ahorro ECO».

- **E1** ([captura](results/ECO_E1_serie_reposo_y_despertar_20261128.txt)):
  - Entra en ESTACIONARIO a los 10 s exactos de reposo.
  - `GPS=STANDBY`: la edad del último NMEA sube hasta 72 s sin PROBLEM.
  - Al inclinar la placa vuelve a ACTIVO, y en el informe siguiente el GPS ya
    habla (NMEA de hace 0,8 s).
  - La vuelta a TEST desde ESTACIONARIO recupera las NMEA en 0,4 s
    ([captura](results/ECO_E1_serie_vuelta_a_TEST_20261128.txt)).
- **E2** ([captura](results/ECO_E2_serie_20261128.txt)):
  - En ESTACIONARIO: `IMU=acelerometro 10 Hz, giroscopio en standby
    LDR=alimentado solo al leer` y giro publicado `G=(0.00,0.00,0.00)`.
  - La calibración del LDR sigue valiendo con el divisor en A1: tapado 6,9 %,
    linterna 96–100 %.
- **E3** ([captura](results/ECO_E3_serie_20261128.txt)):
  - En ESTACIONARIO: `CPU=Stop permitido LPMS=STOP1 C1STOPF=1 en_Stop=97.2 %`
    durante 150 s. `C1STOPF` es la bandera hardware del PWR que confirma que la
    CPU entró en Stop.
  - En ECO-ACTIVO: `CPU=solo WFI (Stop bloqueado) ... C1STOPF=0 en_Stop=0.0 %`.
  - La captura tras el ciclo USB da lo mismo
    ([captura](results/ECO_E3_serie_tras_ciclo_USB_20261128.txt)).

## Regresión tras E3

Con PM, el temporizador del sistema pasa de SysTick al LPTIM1 en todos los
modos, así que se repitieron los ensayos que dependen del tiempo:

| Ensayo | Resultado |
| --- | --- |
| SIMU 630 s con el parser de DroneSIMU (`tests/tools/check_dronesimu.py`) | 6294/6294 tramas válidas, 0 errores, 0 saltos de SEQ, TMS 99/100,10/101 ms, 9,99 tramas/s ([salida](results/ECO_E3_regresion_SIMU_dronesimu_20261128.txt)) |
| TEST | Un informe cada 2002 ms: 100 ms son 410 ticks del LSE, un 0,1 % más |
| Watchdog, bloqueo de adquisición, GPS o main | Reinicio por `task_wdt`, `RESET=0x3`, igual que el 16/11 ([adquisición](results/ECO_E3_regresion_watchdog_acquisition_20261128.txt), [GPS](results/ECO_E3_regresion_watchdog_gps_20261128.txt), [main](results/ECO_E3_regresion_watchdog_main_20261128.txt)) |
| Watchdog, interrupciones bloqueadas | Reinicio por el IWDG, `RESET=0x11` ([captura](results/ECO_E3_regresion_watchdog_irq_20261128.txt)) |
| Watchdog, adquisición bloqueada en ESTACIONARIO (`-DWDT_BLOCK_MS=60000`) | Tras ~4 s en Stop1 (`C1STOPF=1`), la IMU caduca: PROBLEM, ECO despierta y bloquea Stop, y `task_wdt` reinicia ~1 s después ([captura](results/ECO_E3_regresion_watchdog_estacionario_20261128.txt)) |
| NORMAL | Ventana de 30 000 ms exactos con n = 1499 en \|a\| y \|w\| y n = 15 en luz, T y HR, igual que antes de PM ([captura](results/ECO_regresion_NORMAL_estadisticas_20261128.txt)) |
| MPU6050 sin VCC en ESTACIONARIO | Vuelve a ACTIVO y bloquea Stop (`CPU=solo WFI`); PROBLEM con `IMU=invalida` (FLAGS 00C3) durante la desconexión; al reconectar, IDLE sin recalibrar ([captura](results/ECO_regresion_modos_y_desconexiones_20261128.txt)) |
| TX del GPS suelto en ECO-ACTIVO | PROBLEM a los 10 s sin NMEA; al reconectar, NMEA de vuelta y PROBLEM se quita |
| VIN del GPS suelto en *standby* | Sin aviso mientras está en ESTACIONARIO (limitación aceptada); al despertar, PROBLEM 10 s después de la orden; al reconectar VIN, arranque en frío del GPS y recuperación sola |

Pilas tras recorrer los cuatro modos con esas desconexiones, leídas por SWD con
`CONFIG_INIT_STACKS` ([detalle](results/ECO_regresion_pilas_20261128.txt)):

| Pila | Tamaño | Usado | Libre | Antes de ECO (16/11) |
| --- | ---: | ---: | ---: | ---: |
| main | 3072 B | 1592 B | 48 % | 54 % |
| adquisición | 2048 B | 512 B | 75 % | 77 % |
| GPS | 1536 B | 600 B | 61 % | 64 % |
| workqueue del sistema | 1024 B | 240 B | 77 % | 80 % |
| interrupciones | 2112 B | 344 B | 84 % | 90 % |
| idle | 256 B | 168 B | 34 % | 75 % |

Todas siguen por encima del 25 % de margen de la guía. La pila idle es la que
más cambia porque ahora entra en Stop por la gestión de energía de Zephyr: los
avisos de `power.c` y la restauración de relojes corren en ella.

### Versión final

Después de la auditoría de sencillez cambiaron tres cosas: los informes pasaron
a bloques (unos 1,2–1,5 KB), el GPS quedó solo en activo o *standby* y se quitó
LPMS del informe. Se repitió el recorrido de los cuatro modos con ESTACIONARIO
y despertar ([captura](results/ECO_version_final_cuatro_modos_20261128.txt)) y
la lectura de pilas ([detalle](results/ECO_version_final_pilas_20261128.txt)):

- **Informe del cambio a ESTACIONARIO.** Sale 200 ms después del periódico de
  «ACTIVO desde 10 s», en lugar de perderse. Un informe largo tarda unos 120 ms
  en salir, así que el siguiente espera a que la UART quede libre.
- **ECO.** ESTACIONARIO con `Stop1 permitido`, `C1STOPF 1` y el 96,5 % del tiempo
  en Stop; GPS en *standby* 40 s sin PROBLEM. Al inclinar la placa, ACTIVO con
  Stop bloqueado y el GPS activo de nuevo antes del siguiente informe.
- **NORMAL.** Ventana de 30 s con n = 1498. SIMU, 119 tramas sin incidencias.
- **Pilas.** Iguales que antes: main 48 %, adquisición 75 %, GPS 61 %,
  workqueue 77 %, interrupciones 86 % e idle 34 % libres.

## Integración en master (29/11/2026)

En `master` el bajo consumo de la IMU (`imu_set_low_power`, en el driver) y el
LDR conmutado (`acquisition_set_profile`) quedaron con otra estructura que en la
rama de desarrollo, pero con los mismos registros, el mismo pin y la misma
política de Stop. Recorrido de los cuatro modos con ese firmware
([captura](results/ECO_integracion_master_cuatro_modos_20261129.txt)):

- **TEST.** Informes cada 2002 ms. Al tapar el LDR, la luz baja del 42 % al
  3,6 % y vuelve al 41 % al destaparlo.
- **NORMAL y SIMU.** Informes cada 5 s y 176 tramas `$SIMU1` en unos 18 s.
- **ECO.**
  - ACTIVO: `IMU 6 ejes a 50 Hz` y `LDR alimentado solo al leer`.
  - A los 10 s quieta, ESTACIONARIO: `IMU acelerometro a 10 Hz, giroscopio en
    standby`, GPS en *standby* y `Stop1 permitido`, `C1STOPF 1` y entre el
    96,4 y el 96,5 % del tiempo en Stop, como en la rama medida (96,5–97,2 %).
  - Al inclinarla, ACTIVO con Stop bloqueado y la IMU otra vez a 50 Hz.
  - Con el LDR tapado en ECO, la luz baja al 1–3 %: la lectura con el divisor
    alimentado solo al leer sigue la luz igual que en TEST.
- **General.** Sin PROBLEM ni reinicios en los cinco minutos.

En el informe del instante del cambio de subestado, la IMU, el LDR y el GPS
pueden mostrar aún el estado anterior: el informe sale en la misma vuelta en la
que main da la orden, y el hilo de adquisición o el del GPS la aplican después.
El informe siguiente ya muestra el estado nuevo.

Con la IMU a 10 Hz, la adquisición espera hasta 150 ms por muestra en lugar de
despertar cada 30 ms. Sin esa espera, la CPU se quedaba en Stop solo el 91 %
del tiempo (captura del mismo día, no guardada).

## GPS con fix y en frío (29/11/2026)

Montaje junto a una ventana abierta, entre 11,8 y 13,7 °C, con fix de 4–6
satélites ([captura](results/ECO_GPS_con_fix_en_frio_20261129.txt); latitud y
longitud redondeadas a un decimal, unos 10 km, y sin las tramas SIMU, que llevan la
posición en binario):

- **ESTACIONARIO con fix.** GPS en *standby*, IMU a 10 Hz y CPU en Stop el
  96,2 % del tiempo. Sin PROBLEM; el aviso «GPS sin fix» aparece en cuanto la
  posición deja de renovarse, como está previsto.
- **Recuperación al despertar.** Al inclinar la placa el GPS vuelve a enviar
  NMEA enseguida, la posición se renueva unos 8 s después y a los 19 s hay
  fix con 6 satélites: el *standby* conserva las efemérides (arranque en
  caliente).
- **Frío.** El módulo de la aceleración en reposo sube a 10,2–10,3 m/s² con la
  temperatura ([DEC-D3-03](../../../docs/D3_ESTIMACION.md)); la calibración y
  el reposo, que ya no se comparan con g, funcionan igual.

## GPS en standby

Un ensayo auxiliar (fuera del repositorio) contó cada segundo las frases NMEA
válidas que llegaban por tipo con el servicio GPS real, y terminaba reiniciando
el micro con el módulo dormido:

| Estado del módulo | Frases por segundo | Tiempo hasta aplicarse |
| --- | --- | --- |
| Activo | GGA, RMC, GSA y VTG cada segundo, y GSV cada 5 s | — |
| *Standby* (`$PMTK161,0`) | **Ninguna** | Menos de 1 s |
| Al despertar (`$PMTK000`) | Todas otra vez | 1 s |
| Arranque con el módulo en *standby* | 3 s en silencio; después se despierta solo | 4 s, sin PROBLEM |

Ese ensayo encontró un fallo, ya corregido. El módulo conserva su *standby*
aunque el micro se reinicie, y el firmware arrancaba suponiendo que hablaba: un
reinicio por el watchdog en ESTACIONARIO habría dejado el GPS mudo y el tracker
en PROBLEM. Ahora `gps.c`, en cualquier modo, despierta al módulo si lleva 3 s
callado sin haber pedido *standby*.

## Limitaciones

- **Lo que incluye la medida.** Incluye el ST-LINK, los LED de encendido de las
  placas de los sensores y el LED de FIX del GPS. Las placas son préstamo de la
  universidad y no se modifican. El ahorro relativo del tracker en sí es mayor
  que el −33 a −34 % medido.
- **Sin el consumo del micro aislado.** No se midió JP1 (solo el STM32WL) con el
  multímetro.
- **Consumo con fix.** Las medidas de consumo son sin fix (interior). La
  recuperación de la posición tras el *standby* sí se comprobó con fix.
- **Las medidas de consumo son anteriores al arreglo del GPS.** El arreglo
  cambia cuándo se envían los comandos, no el estado del módulo en cada nivel,
  así que no afecta a las corrientes medidas.
- **Los tramos son de la grabación.** Las capturas serie y las grabaciones del
  FNB58 no se sincronizaron por tiempo: los tramos se asignaron por nivel y por
  la secuencia de estados.

## Cómo repetirlo

    west build -b nucleo_wl55jc . -d build -- -DCONF_FILE=confs/prj_nucleo_wl55jc.conf -DDTC_OVERLAY_FILE=boards/nucleo_wl55jc.overlay
    west flash -d build

Desconectar y reconectar el USB. Grabar con el FNB58 a 100 sps, con Inicio CUR
a 0 mA. Recorrer TEST 30 s → ECO quieta 2 min → inclinar → ECO-ACTIVO 20 s →
TEST, y después:

    python tests/tools/cfn_to_csv.py medida.cfn --window 0:30:TEST --window 60:170:ESTACIONARIO --svg medida.svg
