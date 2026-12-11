/*
 * clock.h
 * Fecha y hora por internet (SNTP). La placa no tiene pila de reloj:
 * al encender no sabe la hora hasta que se conecta a WiFi.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include <stddef.h>                            /* size_t */
#include <time.h>                              /* time_t, struct tm */

/* Configura la zona horaria y arranca SNTP en cuanto haya IP.
   on_synced (puede ser NULL) se llama cada vez que llega la hora de internet. */
void clock_init(void (*on_synced)(void));

bool clock_is_valid(void);                     /* true si ya se conoce la fecha real */
time_t clock_now(void);                        /* Segundos desde 1970 (hora del sistema) */
void clock_local(time_t t, struct tm *out);    /* Convierte a fecha y hora local (Centro de México) */

/* "6 dic 2026" */
void clock_format_date(time_t t, char *buf, size_t len);
/* Nombre corto del mes, 1..12 -> "ene".."dic" */
const char *clock_month_short(int month);
