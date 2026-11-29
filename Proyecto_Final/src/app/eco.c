#include "eco.h"

static float distance_sq(Vec3f a, Vec3f b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;

    return dx * dx + dy * dy + dz * dz;
}

static void enter(EcoCtx *ctx, EcoState state, int64_t now_ms)
{
    ctx->state = state;
    ctx->since_ms = now_ms;
    ctx->still_since_ms = -1;
}

EcoState eco_update(EcoCtx *ctx, AppMode mode, const AcquisitionSnapshot *acq,
                    const TrackerStatus *status, int64_t now_ms)
{
    const bool imu_ok = acq->imu.quality.valid && !acq->imu.calibration_pending;

    if (mode != APP_MODE_ECO) {
        enter(ctx, ECO_OFF, now_ms);
        return ECO_OFF;
    }

    switch (ctx->state) {
    case ECO_OFF:
        enter(ctx, ECO_ACTIVE, now_ms);
        break;

    case ECO_ACTIVE:
        if (status->state != TRACKER_STATE_IDLE || !imu_ok) {
            ctx->still_since_ms = -1;
        } else if (ctx->still_since_ms < 0) {
            ctx->still_since_ms = now_ms;
        } else if (now_ms - ctx->still_since_ms >= ECO_STATIONARY_HOLD_MS) {
            enter(ctx, ECO_STATIONARY, now_ms);
            ctx->accel_ref_mps2 = acq->imu.accel_mps2;
        }
        break;

    case ECO_STATIONARY:
        if (!imu_ok || status->state != TRACKER_STATE_IDLE ||
            distance_sq(acq->imu.accel_mps2, ctx->accel_ref_mps2) >
                ECO_WAKE_ACCEL_MPS2 * ECO_WAKE_ACCEL_MPS2) {
            enter(ctx, ECO_ACTIVE, now_ms);
        }
        break;
    }
    return ctx->state;
}
