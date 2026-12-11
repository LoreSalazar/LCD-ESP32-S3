/*
 * calendar_sync.c
 * Descarga el calendario de Google en formato iCal y lo convierte en una lista de eventos.
 *
 * Dirección que se descarga:
 *   https://calendar.google.com/calendar/ical/<correo>/<private-código | public>/basic.ics
 * El "código privado" se copia en Google Calendar (en una computadora):
 *   Configuración -> tu calendario -> Integrar el calendario ->
 *   "Dirección secreta en formato iCal". Es la parte "private-xxxxxxxx".
 * Sin código, solo funciona si el calendario es público.
 *
 * El archivo .ics se procesa en pedacitos mientras llega (no se guarda completo),
 * así casi no usa memoria aunque el calendario sea grande.
 */

#include "calendar_sync.h"                     /* Interfaz pública */

#include <stdio.h>                             /* snprintf */
#include <stdlib.h>                            /* malloc, free, qsort, atoi */
#include <string.h>                            /* strncpy, strstr, strchr */
#include <time.h>                              /* mktime, localtime_r */
#include "freertos/FreeRTOS.h"                 /* Tareas */
#include "freertos/task.h"                     /* xTaskCreate */
#include "esp_http_client.h"                   /* Cliente HTTP(S) */
#include "esp_crt_bundle.h"                    /* Certificados para HTTPS */
#include "esp_log.h"                           /* Mensajes al monitor */
#include "esp_lvgl_port.h"                     /* Candado de LVGL */
#include "storage.h"                           /* Partición "datos" */
#include "clock.h"                             /* Fecha actual */
#include "wifi_manager.h"                      /* ¿Hay WiFi? */
#include "esp_heap_caps.h"                     /* Memoria en la PSRAM */

static const char *TAG = "calendar";           /* Etiqueta de los mensajes */
#define NS "calendario"                        /* Espacio de nombres en la NVS */
#define WINDOW_PAST_DAYS   31                  /* Se guardan eventos de hasta 1 mes atrás... */
#define WINDOW_FUTURE_DAYS 120                 /* ...y hasta 4 meses adelante */
#define MAX_REPEATS        200                 /* Repeticiones máximas que se revisan por evento */

/* ------------------------------------------------------------------ */
/*  Cuenta                                                            */
/* ------------------------------------------------------------------ */
static char s_email[CAL_EMAIL_MAX + 1];        /* Correo */
static char s_key[CAL_KEY_MAX + 1];            /* Código privado */

void calendar_sync_init(void)
{
    nvs_handle_t h;
    if (storage_open(NS, false, &h) != ESP_OK) return; /* Aún no hay cuenta */
    size_t len = sizeof(s_email);
    nvs_get_str(h, "correo", s_email, &len);   /* Lee el correo */
    len = sizeof(s_key);
    nvs_get_str(h, "codigo", s_key, &len);     /* Lee el código */
    nvs_close(h);
}

const char *calendar_email(void) { return s_email; }
const char *calendar_key(void)   { return s_key; }
bool calendar_has_account(void)  { return s_email[0] != '\0'; }

void calendar_set_account(const char *email, const char *key)
{
    strncpy(s_email, email, CAL_EMAIL_MAX);    /* Copia en RAM */
    s_email[CAL_EMAIL_MAX] = '\0';
    strncpy(s_key, key, CAL_KEY_MAX);
    s_key[CAL_KEY_MAX] = '\0';
    nvs_handle_t h;
    if (storage_open(NS, true, &h) != ESP_OK) return;
    nvs_set_str(h, "correo", s_email);         /* Guarda en la flash */
    nvs_set_str(h, "codigo", s_key);
    nvs_commit(h);
    nvs_close(h);
}

/* ------------------------------------------------------------------ */
/*  Eventos                                                           */
/* ------------------------------------------------------------------ */
static cal_event_t *s_events;                  /* Lista que ve la interfaz */
static int s_count;                            /* Cuántos eventos tiene */
static volatile bool s_busy;                   /* true mientras se descarga */
static cal_done_cb_t s_done;                   /* A quién avisar al terminar */

int calendar_event_count(void) { return s_count; }
const cal_event_t *calendar_event_at(int i) { return (i >= 0 && i < s_count) ? &s_events[i] : NULL; }
bool calendar_sync_busy(void) { return s_busy; }

/* Estado del lector de .ics (solo lo usa la tarea de descarga) */
typedef struct {
    cal_event_t *list;                         /* Eventos encontrados */
    int count;                                 /* Cuántos */
    char line[384];                            /* Línea que se está armando */
    int line_len;                              /* Largo de la línea */
    bool pending_nl;                           /* Hubo salto de línea: ¿la siguiente continúa esta? */
    bool in_event;                             /* Dentro de BEGIN:VEVENT ... END:VEVENT */
    struct tm start;                           /* Inicio del evento (hora local) */
    bool has_start, all_day;                   /* ¿Tiene inicio? ¿Es de todo el día? */
    char summary[CAL_SUMMARY_MAX];             /* Título */
    char freq;                                 /* Repetición: 'D','W','M','Y' o 0 */
    int interval, rcount;                      /* Cada cuánto y cuántas veces (0 = sin límite) */
    time_t until;                              /* Hasta cuándo (0 = sin límite) */
    time_t win_start, win_end;                 /* Ventana de fechas que se guardan */
} ics_t;

static time_t utc_to_time(int y, int mo, int d, int h, int mi, int s) /* Fecha UTC -> segundos */
{
    /* Días desde 1970 (algoritmo de Howard Hinnant, sin depender de la zona horaria) */
    y -= mo <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const long days = (long)era * 146097 + doe - 719468;
    return (time_t)days * 86400 + h * 3600 + mi * 60 + s;
}

static bool parse_dt(const char *params, const char *v, struct tm *out, bool *all_day) /* "20261206T150000Z" */
{
    int y, mo, d, h = 0, mi = 0, s = 0;
    if (sscanf(v, "%4d%2d%2d", &y, &mo, &d) != 3) return false; /* Fecha */
    *all_day = (strchr(v, 'T') == NULL) || (params && strstr(params, "VALUE=DATE") && !strstr(params, "DATE-TIME"));
    if (!*all_day) sscanf(v + 9, "%2d%2d%2d", &h, &mi, &s); /* Hora (después de la T) */
    if (!*all_day && strchr(v, 'Z')) {         /* Termina en Z: es hora UTC */
        time_t t = utc_to_time(y, mo, d, h, mi, s);
        clock_local(t, out);                   /* La pasamos a hora de México */
    } else {                                   /* Fecha local (o TZID, que tratamos como local) */
        memset(out, 0, sizeof(*out));
        out->tm_year = y - 1900; out->tm_mon = mo - 1; out->tm_mday = d;
        out->tm_hour = h; out->tm_min = mi; out->tm_sec = s;
        out->tm_isdst = -1;
        mktime(out);                           /* Completa el día de la semana */
    }
    return true;
}

static void unescape(const char *src, char *dst, size_t len) /* "\," -> "," y "\n" -> " " */
{
    size_t n = 0;
    for (; *src && n < len - 1; src++) {
        if (*src == '\\' && src[1]) {          /* Carácter escapado */
            src++;
            dst[n++] = (*src == 'n' || *src == 'N') ? ' ' : *src;
        } else {
            dst[n++] = *src;
        }
    }
    dst[n] = '\0';
}

static void add_occurrence(ics_t *p, const struct tm *tm) /* Agrega una fecha del evento a la lista */
{
    if (p->count >= CAL_EVENTS_MAX) return;    /* Lista llena */
    cal_event_t *e = &p->list[p->count++];
    e->year = tm->tm_year + 1900;
    e->month = tm->tm_mon + 1;
    e->day = tm->tm_mday;
    e->start_min = p->all_day ? -1 : (int16_t)(tm->tm_hour * 60 + tm->tm_min);
    strncpy(e->summary, p->summary[0] ? p->summary : "(sin titulo)", CAL_SUMMARY_MAX - 1);
    e->summary[CAL_SUMMARY_MAX - 1] = '\0';
}

static void finish_event(ics_t *p)             /* Llegó END:VEVENT */
{
    if (!p->has_start) return;
    struct tm tm = p->start;
    const int step = p->interval > 0 ? p->interval : 1;
    const int limit = p->freq ? MAX_REPEATS : 1; /* Sin repetición: solo una vez */
    if ((p->freq == 'D' || p->freq == 'W') && p->rcount == 0) { /* Diario o semanal muy antiguo: */
        const long period = (p->freq == 'D' ? 1L : 7L) * step;  /* días entre repeticiones */
        const time_t t0 = mktime(&tm);
        if (t0 < p->win_start) {               /* salta directo a la ventana */
            const long skip = (long)((p->win_start - t0) / 86400L) / period;
            tm.tm_mday += skip * period;
            tm.tm_isdst = -1;
        }
    }
    for (int i = 0; i < limit; i++) {
        time_t t = mktime(&tm);                /* Fecha de esta repetición */
        if (t > p->win_end) break;             /* Ya pasó la ventana */
        if (p->until && t > p->until) break;   /* Ya terminó la repetición */
        if (p->rcount && i >= p->rcount) break; /* Ya se repitió las veces indicadas */
        if (t >= p->win_start) add_occurrence(p, &tm); /* Dentro de la ventana: se guarda */
        switch (p->freq) {                     /* Siguiente repetición */
            case 'D': tm.tm_mday += step; break;
            case 'W': tm.tm_mday += 7 * step; break;
            case 'M': tm.tm_mon += step; break;
            case 'Y': tm.tm_year += step; break;
            default: i = limit; break;         /* No se repite */
        }
        tm.tm_isdst = -1;
    }
}

static void process_line(ics_t *p, char *line) /* Procesa una línea completa "NOMBRE;params:valor" */
{
    char *colon = strchr(line, ':');           /* Separa nombre y valor */
    if (colon == NULL) return;
    *colon = '\0';
    const char *value = colon + 1;
    char *semi = strchr(line, ';');            /* Parámetros (opcionales) */
    const char *params = NULL;
    if (semi) { *semi = '\0'; params = semi + 1; }

    if (strcmp(line, "BEGIN") == 0 && strcmp(value, "VEVENT") == 0) { /* Empieza un evento */
        p->in_event = true;
        p->has_start = false; p->all_day = false;
        p->summary[0] = '\0';
        p->freq = 0; p->interval = 1; p->rcount = 0; p->until = 0;
    } else if (!p->in_event) {
        return;                                /* Fuera de eventos no nos interesa nada */
    } else if (strcmp(line, "END") == 0 && strcmp(value, "VEVENT") == 0) { /* Termina el evento */
        finish_event(p);
        p->in_event = false;
    } else if (strcmp(line, "DTSTART") == 0) { /* Inicio */
        p->has_start = parse_dt(params, value, &p->start, &p->all_day);
    } else if (strcmp(line, "SUMMARY") == 0) { /* Título */
        unescape(value, p->summary, sizeof(p->summary));
    } else if (strcmp(line, "RRULE") == 0) {   /* Regla de repetición, ej. FREQ=WEEKLY;COUNT=10 */
        const char *f = strstr(value, "FREQ=");
        if (f) {
            f += 5;
            p->freq = (strncmp(f, "DAILY", 5) == 0) ? 'D' : (strncmp(f, "WEEKLY", 6) == 0) ? 'W' :
                      (strncmp(f, "MONTHLY", 7) == 0) ? 'M' : (strncmp(f, "YEARLY", 6) == 0) ? 'Y' : 0;
        }
        const char *iv = strstr(value, "INTERVAL=");
        if (iv) p->interval = atoi(iv + 9);
        const char *ct = strstr(value, "COUNT=");
        if (ct) p->rcount = atoi(ct + 6);
        const char *un = strstr(value, "UNTIL=");
        if (un) {
            struct tm tu; bool ad;
            if (parse_dt(NULL, un + 6, &tu, &ad)) {
                if (ad) { tu.tm_hour = 23; tu.tm_min = 59; } /* Hasta el final de ese día */
                p->until = mktime(&tu);
            }
        }
    }
}

static void feed(ics_t *p, const char *data, int len) /* Recibe un pedazo del archivo */
{
    for (int i = 0; i < len; i++) {
        char c = data[i];
        if (c == '\r') continue;               /* Se ignoran los \r */
        if (p->pending_nl) {                   /* Lo anterior fue un salto de línea */
            p->pending_nl = false;
            if (c == ' ' || c == '\t') continue; /* Línea "doblada": continúa la anterior */
            p->line[p->line_len] = '\0';
            process_line(p, p->line);          /* Línea completa */
            p->line_len = 0;
        }
        if (c == '\n') { p->pending_nl = true; continue; }
        if (p->line_len < (int)sizeof(p->line) - 1) p->line[p->line_len++] = c; /* Se agrega (si cabe) */
    }
}

static int cmp_events(const void *a, const void *b) /* Orden por fecha y hora */
{
    const cal_event_t *x = a, *y = b;
    long kx = (long)x->year * 10000 + x->month * 100 + x->day;
    long ky = (long)y->year * 10000 + y->month * 100 + y->day;
    if (kx != ky) return kx < ky ? -1 : 1;
    return x->start_min - y->start_min;
}

static void build_url(char *url, size_t len)   /* Arma la dirección del .ics */
{
    if (strncmp(s_key, "http", 4) == 0) {      /* Pegaron la dirección completa */
        snprintf(url, len, "%s", s_key);
        return;
    }
    char email[CAL_EMAIL_MAX * 3 + 1];         /* El @ se escribe como %40 en la dirección */
    size_t n = 0;
    for (const char *c = s_email; *c && n < sizeof(email) - 4; c++) {
        if (*c == '@') { memcpy(&email[n], "%40", 3); n += 3; }
        else if (*c != ' ') email[n++] = *c;
    }
    email[n] = '\0';
    const char *k = s_key;
    char vis[CAL_KEY_MAX + 16];
    if (k[0] == '\0') snprintf(vis, sizeof(vis), "public");                 /* Calendario público */
    else if (strncmp(k, "private-", 8) == 0) snprintf(vis, sizeof(vis), "%s", k); /* Ya trae "private-" */
    else snprintf(vis, sizeof(vis), "private-%s", k);                       /* Solo el código */
    snprintf(url, len, "https://calendar.google.com/calendar/ical/%s/%s/basic.ics", email, vis);
}

static void finish(bool ok, const char *msg, cal_event_t *list, int count) /* Entrega el resultado */
{
    if (lvgl_port_lock(0)) {                   /* Cambiamos la lista con el candado tomado */
        if (ok) {
            free(s_events);                    /* Lista vieja */
            s_events = list;                   /* Lista nueva */
            s_count = count;
            list = NULL;
        }
        s_busy = false;
        if (s_done) s_done(ok, msg);           /* Avisa a la interfaz */
        lvgl_port_unlock();
    }
    free(list);                                /* Si falló, se tira la lista nueva */
}

static void sync_once(void)                    /* Una descarga completa */
{
    char *url = malloc(512);
    ics_t *p = calloc(1, sizeof(ics_t));
    char *buf = malloc(1024);
    cal_event_t *list = malloc(CAL_EVENTS_MAX * sizeof(cal_event_t));
    char msg[64];
    bool ok = false;
    if (!url || !p || !buf || !list) {
        snprintf(msg, sizeof(msg), "Sin memoria");
        goto out;
    }
    build_url(url, 512);
    ESP_LOGI(TAG, "Descargando calendario");

    p->list = list;
    time_t now = clock_now();
    p->win_start = now - WINDOW_PAST_DAYS * 86400L;   /* Ventana de fechas */
    p->win_end = now + WINDOW_FUTURE_DAYS * 86400L;

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 15000,                   /* 15 s máximo de espera */
        .buffer_size = 2048,                   /* Búfer de recepción */
        .max_redirection_count = 5,            /* Google redirige a otra dirección */
        .crt_bundle_attach = esp_crt_bundle_attach, /* Certificados para HTTPS */
    };
    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (cli == NULL) { snprintf(msg, sizeof(msg), "No se pudo iniciar HTTP"); goto out; }

    int status = 0;
    for (int tries = 0; tries < 5; tries++) {  /* Sigue las redirecciones */
        if (esp_http_client_open(cli, 0) != ESP_OK) { status = -1; break; }
        esp_http_client_fetch_headers(cli);
        status = esp_http_client_get_status_code(cli);
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            esp_http_client_set_redirection(cli); /* Nueva dirección */
            esp_http_client_close(cli);
            continue;
        }
        break;
    }
    if (status == 200) {                       /* Correcto: se lee por pedazos */
        int n;
        while ((n = esp_http_client_read(cli, buf, 1024)) > 0) {
            feed(p, buf, n);
        }
        feed(p, "\n", 1);                      /* Procesa la última línea */
        qsort(list, p->count, sizeof(cal_event_t), cmp_events); /* Ordena por fecha */
        snprintf(msg, sizeof(msg), "%d eventos descargados", p->count);
        ok = true;
    } else if (status == -1) {
        snprintf(msg, sizeof(msg), "Sin conexion con Google");
    } else if (status == 403 || status == 404) {
        snprintf(msg, sizeof(msg), "Calendario no encontrado o privado (%d)", status);
    } else {
        snprintf(msg, sizeof(msg), "Error del servidor (%d)", status);
    }
    esp_http_client_close(cli);
    esp_http_client_cleanup(cli);
    ESP_LOGI(TAG, "%s", msg);

out:
    finish(ok, msg, ok ? list : NULL, ok ? p->count : 0);
    if (!ok) free(list);
    free(url); free(p); free(buf);
}

/* Una sola tarea que vive siempre y duerme hasta que le piden descargar.
   Su pila (8 KB, la necesita HTTPS) está en la PSRAM para no gastar la RAM interna,
   que el WiFi y la pantalla necesitan. */
#define SYNC_STACK 8192
static TaskHandle_t s_task;                    /* Tarea de descarga */
static StaticTask_t s_task_tcb;                /* Datos de la tarea (RAM interna) */

static void sync_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY); /* Duerme hasta que pidan una descarga */
        sync_once();
    }
}

bool calendar_sync_start(cal_done_cb_t done)
{
    if (s_busy || !calendar_has_account() || !wifi_manager_is_connected()) return false;
    if (s_task == NULL) {                      /* La primera vez se crea la tarea */
        StackType_t *stack = heap_caps_malloc(SYNC_STACK, MALLOC_CAP_SPIRAM);
        if (stack == NULL) return false;
        s_task = xTaskCreateStaticPinnedToCore(sync_task, "cal_sync", SYNC_STACK, NULL, 4,
                                               stack, &s_task_tcb, tskNO_AFFINITY);
        if (s_task == NULL) { free(stack); return false; }
    }
    s_busy = true;
    s_done = done;
    xTaskNotifyGive(s_task);                   /* Despierta a la tarea */
    return true;
}
