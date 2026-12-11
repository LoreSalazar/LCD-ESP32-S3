/*
 * ui_eload.h
 * Pantalla de la carga electrónica: medidas en vivo, modo, valor y encendido.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

lv_obj_t *ui_eload_create(void);               /* Crea la pantalla (la llama ui.c al arrancar) */
