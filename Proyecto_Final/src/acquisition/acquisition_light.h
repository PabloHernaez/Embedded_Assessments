#ifndef DRONE_TRACKER_ACQUISITION_LIGHT_H
#define DRONE_TRACKER_ACQUISITION_LIGHT_H

#include "model.h"

typedef struct {
    bool configured;
    bool gated;
    LightData data;
    int64_t next_read_ticks;
} AcquisitionLight;

void acquisition_light_init(AcquisitionLight *ctx);

/* Cada 2 s lee el LDR. Devuelve true si hay un resultado nuevo (valido o no). */
bool acquisition_light_update(AcquisitionLight *ctx);

/* ECO: alimenta el LDR solo durante cada lectura (true) o siempre (false). */
void acquisition_light_set_gated(AcquisitionLight *ctx, bool gated);

#endif
