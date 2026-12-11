/*
 * lv_mem_psram.c
 * Memoria de LVGL en la PSRAM (8 MB) en lugar de la RAM interna (~340 KB).
 *
 * ¿Por qué? Cada botón, etiqueta y pantalla de LVGL pide memoria. Con malloc normal,
 * los pedazos pequeños (menos de 16 KB) se toman de la RAM interna, y con tantas
 * pantallas (notas, calendario, sueño...) ya no quedaba RAM interna para el WiFi:
 * esp_wifi_init fallaba con ESP_ERR_NO_MEM y la placa se reiniciaba.
 *
 * Para que LVGL use estas funciones, en menuconfig:
 *   LVGL -> Malloc functions source -> "Custom (implemented externally)"
 * (CONFIG_LV_USE_CUSTOM_MALLOC=y en el sdkconfig).
 */

#include "lvgl.h"                              /* Tipos de LVGL */
#include "esp_heap_caps.h"                     /* heap_caps_malloc */

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM

#define LV_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) /* Memoria de la PSRAM */

void lv_mem_init(void) { }                     /* No hay nada que preparar */
void lv_mem_deinit(void) { }

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes) { LV_UNUSED(mem); LV_UNUSED(bytes); return NULL; }
void lv_mem_remove_pool(lv_mem_pool_t pool) { LV_UNUSED(pool); }

void *lv_malloc_core(size_t size)
{
    void *p = heap_caps_malloc(size, LV_CAPS);  /* Primero la PSRAM... */
    return p ? p : malloc(size);                /* ...y si no hay, donde sea */
}

void *lv_realloc_core(void *p, size_t new_size)
{
    void *n = heap_caps_realloc(p, new_size, LV_CAPS);
    return n ? n : realloc(p, new_size);
}

void lv_free_core(void *p) { free(p); }        /* free sirve para las dos memorias */

void lv_mem_monitor_core(lv_mem_monitor_t *mon_p) { LV_UNUSED(mon_p); }
lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }

#endif
