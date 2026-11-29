#include "human_report.h"

#include "attitude.h"

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

/*
 * Informe legible para un terminal serie: ASCII puro, bloques con titulo y
 * columnas fijas. Cada linea termina en CRLF.
 */

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#define RULE_HEAVY "================================================================\r\n"
#define RULE_LIGHT "----------------------------------------------------------------\r\n"

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
    bool overflow;
} Report;

static void append(Report *r, const char *format, ...)
{
    va_list args;

    if (r->overflow) {
        return;
    }
    va_start(args, format);
    const int n = vsnprintf(r->buf + r->len, r->cap - r->len, format, args);
    va_end(args);

    if (n < 0 || (size_t)n >= r->cap - r->len) {
        r->overflow = true;
    } else {
        r->len += (size_t)n;
    }
}

/* Texto de un valor con sus decimales, o "N/D" si no hay dato. */
typedef struct {
    char text[24];
} Number;

static Number number(double value, bool available, int decimals)
{
    Number n = { "N/D" };

    if (available && isfinite(value)) {
        snprintf(n.text, sizeof(n.text), "%.*f", decimals, value);
    }
    return n;
}

/* Tres componentes en columnas: "    Aceleracion   x   +0.00  y  -0.12  z  +9.81  m/s2". */
static void append_vector(Report *r, const char *label, const char *const axes[3], Vec3f v,
                          const char *unit, bool ok)
{
    append(r, "    %-14s%-5s %9s   %-5s %9s   %-5s %9s   %s\r\n", label,
           axes[0], number(v.x, ok, 2).text, axes[1], number(v.y, ok, 2).text,
           axes[2], number(v.z, ok, 2).text, unit);
}

/* Lista separada por comas de los nombres cuyos bits estan activos. */
static void append_bit_names(Report *r, uint32_t bits, const char *const names[], int count,
                             const char *none)
{
    bool first = true;

    for (int i = 0; i < count; ++i) {
        if ((bits & (1UL << i)) != 0U && names[i] != NULL) {
            append(r, "%s%s", first ? "" : ", ", names[i]);
            first = false;
        }
    }
    if (first) {
        append(r, "%s", none);
    }
}

static void append_header(Report *r, AppMode mode, const HumanReportInput *in)
{
    static const char *const modes[] = { "TEST", "NORMAL", "SIMU", "ECO" };
    static const char *const states[] = { "IDLE", "FLYING", "PROBLEM" };
    /* Bits de FLAGS de la trama SIMU (tabla 5). */
    static const char *const flags[] = {
        "IMU invalida", "GPS sin fix", "aviso de luz", "ambiente invalido",
        "impacto", "calibracion pendiente", "posicion solo inercial", "yaw no fiable",
    };

    append(r, "\r\n" RULE_HEAVY);
    append(r, "  %-10s estado %-8s                   t = %8" PRIu64 ".%03u s\r\n",
           modes[mode], states[in->status->state], in->uptime_ms / 1000U,
           (unsigned int)(in->uptime_ms % 1000U));
    append(r, "  Avisos     0x%04X: ", (unsigned int)in->status->flags);
    append_bit_names(r, in->status->flags, flags, (int)ARRAY_LEN(flags), "ninguno");
    append(r, "\r\n" RULE_LIGHT);
}

static void append_imu(Report *r, const AcquisitionSnapshot *a)
{
    static const char *const xyz[3] = { "x", "y", "z" };
    static const char *const rpy[3] = { "roll", "pitch", "yaw" };
    const bool seen = a->imu.quality.last_good_ms >= 0;
    const bool nav_ready = !a->imu.calibration_pending;

    append(r, "  IMU        %s, %s\r\n", a->imu.quality.valid ? "OK" : "invalida",
           a->imu.calibration_pending ? "calibrando" : "calibrada");
    append_vector(r, "Aceleracion", xyz, a->imu.accel_mps2, "m/s2", seen);
    append_vector(r, "Giro", xyz, a->imu.gyro_dps, "deg/s", seen);
    append_vector(r, "Orientacion", rpy, euler_degrees(a->nav.q), "deg", nav_ready);
    append_vector(r, "Posicion", xyz, a->nav.position_m, "m", nav_ready);
    append_vector(r, "Velocidad", xyz, a->nav.velocity_mps, "m/s", nav_ready);
}

static void append_gps(Report *r, const GpsSnapshot *gps, const TrackerStatus *status,
                       uint64_t now_ms)
{
    const bool have_position = gps->last_fix_ms >= 0;
    const bool fix = (status->flags & TRACKER_FLAG_GPS_INVALID) == 0U;

    append(r, "  GPS        %s, %u satelites\r\n", fix ? "con fix" : "sin fix",
           fix ? (unsigned int)gps->satellites : 0U);
    append(r, "    %-14slat %s   lon %s   alt %s m\r\n", "Posicion",
           number(gps->lat_udeg / 1e6, have_position, 6).text,
           number(gps->lon_udeg / 1e6, have_position, 6).text,
           number(gps->alt_mm / 1e3, have_position, 1).text);

    append(r, "    %-14s", "Ultima NMEA");
    if (gps->last_nmea_ms >= 0) {
        append(r, "hace %" PRIu64 " ms", now_ms - (uint64_t)gps->last_nmea_ms);
    } else {
        append(r, "ninguna");
    }
    if (gps->utc_valid) {
        const uint32_t s = gps->utc_ms_of_day / 1000U;
        append(r, "   UTC %02u:%02u:%02u\r\n", (unsigned int)(s / 3600U),
               (unsigned int)(s / 60U % 60U), (unsigned int)(s % 60U));
    } else {
        append(r, "   UTC N/D\r\n");
    }
}

static void append_environment(Report *r, const AcquisitionSnapshot *a)
{
    const bool light_seen = a->light.quality.last_good_ms >= 0;
    const bool env_seen = a->environment.quality.last_good_ms >= 0;
    const char *const env_state = a->environment.quality.valid ? "OK" : "invalido";

    append(r, "  Ambiente\r\n");
    append(r, "    %-14s%9s %%      %s\r\n", "Luz", number(a->light.light_pct, light_seen, 1).text,
           a->light.quality.valid && !a->light.clipped ? "OK" : "aviso");
    append(r, "    %-14s%9s C      %s\r\n", "Temperatura",
           number(a->environment.temperature_c, env_seen, 1).text, env_state);
    append(r, "    %-14s%9s %%      %s\r\n", "Humedad",
           number(a->environment.humidity_pct, env_seen, 1).text, env_state);
}

static void append_stats(Report *r, const StatsResult *stats)
{
    static const char *const labels[STATS_METRIC_COUNT] = {
        [STATS_LIGHT] = "Luz (%)",
        [STATS_TEMP] = "Temp. (C)",
        [STATS_RH] = "Humedad (%)",
        [STATS_ACCEL_NORM] = "|a| (m/s2)",
        [STATS_GYRO_NORM] = "|w| (deg/s)",
    };

    append(r, RULE_LIGHT);
    if (!stats->ready) {
        append(r, "  Estadisticas de 30 s: pendiente (la primera ventana cierra a los 30 s)\r\n");
        return;
    }
    append(r, "  Estadisticas de 30 s      ventana %" PRId64 ".%01d s - %" PRId64 ".%01d s\r\n",
           stats->begin_ms / 1000, (int)(stats->begin_ms % 1000 / 100),
           stats->end_ms / 1000, (int)(stats->end_ms % 1000 / 100));
    append(r, "    %-14s%10s%10s%10s%8s\r\n", "", "media", "min", "max", "n");
    for (int i = 0; i < STATS_METRIC_COUNT; ++i) {
        const MetricStats *m = &stats->metric[i];
        const bool ok = m->count > 0U;
        append(r, "    %-14s%10s%10s%10s%8" PRIu32 "\r\n", labels[i],
               number(m->mean, ok, 2).text, number(m->min, ok, 2).text,
               number(m->max, ok, 2).text, m->count);
    }
}

/* Estrategia de ahorro activa: subestado, CPU, GPS y sensores. */
static void append_eco(Report *r, const EcoReport *eco, const GpsSnapshot *gps,
                       uint64_t now_ms, const AcquisitionSnapshot *aq)
{
    append(r, RULE_LIGHT);
    append(r, "  Ahorro ECO %s desde hace %" PRId64 " s (entra tras %" PRIu32 " s quieto)\r\n",
           eco->state == ECO_STATIONARY ? "ESTACIONARIO" : "ACTIVO", eco->state_ms / 1000,
           eco->hold_ms / 1000U);
    append(r, "    %-14s%s   C1STOPF %u   en Stop %u.%u %%\r\n", "CPU",
           eco->stop_allowed ? "Stop1 permitido" : "solo WFI (Stop bloqueado)",
           eco->stop_entered ? 1U : 0U, eco->stop_permille / 10U, eco->stop_permille % 10U);
    append(r, "    %-14s%s, ultima posicion ", "GPS", gps->standby ? "standby" : "activo");
    if (gps->last_fix_ms >= 0) {
        append(r, "hace %" PRIu64 " s\r\n", (now_ms - (uint64_t)gps->last_fix_ms) / 1000U);
    } else {
        append(r, "N/D\r\n");
    }

    const bool imu_eco = (aq != NULL) && aq->imu.eco_enabled;
    append(r, "    %-14s%s\r\n", "IMU",
           imu_eco ? "acelerometro a 10 Hz, giroscopio en standby" : "6 ejes a 50 Hz");
    append(r, "    %-14s%s\r\n", "LDR",
           (aq != NULL && aq->light_gated) ? "alimentado solo al leer" : "siempre alimentado");
}

static void append_system(Report *r, const HumanReportInput *in)
{
    /* Bits de causa de reinicio de hwinfo (RESET_PIN, RESET_SOFTWARE...). */
    static const char *const causes[] = {
        "pin", "software", "brownout", "encendido", "watchdog", "depurador", NULL, NULL,
        "bloqueo de la CPU",
    };

    append(r, RULE_LIGHT);
    append(r, "  Sistema\r\n");
    append(r, "    %-14s", "Reinicio");
    append_bit_names(r, in->reset_cause, causes, (int)ARRAY_LEN(causes), "desconocido");
    append(r, " (0x%08" PRIX32 ")\r\n", in->reset_cause);
    if (in->watchdog_error == 0) {
        append(r, "    %-14sactivo\r\n", "Watchdog");
    } else {
        append(r, "    %-14serror %d\r\n", "Watchdog", in->watchdog_error);
    }
}

int human_report_format(AppMode mode, const HumanReportInput *in, char *buf, size_t cap)
{
    const AcquisitionSnapshot *a = in->acquisition;
    Report r = { .buf = buf, .cap = cap };

    append_header(&r, mode, in);
    append_imu(&r, a);
    append_gps(&r, in->gps, in->status, in->uptime_ms);
    append_environment(&r, a);

    if (mode == APP_MODE_NORMAL) {
        append_stats(&r, &a->stats);
    } else if (mode == APP_MODE_ECO && in->eco != NULL) {
        append_eco(&r, in->eco, in->gps, in->uptime_ms, in->acquisition);
    } else {
        append_system(&r, in);
    }
    append(&r, RULE_HEAVY);

    return r.overflow ? -EMSGSIZE : (int)r.len;
}
