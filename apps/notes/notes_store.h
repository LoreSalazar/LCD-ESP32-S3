/*
 * notes_store.h
 * Guardado de notas en la partición "datos" (no se borran al apagar).
 * Cada nota tiene un id, su texto y la fecha de su último cambio.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdint.h>                            /* uint16_t, uint32_t */
#include <stddef.h>                            /* size_t */
#include "esp_err.h"                           /* esp_err_t */

#define NOTES_MAX       30                     /* Cuántas notas caben */
#define NOTE_TEXT_MAX   1000                   /* Caracteres por nota */

typedef struct {
    uint16_t id;                               /* Identificador único (nunca 0) */
    uint32_t updated;                          /* Último cambio (segundos desde 1970; 0 si no se sabía la hora) */
} note_info_t;

esp_err_t notes_init(void);                    /* Lee el índice de notas guardado */

int notes_count(void);                         /* Cuántas notas hay */
const note_info_t *notes_at(int index);        /* Nota por posición (la más reciente primero) */

/* Lee el texto de una nota. Regresa ESP_OK si existe. */
esp_err_t notes_load(uint16_t id, char *buf, size_t len);

/* Guarda una nota. id = 0 crea una nueva. Regresa el id guardado, o 0 si no hay espacio. */
uint16_t notes_save(uint16_t id, const char *text);

/* Borra una nota */
esp_err_t notes_delete(uint16_t id);
