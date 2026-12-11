/*
 * sleep_store.h
 * Registro de sueño guardado en la partición "datos" (sobrevive a los apagones).
 * Una semana va del lunes a las 10:00 al siguiente lunes a las 10:00.
 * Al empezar una semana nueva se guarda el promedio de la anterior en el historial
 * y la gráfica vuelve a empezar.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include <stdint.h>                            /* uint16_t, uint32_t */
#include <time.h>                              /* time_t */

#define SLEEP_HISTORY 8                        /* Semanas anteriores que se recuerdan */

typedef struct {
    uint32_t week_start;                       /* Lunes 10:00 de la semana (segundos; 0 = no se sabe) */
    uint16_t avg_min;                          /* Promedio de minutos dormidos por noche */
    uint8_t nights;                            /* Noches registradas */
} sleep_week_t;

typedef struct {
    uint32_t week_start;                       /* Semana actual */
    uint16_t mins[7];                          /* Minutos dormidos: noche del lunes [0] ... domingo [6] (0 = sin dato) */
    uint8_t last_bed, last_wake;               /* Últimas posiciones de las barras */
    uint8_t hist_n;                            /* Semanas en el historial */
    sleep_week_t hist[SLEEP_HISTORY];          /* Historial (la más reciente primero) */
} sleep_data_t;

void sleep_store_init(void);                   /* Lee lo guardado */
const sleep_data_t *sleep_store_get(void);     /* Datos actuales */

/* Guarda una noche (0 = lunes ... 6 = domingo) */
void sleep_store_set_night(int night, uint16_t minutes, uint8_t bed_pos, uint8_t wake_pos);

/* Revisa si ya empezó otra semana (lunes 10:00). Regresa true si reinició la gráfica. */
bool sleep_store_tick(void);

/* Promedio de la semana actual en minutos (0 si no hay datos). nights = noches registradas */
uint16_t sleep_store_week_avg(int *nights);

/* Lunes 10:00 de la semana que contiene a t */
time_t sleep_week_start_of(time_t t);
