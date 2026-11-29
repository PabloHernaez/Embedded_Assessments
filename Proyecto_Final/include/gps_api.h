#ifndef DRONE_TRACKER_GPS_API_H
#define DRONE_TRACKER_GPS_API_H

#include "model.h"

/* Copia el estado publicado. out debe apuntar a memoria valida. */
void gps_snapshot_get(GpsSnapshot *out);

/*
 * Pide el standby del modulo (MTK3339, $PMTK161) o que vuelva a hablar; no espera.
 * En standby el modulo calla y se conserva la ultima posicion. El hilo GPS envia
 * los comandos y los repite mientras lo que llega por NMEA no coincida con lo
 * pedido. Se puede llamar desde cualquier hilo.
 */
void gps_set_standby(bool standby);

#endif
