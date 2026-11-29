#ifndef DRONE_TRACKER_HUMAN_REPORT_H
#define DRONE_TRACKER_HUMAN_REPORT_H

#include <stddef.h>
#include <stdint.h>

#include "model.h"

#define HUMAN_REPORT_BUFFER_SIZE 2048U /* el informe mas largo (NORMAL) ronda 1,5 KB */

/* Bloque propio del informe ECO. */
typedef struct {
    EcoState state;
    int64_t state_ms;       /* tiempo en el subestado actual */
    uint32_t hold_ms;       /* reposo necesario para pasar a ESTACIONARIO */
    bool stop_allowed;      /* la CPU puede entrar en Stop (si no, solo WFI) */
    bool stop_entered;      /* C1STOPF: la CPU estuvo en Stop desde el informe anterior */
    uint16_t stop_permille; /* tiempo en Stop desde el informe anterior, en tanto por mil */
} EcoReport;

/* Copias del llamador. ROLL/PITCH/YAW salen de acquisition->nav.q. */
typedef struct {
    const AcquisitionSnapshot *acquisition;
    const GpsSnapshot *gps;
    const TrackerStatus *status;
    uint64_t uptime_ms;
    uint32_t reset_cause;   /* hwinfo, solo en TEST */
    int watchdog_error;     /* 0 si el watchdog esta activo, solo en TEST */
    const EcoReport *eco;   /* solo en ECO */
} HumanReportInput;

/*
 * Informe legible de TEST (cada 2 s), NORMAL (cada 5 s, con estadisticas) o
 * ECO (cada 10 s y en cada cambio de subestado, con la estrategia activa).
 * Funcion pura. Retorna la longitud escrita (sin '\0'), o -EMSGSIZE si no
 * cabe en cap; en ese caso no se debe transmitir nada.
 */
int human_report_format(AppMode mode, const HumanReportInput *in, char *buf, size_t cap);

#endif
