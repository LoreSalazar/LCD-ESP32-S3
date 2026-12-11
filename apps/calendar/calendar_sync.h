/*
 * calendar_sync.h
 * Cuenta de calendario (correo + código privado) y descarga de eventos
 * desde Google Calendar en formato iCal (.ics) por HTTPS.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include <stdint.h>                            /* int16_t */

#define CAL_EMAIL_MAX   64                     /* Largo máximo del correo */
#define CAL_KEY_MAX     160                    /* Largo máximo del código privado (o URL completa) */
#define CAL_EVENTS_MAX  150                    /* Eventos que se guardan en memoria */
#define CAL_SUMMARY_MAX 64                     /* Largo del título de cada evento */

typedef struct {
    uint16_t year;                             /* Año */
    uint8_t month;                             /* 1..12 */
    uint8_t day;                               /* 1..31 */
    int16_t start_min;                         /* Minuto del día en que empieza (-1 = todo el día) */
    char summary[CAL_SUMMARY_MAX];             /* Título del evento */
} cal_event_t;

/* Resultado de una descarga: ok y un mensaje para mostrar. Se llama DESDE OTRA TAREA. */
typedef void (*cal_done_cb_t)(bool ok, const char *msg);

void calendar_sync_init(void);                 /* Lee la cuenta guardada */

const char *calendar_email(void);              /* Correo guardado ("" si no hay) */
const char *calendar_key(void);                /* Código privado guardado ("" si no hay) */
bool calendar_has_account(void);               /* true si hay correo guardado */
void calendar_set_account(const char *email, const char *key); /* Guarda la cuenta */

/* Inicia la descarga en segundo plano. false si ya hay una en curso o no hay WiFi. */
bool calendar_sync_start(cal_done_cb_t done);
bool calendar_sync_busy(void);                 /* true mientras descarga */

/* Eventos descargados, ordenados por fecha. Usar desde la tarea de LVGL. */
int calendar_event_count(void);
const cal_event_t *calendar_event_at(int index);
