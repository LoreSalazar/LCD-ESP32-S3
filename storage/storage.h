/*
 * storage.h
 * Partición NVS propia ("datos", 256 KB) para los datos de las apps:
 * notas, cuenta del calendario y registro de sueño.
 * Es independiente de la NVS normal (ajustes y WiFi), así que no compite por espacio.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include "esp_err.h"                           /* esp_err_t */
#include "nvs.h"                               /* nvs_handle_t */

#define STORAGE_PARTITION "datos"              /* Nombre de la partición en partitions.csv */

/* Inicializa la partición "datos". Llamar una vez al arrancar. */
esp_err_t storage_init(void);

/* Abre un "espacio de nombres" dentro de la partición "datos". Cerrar con nvs_close(). */
esp_err_t storage_open(const char *name_space, bool write, nvs_handle_t *out);
