#include "motion.h"

#include <math.h>

#include "algorithm_config.h"

void motion_init(MotionDetector *ctx)
{
    *ctx = (MotionDetector){
        .moving = false,
        .pending_since_ms = -1,
        .rest_accel_norm = TRACKER_GRAVITY_MPS2,
    };
}

void motion_set_rest_norm(MotionDetector *ctx, float accel_norm)
{
    ctx->rest_accel_norm = accel_norm;
}

/* Cancela una transicion pendiente (fallo, saturacion o hueco). */
void motion_interrupt(MotionDetector *ctx)
{
    ctx->pending_since_ms = -1;
}

bool motion_update(MotionDetector *ctx, float accel_norm, float gyro_norm, int64_t now_ms)
{
    bool condition;
    int64_t confirmation_ms;

    if (ctx->moving) {
        /*
         * Reposo: giro bajo y |a| estable respecto a la primera muestra, sin
         * exigir que valga g (el offset cambia con la temperatura).
         */
        const float reference =
            ctx->pending_since_ms < 0 ? accel_norm : ctx->pending_accel_norm;
        condition =
            gyro_norm < TRACKER_REST_GYRO_MAX_DPS &&
            fabsf(accel_norm - reference) < TRACKER_REST_ACCEL_DELTA_MPS2 &&
            fabsf(accel_norm - TRACKER_GRAVITY_MPS2) < TRACKER_GRAVITY_TOLERANCE_MPS2;

        confirmation_ms = TRACKER_REST_CONFIRM_MS;
    } else {
        /* Para confirmar movimiento basta cualquiera de las dos. */
        condition =
            fabsf(accel_norm - ctx->rest_accel_norm) > TRACKER_MOTION_ACCEL_DELTA_MPS2 ||
            gyro_norm > TRACKER_MOTION_GYRO_MIN_DPS;

        confirmation_ms = TRACKER_MOTION_CONFIRM_MS;
    }

    if (!condition) {
        motion_interrupt(ctx);
        return ctx->moving;
    }

    if (ctx->pending_since_ms < 0) {
        /* Primera muestra de una posible transicion. */
        ctx->pending_since_ms = now_ms;
        ctx->pending_accel_norm = accel_norm;
    } else if (now_ms - ctx->pending_since_ms >= confirmation_ms) {
        ctx->moving = !ctx->moving;
        if (!ctx->moving) {
            ctx->rest_accel_norm = ctx->pending_accel_norm; /* nuevo reposo de referencia */
        }
        motion_interrupt(ctx);
    }

    return ctx->moving;
}
