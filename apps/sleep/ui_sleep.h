/*
 * ui_sleep.h
 * Pantalla "Zzz": registro de horas de sueño con barras deslizantes y gráfica semanal.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

lv_obj_t *ui_sleep_create(void);               /* Crea la pantalla */
void ui_sleep_open(void);                      /* Elige la noche de ayer y muestra la pantalla */
void ui_sleep_start_timer(void);               /* Revisión periódica del cambio de semana (llamar una vez) */
