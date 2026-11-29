#include <stdio.h>

#include "eco.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Linea %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

/* IMU valida y calibrada, placa plana. */
static AcquisitionSnapshot still_board(void)
{
    return (AcquisitionSnapshot){
        .imu = { .quality = { .valid = true, .last_good_ms = 0 },
                 .accel_mps2 = { 0.0f, 0.0f, 9.81f } },
    };
}

static const TrackerStatus idle = { .state = TRACKER_STATE_IDLE, .flags = 0x00C0 };

/* Lleva ctx a ESTACIONARIO: entrada en ECO en t0 y 10 s quieta. */
static EcoState settle(EcoCtx *ctx, const AcquisitionSnapshot *acq, int64_t t0)
{
    (void)eco_update(ctx, APP_MODE_ECO, acq, &idle, t0);
    (void)eco_update(ctx, APP_MODE_ECO, acq, &idle, t0 + 100);
    return eco_update(ctx, APP_MODE_ECO, acq, &idle, t0 + 100 + ECO_STATIONARY_HOLD_MS);
}

static int hold_tests(void)
{
    EcoCtx ctx = { .state = ECO_OFF, .still_since_ms = -1 };
    AcquisitionSnapshot acq = still_board();

    /* Fuera de ECO siempre OFF. */
    CHECK(eco_update(&ctx, APP_MODE_NORMAL, &acq, &idle, 0) == ECO_OFF);

    /* Al entrar: ACTIVO; la racha quieta empieza en la vuelta siguiente. */
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 1000) == ECO_ACTIVE);
    CHECK(ctx.since_ms == 1000);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 1100) == ECO_ACTIVE);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 1100 + ECO_STATIONARY_HOLD_MS - 1) == ECO_ACTIVE);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 1100 + ECO_STATIONARY_HOLD_MS) == ECO_STATIONARY);
    CHECK(ctx.since_ms == 1100 + ECO_STATIONARY_HOLD_MS);

    /* Un instante en FLYING reinicia la racha. */
    ctx = (EcoCtx){ .state = ECO_OFF, .still_since_ms = -1 };
    const TrackerStatus flying = { .state = TRACKER_STATE_FLYING };
    (void)eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 0);
    (void)eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 100);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &flying, 5000) == ECO_ACTIVE);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 5100) == ECO_ACTIVE);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 100 + ECO_STATIONARY_HOLD_MS) == ECO_ACTIVE);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, 5100 + ECO_STATIONARY_HOLD_MS) == ECO_STATIONARY);

    /* Sin calibrar o con IMU invalida no se entra. */
    ctx = (EcoCtx){ .state = ECO_OFF, .still_since_ms = -1 };
    acq.imu.calibration_pending = true;
    CHECK(settle(&ctx, &acq, 0) == ECO_ACTIVE);
    acq = still_board();
    acq.imu.quality.valid = false;
    ctx = (EcoCtx){ .state = ECO_OFF, .still_since_ms = -1 };
    CHECK(settle(&ctx, &acq, 0) == ECO_ACTIVE);
    return 0;
}

static int wake_tests(void)
{
    EcoCtx ctx = { .state = ECO_OFF, .still_since_ms = -1 };
    AcquisitionSnapshot acq = still_board();
    const int64_t t = 100 + ECO_STATIONARY_HOLD_MS;

    CHECK(settle(&ctx, &acq, 0) == ECO_STATIONARY);

    /* Ruido por debajo de 0,5 m/s2 (0,3 en x y 0,3 en z: 0,42): sigue quieta. */
    acq.imu.accel_mps2 = (Vec3f){ 0.3f, 0.0f, 9.51f };
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, t + 100) == ECO_STATIONARY);

    /* Inclinacion de ~4 grados: |a - a_ref| ~ 0,68 m/s2 aunque |a| no cambie. */
    acq.imu.accel_mps2 = (Vec3f){ 0.68f, 0.0f, 9.786f };
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, t + 200) == ECO_ACTIVE);
    CHECK(ctx.since_ms == t + 200);

    /* IMU invalida o PROBLEM: despierta. */
    const TrackerStatus problem = { .state = TRACKER_STATE_PROBLEM };
    acq = still_board();
    ctx = (EcoCtx){ .state = ECO_OFF, .still_since_ms = -1 };
    CHECK(settle(&ctx, &acq, 0) == ECO_STATIONARY);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &problem, t + 100) == ECO_ACTIVE);
    ctx = (EcoCtx){ .state = ECO_OFF, .still_since_ms = -1 };
    CHECK(settle(&ctx, &acq, 0) == ECO_STATIONARY);
    acq.imu.quality.valid = false;
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, t + 100) == ECO_ACTIVE);

    /* Salir de ECO desde ESTACIONARIO: OFF, y al volver empieza en ACTIVO. */
    acq = still_board();
    ctx = (EcoCtx){ .state = ECO_OFF, .still_since_ms = -1 };
    CHECK(settle(&ctx, &acq, 0) == ECO_STATIONARY);
    CHECK(eco_update(&ctx, APP_MODE_TEST, &acq, &idle, t + 100) == ECO_OFF);
    CHECK(eco_update(&ctx, APP_MODE_ECO, &acq, &idle, t + 200) == ECO_ACTIVE);
    return 0;
}

int main(void)
{
    const int failed = hold_tests() || wake_tests();

    if (!failed) {
        printf("eco: OK\n");
    }
    return failed;
}
