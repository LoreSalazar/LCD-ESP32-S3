/*
 * ui.h
 * Módulo de interfaz: navegación entre pantallas, pantalla de inicio
 * y funciones de ayuda que usan las demás pantallas.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include "lvgl.h"                              /* Tipos de LVGL */

/* Pantallas de la aplicación */
typedef enum {
    UI_SCREEN_HOME = 0,                        /* Inicio */
    UI_SCREEN_WIFI_LIST,                       /* Lista de redes */
    UI_SCREEN_WIFI_PASSWORD,                   /* Contraseña con teclado */
    UI_SCREEN_SETTINGS,                        /* Ajustes */
    UI_SCREEN_NOTES,                           /* Lista de notas */
    UI_SCREEN_NOTE_EDIT,                       /* Editor de una nota */
    UI_SCREEN_CALENDAR,                        /* Calendario con eventos */
    UI_SCREEN_CALENDAR_SETUP,                  /* Registro del correo del calendario */
    UI_SCREEN_SLEEP,                           /* Registro de sueño (Zzz) */
    UI_SCREEN_APPS,                            /* Aplicaciones (ventana limpia) */
    UI_SCREEN_ELOAD,                           /* Carga electrónica */
    UI_SCREEN_COUNT                            /* Cuántas pantallas hay */
} ui_screen_t;

#define UI_BAR_WIDTH     96                    /* Ancho de la barra de iconos del inicio */
#define UI_HEADER_HEIGHT 70                    /* Alto de los encabezados */

/* Crea todas las pantallas y muestra el inicio. Se llama una vez desde app_main. */
void ui_init(lv_indev_t *touch);

/* Vuelve a crear todas las pantallas (al cambiar tipo de letra o color). Desde la tarea de LVGL. */
void ui_rebuild(void);

/* Cambia de pantalla con animación (forward = desliza a la izquierda). Desde la tarea de LVGL. */
void ui_go(ui_screen_t screen, bool forward);

/* Actualiza el estado de WiFi que se muestra en el inicio. Desde la tarea de LVGL. */
void ui_home_refresh(void);

/* ---- Ayudas para construir pantallas con el tema actual ---- */
lv_obj_t *ui_screen_create(void);              /* Pantalla vacía con el color de fondo del tema */
lv_obj_t *ui_header_create(lv_obj_t *scr, const char *title, ui_screen_t back_to,
                           lv_obj_t **out_title); /* Encabezado con botón de regresar y título */
lv_obj_t *ui_icon_button_create(lv_obj_t *parent, const char *symbol, int32_t size,
                                const lv_font_t *icon_font); /* Botón transparente con un icono */
lv_obj_t *ui_label_create(lv_obj_t *parent, const char *text, const lv_font_t *font,
                          lv_color_t color); /* Etiqueta de texto con fuente y color */
