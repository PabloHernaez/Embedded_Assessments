#ifndef DRONE_TRACKER_MOTION_H
#define DRONE_TRACKER_MOTION_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool moving;
    int64_t pending_since_ms;
    float pending_accel_norm; /* |a| de la primera muestra de la transicion */
    float rest_accel_norm;    /* |a| en reposo: g0 de la calibracion y luego cada reposo */
} MotionDetector;

/* Inicializar una vez al arrancar. */
void motion_init(MotionDetector *ctx);

/* Cancela una transicion pendiente (fallo, saturacion o hueco). */
void motion_interrupt(MotionDetector *ctx);

/* |a| en reposo medido (|g0| de la calibracion); por defecto, g. */
void motion_set_rest_norm(MotionDetector *ctx, float accel_norm);

/*
 * Procesar una muestra NEW utilizable.
 *
 * accel_norm:  magnitud de aceleracion con gravedad, en m/s2.
 * gyro_norm:   magnitud del giro ya corregido, en grados/s.
 *                  Las normas deben ser finitas y no negativas.
 * now_ms:      tiempo del kernel, en milisegundos.
 *
 * NO_NEW: no llamar a esta funcion.
 * Error, saturacion o hueco >50 ms: el llamador debe ejecutar
 * motion_interrupt antes de comenzar otra secuencia.
 *
 * Devuelve el estado de movimiento confirmado.
 */
bool motion_update(MotionDetector *ctx,
                   float accel_norm,
                   float gyro_norm,
                   int64_t now_ms);

#endif
