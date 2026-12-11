/*
 * ui_settings.h
 * Pantalla de ajustes: brillo, sonido, tipo de letra y color de fondo.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

lv_obj_t *ui_settings_create(void);            /* Crea la pantalla de ajustes */
