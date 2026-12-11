/*
 * ui_wifi.h
 * Pantallas de WiFi: lista de redes y contraseña con teclado.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* lv_obj_t */
#include "wifi_manager.h"                      /* wifi_manager_callbacks_t */

lv_obj_t *ui_wifi_list_create(void);           /* Crea la pantalla con la lista de redes */
lv_obj_t *ui_wifi_password_create(void);       /* Crea la pantalla de contraseña */
void ui_wifi_start_scan(void);                 /* Limpia la lista y pide un escaneo (tarea de LVGL) */

/* Callbacks que conectan el módulo de WiFi con estas pantallas (se pasan a wifi_manager_init) */
const wifi_manager_callbacks_t *ui_wifi_callbacks(void);
