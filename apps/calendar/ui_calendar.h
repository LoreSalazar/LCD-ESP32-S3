/*
 * ui_calendar.h
 * Pantallas del calendario: mes con eventos y registro del correo.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

lv_obj_t *ui_calendar_create(void);            /* Pantalla del calendario */
lv_obj_t *ui_calendar_setup_create(void);      /* Pantalla para registrar el correo */
void ui_calendar_open(void);                   /* Actualiza "hoy" y muestra el calendario */
void ui_calendar_autosync(void);               /* Descarga eventos si hay cuenta (tarea de LVGL) */
