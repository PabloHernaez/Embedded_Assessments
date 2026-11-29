#ifndef DRONE_TRACKER_ACQUISITION_API_H
#define DRONE_TRACKER_ACQUISITION_API_H

#include "model.h"

/* Copia el estado publicado. out debe apuntar a memoria valida. */
void acquisition_snapshot_get(AcquisitionSnapshot *out);

/* Inicia una nueva sesion de estadisticas de NORMAL. */
void acquisition_stats_begin(void);

/* Finaliza la sesion y descarta la ventana parcial. */
void acquisition_stats_end(void);

typedef enum {
    ACQ_PROFILE_NORMAL = 0,   /* IMU 6 ejes a 50 Hz y LDR siempre alimentado, como siempre */
    ACQ_PROFILE_ECO,          /* LDR alimentado solo durante cada lectura */
    ACQ_PROFILE_ECO_STILL     /* ECO y ademas IMU solo acelerometro a 10 Hz, navegacion congelada */
} AcqProfile;

/* Pide un perfil; no espera. Lo aplica el hilo de adquisicion en su siguiente vuelta. */
void acquisition_set_profile(AcqProfile profile);

#endif