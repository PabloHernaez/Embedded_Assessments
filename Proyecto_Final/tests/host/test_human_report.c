#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "human_report.h"

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "Fallo linea %d: %s\n%s\n", __LINE__, #x, output); return 1; } } while (0)

int main(void)
{
    char output[HUMAN_REPORT_BUFFER_SIZE] = "";
    AcquisitionSnapshot acq = {
        .imu = { .quality = { .valid = true, .last_good_ms = 9990 },
                 .accel_mps2 = {0.0f, -0.12f, 9.81f} },
        .nav = { .q = { .w = 1.0f } },
        .light.quality.last_good_ms = -1,
        .environment.quality.last_good_ms = -1,
    };
    GpsSnapshot gps = {
        .lat_udeg = 40395403, .lon_udeg = -3669052, .alt_mm = 600800,
        .satellites = 4U, .utc_ms_of_day = 43201000U, .utc_valid = true,
        .fix_valid = true, .last_nmea_ms = 9950, .last_fix_ms = 9900,
    };
    TrackerStatus status = { .state = TRACKER_STATE_IDLE, .flags = 0x00C0 };
    HumanReportInput in = {
        .acquisition = &acq, .gps = &gps, .status = &status,
        .uptime_ms = 10000, .reset_cause = 0x11U,
    };

    /* TEST: cabecera, avisos con nombre, bloques IMU/GPS/Ambiente y Sistema. */
    int len = human_report_format(APP_MODE_TEST, &in, output, sizeof(output));
    CHECK(len > 0 && (size_t)len == strlen(output));
    CHECK(strstr(output, "  TEST       estado IDLE") != NULL);
    CHECK(strstr(output, "t =       10.000 s\r\n") != NULL);
    CHECK(strstr(output, "Avisos     0x00C0: posicion solo inercial, yaw no fiable\r\n") != NULL);
    CHECK(strstr(output, "  IMU        OK, calibrada\r\n") != NULL);
    CHECK(strstr(output, "Aceleracion   x          0.00   y         -0.12   z          9.81   m/s2") != NULL);
    CHECK(strstr(output, "Orientacion   roll       0.00   pitch      0.00   yaw        0.00   deg") != NULL);
    CHECK(strstr(output, "  GPS        con fix, 4 satelites\r\n") != NULL);
    CHECK(strstr(output, "lat 40.395403   lon -3.669052   alt 600.8 m") != NULL);
    CHECK(strstr(output, "hace 50 ms   UTC 12:00:01") != NULL);
    CHECK(strstr(output, "Luz                 N/D %      aviso") != NULL);
    CHECK(strstr(output, "Temperatura         N/D C      invalido") != NULL);
    CHECK(strstr(output, "Reinicio      pin, watchdog (0x00000011)") != NULL);
    CHECK(strstr(output, "Watchdog      activo") != NULL);
    in.watchdog_error = -ENODEV;
    CHECK(human_report_format(APP_MODE_TEST, &in, output, sizeof(output)) > 0);
    CHECK(strstr(output, "Watchdog      error -") != NULL);

    /* Sin fix efectivo (flag GPS_INVALID): sin fix y 0 satelites, posicion retenida. */
    status.flags |= TRACKER_FLAG_GPS_INVALID;
    CHECK(human_report_format(APP_MODE_TEST, &in, output, sizeof(output)) > 0);
    CHECK(strstr(output, "  GPS        sin fix, 0 satelites") != NULL);
    CHECK(strstr(output, "Avisos     0x00C2: GPS sin fix, posicion solo inercial") != NULL);
    CHECK(strstr(output, "lat 40.395403") != NULL);

    /* NORMAL: estadisticas en tabla en lugar de Sistema. */
    CHECK(human_report_format(APP_MODE_NORMAL, &in, output, sizeof(output)) > 0);
    CHECK(strstr(output, "Estadisticas de 30 s: pendiente") != NULL);
    CHECK(strstr(output, "Reinicio") == NULL);
    acq.stats.ready = true;
    acq.stats.begin_ms = 1027606;
    acq.stats.end_ms = 1057606;
    acq.stats.metric[STATS_TEMP] = (MetricStats){ .mean = 20.5f, .min = 20.0f, .max = 21.0f, .count = 2 };
    len = human_report_format(APP_MODE_NORMAL, &in, output, sizeof(output));
    CHECK(len > 0);
    CHECK(strstr(output, "ventana 1027.6 s - 1057.6 s") != NULL);
    CHECK(strstr(output, "media       min       max       n") != NULL);
    CHECK(strstr(output, "Temp. (C)          20.50     20.00     21.00       2") != NULL);
    CHECK(strstr(output, "Luz (%)              N/D       N/D       N/D       0") != NULL);

    /* Sin espacio no hay informe parcial. */
    CHECK(human_report_format(APP_MODE_NORMAL, &in, output, 8U) == -EMSGSIZE);

    /* ECO: estrategia activa en lugar de Sistema o estadisticas. */
    EcoReport eco = { .state = ECO_ACTIVE, .state_ms = 12500, .hold_ms = 10000U };
    in.eco = &eco;
    len = human_report_format(APP_MODE_ECO, &in, output, sizeof(output));
    CHECK(len > 0 && (size_t)len == strlen(output));
    CHECK(strstr(output, "  ECO        estado IDLE") != NULL);
    CHECK(strstr(output, "Ahorro ECO ACTIVO desde hace 12 s (entra tras 10 s quieto)") != NULL);
    CHECK(strstr(output, "CPU           solo WFI (Stop bloqueado)   C1STOPF 0   en Stop 0.0 %") != NULL);
    CHECK(strstr(output, "GPS           activo, ultima posicion hace 0 s") != NULL);
    CHECK(strstr(output, "IMU           6 ejes a 50 Hz") != NULL);
    CHECK(strstr(output, "LDR           siempre alimentado") != NULL);
    CHECK(strstr(output, "Reinicio") == NULL && strstr(output, "Estadisticas") == NULL);

    eco.state = ECO_STATIONARY;
    eco.stop_allowed = true;
    eco.stop_entered = true;
    eco.stop_permille = 968U;
    gps.standby = true;
    acq.imu.eco_enabled = true;
    acq.light_gated = true;
    in.uptime_ms = 75900;
    CHECK(human_report_format(APP_MODE_ECO, &in, output, sizeof(output)) > 0);
    CHECK(strstr(output, "Ahorro ECO ESTACIONARIO") != NULL);
    CHECK(strstr(output, "Stop1 permitido   C1STOPF 1   en Stop 96.8 %") != NULL);
    CHECK(strstr(output, "GPS           standby, ultima posicion hace 66 s") != NULL);
    CHECK(strstr(output, "IMU           acelerometro a 10 Hz, giroscopio en standby") != NULL);
    CHECK(strstr(output, "LDR           alimentado solo al leer") != NULL);
    gps.last_fix_ms = -1;
    CHECK(human_report_format(APP_MODE_ECO, &in, output, sizeof(output)) > 0);
    CHECK(strstr(output, "ultima posicion N/D") != NULL);

    printf("Reportes TEST/NORMAL/ECO: OK (%d bytes el ultimo)\n", (int)strlen(output));
    return 0;
}
