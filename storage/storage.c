/*
 * storage.c
 * Inicializa la partición NVS "datos" (ver partitions.csv).
 */

#include "storage.h"                           /* Interfaz pública */
#include "nvs_flash.h"                         /* nvs_flash_init_partition */
#include "esp_log.h"                           /* Mensajes al monitor */

static const char *TAG = "storage";            /* Etiqueta de los mensajes */
static bool s_ready = false;                   /* true cuando la partición está lista */

esp_err_t storage_init(void)
{
    esp_err_t err = nvs_flash_init_partition(STORAGE_PARTITION); /* Monta la partición "datos" */
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) { /* Nueva o con basura: */
        ESP_LOGW(TAG, "Formateando la particion '%s'", STORAGE_PARTITION); /* (pasa la primera vez) */
        nvs_flash_erase_partition(STORAGE_PARTITION);                    /* se borra... */
        err = nvs_flash_init_partition(STORAGE_PARTITION);               /* ...y se vuelve a montar */
    }
    if (err != ESP_OK) {                       /* Si falló (por ejemplo, no existe en la tabla) */
        ESP_LOGE(TAG, "No se pudo iniciar '%s': %s", STORAGE_PARTITION, esp_err_to_name(err));
        return err;                            /* Las apps funcionarán, pero sin guardar */
    }
    s_ready = true;                            /* Lista */
    ESP_LOGI(TAG, "Particion '%s' lista", STORAGE_PARTITION);
    return ESP_OK;
}

esp_err_t storage_open(const char *name_space, bool write, nvs_handle_t *out)
{
    if (!s_ready) {                            /* Sin partición no se puede abrir nada */
        return ESP_ERR_INVALID_STATE;
    }
    return nvs_open_from_partition(STORAGE_PARTITION, name_space,
                                   write ? NVS_READWRITE : NVS_READONLY, out); /* Abre el espacio */
}
