/*
 * home_clock.h
 * Reloj del inicio. Tiene 6 estilos (se eligen en Ajustes -> Estilo del reloj):
 *   Formal, Profesional, Rosita, Gato, Perrito y Muy pro.
 * Al tocarlo cambia entre analógico y digital.
 * Además hay un bloque de fecha para la columna izquierda.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

/* Crea el reloj (con el estilo guardado en ajustes) centrado en el rectángulo x, y, w, h. */
void home_clock_create(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h);

/* Bloque de fecha ("DOMINGO / 6 de diciembre / 2026") con su esquina superior izquierda en x, y. */
void home_date_create(lv_obj_t *parent, int32_t x, int32_t y);
