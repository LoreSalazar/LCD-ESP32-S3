/*
 * sleep_store.c
 * Todo el registro se guarda como un solo bloque ("blob") en la NVS.
 */

#include "sleep_store.h"                       /* Interfaz pública */

#include <string.h>                            /* memset, memmove */
#include "storage.h"                           /* Partición "datos" */
#include "clock.h"                             /* Fecha actual */
#include "esp_log.h"                           /* Mensajes al monitor */

static const char *TAG = "sleep";              /* Etiqueta de los mensajes */
#define NS  "sueno"                            /* Espacio de nombres en la NVS */
#define KEY "registro"                         /* Clave del bloque */

static sleep_data_t s_data;                    /* Copia en RAM */

static void save(void)                         /* Escribe el bloque en la flash */
{
    nvs_handle_t h;
    if (storage_open(NS, true, &h) != ESP_OK) return;
    nvs_set_blob(h, KEY, &s_data, sizeof(s_data));
    nvs_commit(h);
    nvs_close(h);
}

void sleep_store_init(void)
{
    memset(&s_data, 0, sizeof(s_data));        /* Valores por defecto: */
    s_data.last_bed = 20;                      /* 23:00 */
    s_data.last_wake = 16;                     /* 07:00 */
    nvs_handle_t h;
    if (storage_open(NS, false, &h) != ESP_OK) return; /* Primera vez: sin datos */
    size_t len = sizeof(s_data);
    if (nvs_get_blob(h, KEY, &s_data, &len) != ESP_OK || len != sizeof(s_data)) {
        memset(&s_data, 0, sizeof(s_data));    /* Datos dañados o de otra versión */
        s_data.last_bed = 20;
        s_data.last_wake = 16;
    }
    nvs_close(h);
    ESP_LOGI(TAG, "Registro de sueno cargado");
}

const sleep_data_t *sleep_store_get(void) { return &s_data; }

time_t sleep_week_start_of(time_t t)
{
    struct tm tm;
    clock_local(t, &tm);
    const int since_monday = (tm.tm_wday + 6) % 7; /* 0 = lunes ... 6 = domingo */
    tm.tm_mday -= since_monday;                /* Lunes de esta semana... */
    tm.tm_hour = 10; tm.tm_min = 0; tm.tm_sec = 0; /* ...a las 10:00 */
    tm.tm_isdst = -1;
    time_t start = mktime(&tm);
    if (start > t) {                           /* Es lunes antes de las 10: la semana empezó el lunes pasado */
        tm.tm_mday -= 7;
        tm.tm_isdst = -1;
        start = mktime(&tm);
    }
    return start;
}

uint16_t sleep_store_week_avg(int *nights)
{
    uint32_t sum = 0;
    int n = 0;
    for (int i = 0; i < 7; i++) {
        if (s_data.mins[i]) { sum += s_data.mins[i]; n++; } /* Solo noches registradas */
    }
    if (nights) *nights = n;
    return n ? (uint16_t)(sum / n) : 0;
}

void sleep_store_set_night(int night, uint16_t minutes, uint8_t bed_pos, uint8_t wake_pos)
{
    if (night < 0 || night > 6) return;
    sleep_store_tick();                        /* Primero, por si ya cambió la semana */
    s_data.mins[night] = minutes;
    s_data.last_bed = bed_pos;
    s_data.last_wake = wake_pos;
    save();
}

bool sleep_store_tick(void)
{
    if (!clock_is_valid()) return false;       /* Sin hora real no se puede saber la semana */
    const uint32_t ws = (uint32_t)sleep_week_start_of(clock_now());
    if (s_data.week_start == ws) return false; /* Misma semana: nada que hacer */
    if (s_data.week_start == 0) {              /* Primera vez que se conoce la fecha */
        s_data.week_start = ws;                /* Lo registrado sin fecha cuenta para esta semana */
        save();
        return false;
    }
    int nights;                                /* Cambió la semana: */
    const uint16_t avg = sleep_store_week_avg(&nights);
    if (nights > 0) {                          /* ...se guarda el promedio en el historial */
        memmove(&s_data.hist[1], &s_data.hist[0], (SLEEP_HISTORY - 1) * sizeof(sleep_week_t));
        s_data.hist[0].week_start = s_data.week_start;
        s_data.hist[0].avg_min = avg;
        s_data.hist[0].nights = (uint8_t)nights;
        if (s_data.hist_n < SLEEP_HISTORY) s_data.hist_n++;
    }
    memset(s_data.mins, 0, sizeof(s_data.mins)); /* ...y la gráfica empieza de nuevo */
    s_data.week_start = ws;
    save();
    ESP_LOGI(TAG, "Semana nueva: promedio anterior %u min (%d noches)", avg, nights);
    return true;
}
