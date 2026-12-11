/*
 * ui_apps.h
 * Pantalla "Aplicaciones": una ventana nueva y limpia, lista para agregarle cosas.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

lv_obj_t *ui_apps_create(void);                /* Crea la pantalla (la llama ui.c al arrancar) */
