/*
 * clock.c
 * Zona horaria del centro de México y sincronización por SNTP cuando hay IP.
 */

#include "clock.h"                             /* Interfaz pública */

#include <stdio.h>                             /* snprintf */
#include <stdlib.h>                            /* setenv */
#include <sys/time.h>                          /* struct timeval */
#include "esp_event.h"                         /* Eventos de IP */
#include "esp_netif.h"                         /* IP_EVENT */
#include "esp_netif_sntp.h"                    /* SNTP de ESP-IDF */
#include "esp_log.h"                           /* Mensajes al monitor */

static const char *TAG = "clock";              /* Etiqueta de los mensajes */
static void (*s_on_synced)(void);              /* Aviso para las apps cuando llega la hora */
static bool s_sntp_started = false;            /* SNTP solo se inicia una vez */

static const char *MESES[12] = { "ene", "feb", "mar", "abr", "may", "jun",
                                 "jul", "ago", "sep", "oct", "nov", "dic" };

static void sntp_synced_cb(struct timeval *tv) /* Lo llama SNTP al recibir la hora */
{
    (void)tv;                                  /* No se usa */
    ESP_LOGI(TAG, "Hora sincronizada por internet");
    if (s_on_synced) {                         /* Avisa a quien se haya registrado */
        s_on_synced();
    }
}

static void on_got_ip(void *arg, esp_event_base_t base, int32_t id, void *data) /* Ya hay IP */
{
    (void)arg; (void)base; (void)id; (void)data;
    if (s_sntp_started) {                      /* Ya estaba iniciado: SNTP se resincroniza solo */
        return;
    }
    s_sntp_started = true;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org"); /* Servidor público de hora */
    cfg.sync_cb = sntp_synced_cb;              /* Avísame cuando llegue la hora */
    esp_netif_sntp_init(&cfg);                 /* Arranca en segundo plano */
    ESP_LOGI(TAG, "SNTP iniciado");
}

void clock_init(void (*on_synced)(void))
{
    s_on_synced = on_synced;                   /* Guarda el aviso */
    setenv("TZ", "CST6", 1);                   /* Centro de México: UTC-6, sin horario de verano */
    tzset();                                   /* Aplica la zona horaria */
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_got_ip, NULL); /* Espera la IP */
}

bool clock_is_valid(void)
{
    struct tm t;
    clock_local(time(NULL), &t);               /* Fecha actual del sistema */
    return t.tm_year + 1900 >= 2024;           /* Antes de sincronizar la placa cree que es 1970 */
}

time_t clock_now(void) { return time(NULL); }  /* Hora del sistema */

void clock_local(time_t t, struct tm *out) { localtime_r(&t, out); } /* A hora local */

const char *clock_month_short(int month)
{
    return (month >= 1 && month <= 12) ? MESES[month - 1] : "?"; /* 1..12 */
}

void clock_format_date(time_t t, char *buf, size_t len)
{
    struct tm tm;
    clock_local(t, &tm);                       /* A hora local */
    snprintf(buf, len, "%d %s %d", tm.tm_mday, MESES[tm.tm_mon], tm.tm_year + 1900); /* "6 dic 2026" */
}
