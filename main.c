/*
 * main.c
 * Punto de entrada. Solo arranca los módulos en orden:
 *
 *   board/     -> pantalla RGB, touch GT911 y luz de fondo (controlador)
 *   settings/  -> ajustes guardados (brillo, sonido, letra, color) y su pantalla
 *   wifi/      -> búsqueda y conexión WiFi, y sus pantallas
 *   ui/        -> navegación y pantalla de inicio
 *   storage/   -> partición "datos" para notas, calendario y sueño
 *   clock/     -> fecha y hora por internet (SNTP)
 *   apps/      -> bloc de notas, calendario y registro de sueño
 */

#include "esp_err.h"                           /* ESP_ERROR_CHECK */
#include "board_display.h"                     /* Pantalla y touch */
#include "settings.h"                          /* Ajustes */
#include "wifi_manager.h"                      /* WiFi */
#include "ui_wifi.h"                           /* Callbacks del WiFi hacia la pantalla */
#include "ui.h"                                /* Interfaz */
#include "storage.h"                           /* Partición "datos" */
#include "clock.h"                             /* Hora por internet */
#include "notes_store.h"                       /* Notas guardadas */
#include "calendar_sync.h"                     /* Cuenta del calendario */
#include "sleep_store.h"                       /* Registro de sueño */
#include "ui_calendar.h"                       /* Descarga automática del calendario */
#include "esp_lvgl_port.h"                     /* Candado de LVGL */
#include "eload.h"                             /* Carga electrónica */

static void on_time_synced(void)               /* Llega la hora de internet (tarea de SNTP) */
{
    if (lvgl_port_lock(0)) {                   /* Tocamos la interfaz: candado */
        ui_calendar_autosync();                /* Descarga los eventos si hay cuenta */
        lvgl_port_unlock();
    }
}

void app_main(void)                            /* ESP-IDF llama a esta función al arrancar */
{
    lv_display_t *display = NULL;              /* Pantalla de LVGL */
    lv_indev_t *touch = NULL;                  /* Touch de LVGL */

    ESP_ERROR_CHECK(board_display_init(&display, &touch)); /* 1. Pantalla + touch + LVGL */
    ESP_ERROR_CHECK(settings_init());          /* 2. Ajustes (también inicializa la NVS) */
    storage_init();                            /* 3. Partición "datos" (si falla, las apps no guardan) */
    notes_init();                              /*    Notas guardadas */
    calendar_sync_init();                      /*    Correo del calendario */
    sleep_store_init();                        /*    Registro de sueño */
    eload_init();                              /*    Carga electrónica (busca ADS1115/MCP4725 en el I2C) */
    ui_init(touch);                            /* 4. Crea las pantallas y muestra el inicio */
    ESP_ERROR_CHECK(wifi_manager_init(ui_wifi_callbacks())); /* 5. WiFi (se reconecta a la última red) */
    clock_init(on_time_synced);                /* 6. Hora por internet en cuanto haya IP */
}
