/*
 * notes_store.c
 * En la NVS se guardan:
 *   "idx"      -> blob con la lista de notas (note_info_t[]), la más reciente primero
 *   "next"     -> siguiente id libre (u16)
 *   "t<id>"    -> texto de cada nota (string)
 */

#include "notes_store.h"                       /* Interfaz pública */

#include <stdio.h>                             /* snprintf */
#include <string.h>                            /* memmove */
#include "storage.h"                           /* Partición "datos" */
#include "clock.h"                             /* Fecha del cambio */
#include "esp_log.h"                           /* Mensajes al monitor */

static const char *TAG = "notes";              /* Etiqueta de los mensajes */
#define NS "notas"                             /* Espacio de nombres en la NVS */

static note_info_t s_idx[NOTES_MAX];           /* Índice en RAM */
static int s_count = 0;                        /* Cuántas notas hay */
static uint16_t s_next_id = 1;                 /* Siguiente id libre */

static void key_for(uint16_t id, char *key)    /* "t12" para la nota 12 */
{
    snprintf(key, 8, "t%u", id);
}

static esp_err_t save_index(nvs_handle_t h)    /* Guarda el índice y el siguiente id */
{
    esp_err_t err = ESP_OK;
    if (s_count > 0) {
        err = nvs_set_blob(h, "idx", s_idx, s_count * sizeof(note_info_t)); /* Lista */
    } else {
        nvs_erase_key(h, "idx");               /* Sin notas: se borra el índice */
    }
    if (err == ESP_OK) err = nvs_set_u16(h, "next", s_next_id);             /* Contador */
    return err;
}

static int find(uint16_t id)                   /* Posición de una nota en el índice (-1 si no está) */
{
    for (int i = 0; i < s_count; i++) {
        if (s_idx[i].id == id) return i;
    }
    return -1;
}

esp_err_t notes_init(void)
{
    nvs_handle_t h;
    s_count = 0;                               /* Empieza vacío */
    if (storage_open(NS, false, &h) != ESP_OK) { /* La primera vez no existe: sin notas */
        return ESP_OK;
    }
    size_t len = sizeof(s_idx);                /* Tamaño máximo del índice */
    if (nvs_get_blob(h, "idx", s_idx, &len) == ESP_OK) {
        s_count = len / sizeof(note_info_t);   /* Cuántas notas leímos */
    }
    nvs_get_u16(h, "next", &s_next_id);        /* Siguiente id (si existe) */
    if (s_next_id == 0) s_next_id = 1;         /* El 0 está reservado para "nota nueva" */
    nvs_close(h);
    ESP_LOGI(TAG, "%d notas guardadas", s_count);
    return ESP_OK;
}

int notes_count(void) { return s_count; }      /* Cuántas notas hay */

const note_info_t *notes_at(int index)         /* Nota por posición */
{
    return (index >= 0 && index < s_count) ? &s_idx[index] : NULL;
}

esp_err_t notes_load(uint16_t id, char *buf, size_t len)
{
    char key[8];
    nvs_handle_t h;
    buf[0] = '\0';                             /* Vacío por si falla */
    if (storage_open(NS, false, &h) != ESP_OK) return ESP_FAIL;
    key_for(id, key);
    esp_err_t err = nvs_get_str(h, key, buf, &len); /* Lee el texto */
    nvs_close(h);
    return err;
}

uint16_t notes_save(uint16_t id, const char *text)
{
    nvs_handle_t h;
    if (storage_open(NS, true, &h) != ESP_OK) return 0; /* Sin partición no se puede guardar */

    int pos = (id != 0) ? find(id) : -1;       /* ¿Ya existía? */
    if (pos < 0) {                             /* Nota nueva */
        if (s_count >= NOTES_MAX) {            /* No hay espacio */
            nvs_close(h);
            return 0;
        }
        id = s_next_id++;                      /* Le toca el siguiente id */
        if (s_next_id == 0) s_next_id = 1;     /* (por si da la vuelta) */
        memmove(&s_idx[1], &s_idx[0], s_count * sizeof(note_info_t)); /* Hace lugar al inicio */
        s_count++;
    } else {                                   /* Nota existente: se mueve al inicio */
        memmove(&s_idx[1], &s_idx[0], pos * sizeof(note_info_t));
    }
    s_idx[0].id = id;                          /* La nota queda primero (la más reciente) */
    s_idx[0].updated = clock_is_valid() ? (uint32_t)clock_now() : 0; /* Fecha del cambio */

    char key[8];
    key_for(id, key);
    esp_err_t err = nvs_set_str(h, key, text); /* Guarda el texto */
    if (err == ESP_OK) err = save_index(h);    /* Guarda el índice */
    if (err == ESP_OK) err = nvs_commit(h);    /* Escribe en la flash */
    nvs_close(h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Error al guardar: %s", esp_err_to_name(err));
        return 0;
    }
    return id;                                 /* Regresa el id (útil si era nueva) */
}

esp_err_t notes_delete(uint16_t id)
{
    int pos = find(id);                        /* Busca la nota */
    if (pos < 0) return ESP_ERR_NOT_FOUND;
    nvs_handle_t h;
    if (storage_open(NS, true, &h) != ESP_OK) return ESP_FAIL;
    char key[8];
    key_for(id, key);
    nvs_erase_key(h, key);                     /* Borra el texto */
    memmove(&s_idx[pos], &s_idx[pos + 1], (s_count - pos - 1) * sizeof(note_info_t)); /* Lo quita del índice */
    s_count--;
    esp_err_t err = save_index(h);             /* Guarda el índice */
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
