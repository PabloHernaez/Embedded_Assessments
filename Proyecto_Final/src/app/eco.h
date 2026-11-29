#ifndef DRONE_TRACKER_APP_ECO_H
#define DRONE_TRACKER_APP_ECO_H

#include "model.h"

/*
 * Subestado del modo ECO (ADVANCED). C puro: lo llama main en cada vuelta de
 * 100 ms con las copias de los servicios.
 *
 * ACTIVO -> ESTACIONARIO: IDLE, IMU valida y calibrada, durante
 *   ECO_STATIONARY_HOLD_MS seguidos. Se guarda la aceleracion de ese momento.
 * ESTACIONARIO -> ACTIVO: |a - a_ref| > ECO_WAKE_ACCEL_MPS2 en una muestra,
 *   IMU invalida o estado distinto de IDLE. Con el giroscopio parado el detector
 *   de movimiento no sirve: |a| apenas cambia al inclinar o levantar despacio.
 */

#define ECO_STATIONARY_HOLD_MS 10000

#define ECO_WAKE_ACCEL_MPS2 0.5f /* ~3 grados de inclinacion */

typedef struct {
    EcoState state;
    int64_t since_ms;      /* entrada en el subestado actual */
    int64_t still_since_ms; /* inicio de la racha quieta en ACTIVO; -1 si no hay */
    Vec3f accel_ref_mps2;  /* aceleracion al entrar en ESTACIONARIO */
} EcoCtx;

/* Devuelve el subestado para esta vuelta. Fuera de APP_MODE_ECO, siempre ECO_OFF. */
EcoState eco_update(EcoCtx *ctx, AppMode mode, const AcquisitionSnapshot *acq,
                    const TrackerStatus *status, int64_t now_ms);

#endif
