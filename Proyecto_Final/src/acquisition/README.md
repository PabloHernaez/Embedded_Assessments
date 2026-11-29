# Servicio de adquisición (D4)

Un hilo estático (prioridad 3, pila de 2048 B) que despierta con cada muestra
nueva del MPU6050: el pin INT (DATA_RDY, D8/PC2) da un semáforo a 50 Hz. Si no
llega el pulso (cable suelto, IMU caída), el hilo despierta igual a los 30 ms y
sigue sondeando, así que la recuperación y la luz y el ambiente no dependen del
pin. Cada vuelta:

1. **Luz** cada 2 s: ADC y porcentaje (`acquisition_light.c`).
2. **IMU** en cada vuelta (`acquisition_imu.c`): lectura, calibración inicial,
   movimiento y navegación. NO_NEW (solo en el sondeo de respaldo) no hace nada.
3. **Ambiente** cada 2 s (`acquisition_environment.c`): lanza F5 y recoge el par
   40 ms después, en otra vuelta, sin bloquear.
4. **Publicación**: copia lo que cambió y acumula las estadísticas de NORMAL
   bajo `acquisition_lock`, en una sección breve. Hardware y cálculo, fuera.

La aplicación solo usa `include/acquisition_api.h`: `acquisition_snapshot_get`,
`acquisition_stats_begin`, `acquisition_stats_end` y `acquisition_set_profile`.

Perfiles (modo ECO), aplicados al principio de cada vuelta: `NORMAL` es lo de
siempre; `ECO` alimenta el divisor del LDR (PB2) solo durante cada lectura;
`ECO_STILL` (ESTACIONARIO) además espera hasta 150 ms por muestra, porque main
pone el MPU6050 en solo acelerómetro a 10 Hz con `imu_set_low_power`. Con el
giroscopio en standby el driver da giro 0 y no se le resta el sesgo; las
muestras llegan cada 100 ms, más que el hueco máximo de 50 ms, así que la
navegación no integra y el movimiento se reinicia en cada muestra.

## Fallos

| Caso | Qué hace |
| --- | --- |
| Error I2C de la IMU | Dato inválido, se conservan valor, fecha, q/v/p, sesgo y g0. El Si7021 no usa el bus en esa vuelta y se revalida antes de su siguiente medida. |
| 3 errores seguidos o 500 ms sin muestra nueva | `i2c_recover_bus` y `imu_init`, como mucho una vez por segundo. La primera muestra posterior usa dt = 0. |
| Saturación | Dato inválido y continuidad rota, sin reiniciar nada. |
| Error del Si7021 o del ADC | Calidad inválida, se conserva el último valor y se reconfigura en el siguiente intento (2 s). |

## Estadísticas

`../algorithms/statistics.c`: ventanas consecutivas de 30 s `[inicio, fin)`
desde `acquisition_stats_begin`, con media/mín/máx/n de luz, T, HR, |a| y |ω|.
La ventana se cierra a su hora aunque no haya muestras; n = 0 se muestra N/D.
Cada vuelta primero cierra la ventana vencida y luego suma las muestras nuevas,
así que una muestra puede caer en la ventana siguiente con un error de una
vuelta (20 ms) como mucho.
