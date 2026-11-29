/*
 * Estados Stop de la CPU para el modo ECO.
 *
 * Con CONFIG_PM la politica de Zephyr entra en Stop0/Stop1 (Stop2 esta
 * deshabilitado en el overlay) cuando el siguiente evento queda lejos. Aqui se
 * bloquean desde el arranque y main solo los permite en ECO-ESTACIONARIO con el
 * GPS callado: la RX de USART1 por interrupciones no despierta del Stop.
 *
 * Para el informe se usa la bandera hardware C1STOPF del PWR, leida y borrada
 * con el LL de STM32 (Zephyr no la borra), y el tiempo en Stop medido con los
 * avisos de PM sobre el contador del LPTIM, que sigue contando en Stop.
 */
#include "power.h"

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/pm/pm.h>
#include <zephyr/pm/policy.h>

#include <stm32_ll_pwr.h>

static bool allowed; /* solo lo toca main */

/* Ciclos del LPTIM; los avisos de PM los escriben con las interrupciones bloqueadas. */
static uint32_t entry_cycles;
static uint64_t stop_cycles;
static uint32_t window_start_cycles;

static void on_stop_entry(enum pm_state state)
{
    ARG_UNUSED(state);
    entry_cycles = k_cycle_get_32();
}

static void on_stop_exit(enum pm_state state)
{
    ARG_UNUSED(state);
    stop_cycles += k_cycle_get_32() - entry_cycles;
}

static struct pm_notifier stop_notifier = {
    .state_entry = on_stop_entry,
    .state_exit = on_stop_exit,
};

/* Antes de que corra ningun hilo: el idle no puede entrar en Stop hasta que main lo pida. */
static int power_init(void)
{
    pm_policy_state_lock_get(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
    pm_notifier_register(&stop_notifier);
    return 0;
}
SYS_INIT(power_init, PRE_KERNEL_1, 0);

void power_stop_allow(bool allow)
{
    if (allow == allowed) {
        return;
    }
    if (allow) {
        pm_policy_state_lock_put(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
    } else {
        pm_policy_state_lock_get(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
    }
    allowed = allow;
}

PowerReport power_report_take(void)
{
    const unsigned int key = irq_lock();
    const uint64_t in_stop = stop_cycles;
    const uint32_t now = k_cycle_get_32();
    const uint32_t window = now - window_start_cycles;

    stop_cycles = 0U;
    window_start_cycles = now;
    irq_unlock(key);

    const bool entered = LL_PWR_IsActiveFlag_C1STOP() != 0U;
    LL_PWR_ClearFlag_C1STOP_C1STB();

    const uint64_t permille = window == 0U ? 0U : in_stop * 1000U / window;
    return (PowerReport){
        .stop_allowed = allowed,
        .stop_entered = entered,
        .stop_permille = (uint16_t)MIN(permille, 1000U),
    };
}
