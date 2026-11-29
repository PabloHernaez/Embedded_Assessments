#ifndef DRONE_TRACKER_APP_POWER_H
#define DRONE_TRACKER_APP_POWER_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Estados Stop de la CPU (modo ECO). Al arrancar quedan bloqueados: fuera de
 * ECO-ESTACIONARIO el idle solo hace WFI, como sin PM. Lo llama solo main.
 */

/* Permite (true) o vuelve a bloquear (false) Stop0/Stop1. Idempotente. */
void power_stop_allow(bool allow);

/* Lo que se muestra en el informe ECO. */
typedef struct {
    bool stop_allowed;
    bool stop_entered;      /* bandera hardware C1STOPF: la CPU estuvo en Stop0/1 */
    uint16_t stop_permille; /* tiempo en Stop desde el informe anterior, en tanto por mil */
} PowerReport;

/* Lee y reinicia los indicadores: C1STOPF se borra y el tiempo en Stop vuelve a 0. */
PowerReport power_report_take(void);

#endif
