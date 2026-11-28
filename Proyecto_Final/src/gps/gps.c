/*
 * Servicio GPS (P1). USART1 a 9600 8N1 (RX en PB7, TX en PB6, ver overlay). La
 * ISR junta bytes hasta el LF y entrega cada linea a una cola; un hilo de
 * prioridad 5 la pasa por el parser NMEA (nmea.c) y publica un GpsSnapshot.
 * Con gps_set_standby el mismo hilo pone el modulo en standby con un comando
 * PMTK y lo despierta despues.
 */
#include "gps_api.h"
#include "nmea.h"

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/task_wdt/task_wdt.h>

#define GPS_LINE_MAX      128 /* NMEA admite 82 caracteres; el resto se descarta */
#define GPS_QUEUE_LINES   4
#define GPS_STACK_SIZE    1536
#define GPS_PRIORITY      5
#define GPS_WAIT_MS       1000 /* sin NMEA el hilo despierta igual para su watchdog */
#define GPS_WDT_MS        3000
#define GPS_CMD_RETRY_MS  1500 /* margen para que el modulo aplique un comando */
#define GPS_CMD_SETTLE_MS 1000 /* frases ya en camino cuando sale un comando */
#define GPS_SILENT_MS     3000 /* sin NMEA y sin pedir standby: se despierta al modulo */

/* Comandos PMTK del MTK3339 (Adafruit Ultimate GPS v3, PA6H). */
static const char pmtk_standby[] = "$PMTK161,0*28\r\n";
static const char pmtk_wake[] = "$PMTK000*32\r\n"; /* cualquier byte lo despierta */

static const struct device *const gps_uart = DEVICE_DT_GET(DT_NODELABEL(usart1));

K_MSGQ_DEFINE(gps_lines, GPS_LINE_MAX, GPS_QUEUE_LINES, 1);
K_MUTEX_DEFINE(gps_lock);

static GpsSnapshot published = {
    .last_nmea_ms = -1,
    .last_fix_ms = -1,
};

static atomic_t standby_requested;

/*
 * Lo que el hilo sabe del modulo; solo lo toca el hilo GPS. El modulo conserva
 * su standby aunque el micro se reinicie, asi que se decide por lo que llega.
 */
static struct {
    int64_t last_cmd_ms;  /* ultimo comando enviado; -1 si ninguno */
    int64_t sleep_cmd_ms; /* ultimo standby enviado */
    bool sleeping;        /* se le pidio standby */
} module = { .last_cmd_ms = -1 };

void gps_set_standby(bool standby)
{
    (void)atomic_set(&standby_requested, standby ? 1 : 0);
}

void gps_snapshot_get(GpsSnapshot *out)
{
    k_mutex_lock(&gps_lock, K_FOREVER);
    *out = published;
    k_mutex_unlock(&gps_lock);
}

/* ISR de RX: drena la FIFO sin esperar bytes futuros. */
static void gps_isr(const struct device *dev, void *user_data)
{
    static char line[GPS_LINE_MAX];
    static size_t len;
    static bool too_long;
    uint8_t c;

    ARG_UNUSED(user_data);
    (void)uart_irq_update(dev);

    while (uart_irq_rx_ready(dev) && uart_fifo_read(dev, &c, 1) == 1) {
        if (c == '\n') {
            if (!too_long && len > 0) {
                line[len] = '\0';
                (void)k_msgq_put(&gps_lines, line, K_NO_WAIT); /* cola llena: se pierde */
            }
            len = 0;
            too_long = false;
        } else if (c != '\r') {
            if (len < sizeof(line) - 1) {
                line[len++] = (char)c;
            } else {
                too_long = true;
            }
        }
    }
}

/* Solo este hilo escribe published: se parsea sobre una copia y se publica de una vez. */
static void process_line(char *line)
{
    if (!nmea_checksum_ok(line)) {
        return;
    }

    GpsSnapshot next = published;
    next.last_nmea_ms = k_uptime_get(); /* enlace vivo, haya fix o no */
    if (nmea_parse_gga(line, &next) && next.fix_valid) {
        next.last_fix_ms = next.last_nmea_ms;
    }

    k_mutex_lock(&gps_lock, K_FOREVER);
    published = next;
    k_mutex_unlock(&gps_lock);
}

/* Escribe un comando completo; ~1 ms por caracter a 9600, solo en transiciones. */
static void send_command(const char *cmd, int64_t now_ms)
{
    for (const char *c = cmd; *c != '\0'; ++c) {
        uart_poll_out(gps_uart, (unsigned char)*c);
    }
    module.last_cmd_ms = now_ms;
}

/*
 * Publica el standby. Al despertar, la edad del enlace cuenta desde la orden: el
 * modulo tiene los 10 s de la regla de enlace perdido para volver a hablar.
 */
static void publish_standby(bool standby, int64_t now_ms)
{
    k_mutex_lock(&gps_lock, K_FOREVER);
    published.standby = standby;
    if (!standby) {
        published.last_nmea_ms = now_ms;
    }
    k_mutex_unlock(&gps_lock);
}

/*
 * Lleva el modulo a lo pedido mirando lo que llega por NMEA, sin leer las
 * respuestas $PMTK001. Actua en cualquier modo y envia como mucho un comando
 * cada 1,5 s:
 *   standby pedido      si sigue hablando tras el standby, se repite
 *   se deja de pedir    se despierta enseguida
 *   callado 3 s         sin pedir standby (p. ej. el micro se reinicio con el
 *                       modulo dormido), se vuelve a despertar
 */
static void reconcile_standby(int64_t now_ms)
{
    const bool want_standby = atomic_get(&standby_requested) != 0;
    const int64_t last_nmea_ms = published.last_nmea_ms; /* solo lo escribe este hilo */

    if (module.last_cmd_ms >= 0 && now_ms - module.last_cmd_ms < GPS_CMD_RETRY_MS) {
        return;
    }

    if (want_standby) {
        if (!module.sleeping || last_nmea_ms > module.sleep_cmd_ms + GPS_CMD_SETTLE_MS) {
            send_command(pmtk_standby, now_ms);
            module.sleeping = true;
            module.sleep_cmd_ms = now_ms;
            publish_standby(true, now_ms);
        }
    } else if (module.sleeping) {
        module.sleeping = false;
        publish_standby(false, now_ms);
        send_command(pmtk_wake, now_ms);
    } else if (now_ms - MAX(last_nmea_ms, 0) >= GPS_SILENT_MS) {
        send_command(pmtk_wake, now_ms);
    }
}

static void gps_entry(void *p1, void *p2, void *p3)
{
    char line[GPS_LINE_MAX];

    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    /* Sin UART el hilo sigue vivo: el enlace se vera caido por last_nmea_ms. */
    const bool uart_ok = device_is_ready(gps_uart) &&
                         uart_irq_callback_user_data_set(gps_uart, gps_isr, NULL) == 0;
    if (uart_ok) {
        uart_irq_rx_enable(gps_uart);
    }

    const int wdt = task_wdt_add(GPS_WDT_MS, NULL, NULL);

    while (true) {
        (void)task_wdt_feed(wdt);
        if (k_msgq_get(&gps_lines, line, K_MSEC(GPS_WAIT_MS)) == 0) {
            process_line(line);
        }
        if (uart_ok) {
            reconcile_standby(k_uptime_get());
        }
    }
}

K_THREAD_DEFINE(gps_tid, GPS_STACK_SIZE, gps_entry, NULL, NULL, NULL, GPS_PRIORITY, 0, 0);
