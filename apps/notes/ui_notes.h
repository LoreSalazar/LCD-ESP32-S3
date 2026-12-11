/*
 * ui_notes.h
 * Pantallas del bloc de notas: lista de notas y editor.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */

lv_obj_t *ui_notes_list_create(void);          /* Crea la pantalla con la lista */
lv_obj_t *ui_notes_edit_create(void);          /* Crea la pantalla del editor */
void ui_notes_open(void);                      /* Actualiza la lista y la muestra (tarea de LVGL) */
