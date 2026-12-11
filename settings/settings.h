/*
 * settings.h
 * Módulo de ajustes: guarda y aplica brillo, sonido, tipo de letra y color de fondo.
 * Los valores se guardan en la memoria NVS, así que se conservan al apagar la placa.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include <stdint.h>                            /* uint8_t, uint32_t */
#include "esp_err.h"                           /* esp_err_t */
#include "lvgl.h"                              /* lv_font_t */

/* ---- Tipos de letra disponibles ---- */
typedef enum {
    FONT_STYLE_MODERN = 0,                     /* Montserrat normal */
    FONT_STYLE_LARGE,                          /* Montserrat grande */
    FONT_STYLE_RETRO,                          /* Unscii (pixel, estilo retro) */
    FONT_STYLE_ARIAL,                          /* Arial (Liberation Sans) */
    FONT_STYLE_TIMES,                          /* Times New Roman (Liberation Serif) */
    FONT_STYLE_COUNT                           /* Cuántos estilos hay */
} font_style_t;

/* ---- Estilos del reloj del inicio ---- */
typedef enum {
    CLOCK_STYLE_FORMAL = 0,                    /* Bisel plateado y esfera negra */
    CLOCK_STYLE_PROFESIONAL,                   /* Blanco tipo estación suiza */
    CLOCK_STYLE_ROSITA,                        /* Oro rosa, números y corazón */
    CLOCK_STYLE_GATO,                          /* Carita de gato */
    CLOCK_STYLE_PERRITO,                       /* Carita de perrito con huellitas */
    CLOCK_STYLE_MUY_PRO,                       /* Cronógrafo con subesferas */
    CLOCK_STYLE_COUNT                          /* Cuántos estilos hay */
} clock_style_t;

/* ---- Paleta de colores (tema) ---- */
typedef struct {
    const char *name;                          /* Nombre que se muestra en ajustes */
    uint32_t bg;                               /* Color de fondo de las pantallas */
    uint32_t accent;                           /* Color fuerte: barra de iconos y encabezados */
    uint32_t soft;                             /* Color suave: tarjetas y filas */
    uint32_t text;                             /* Color del texto principal */
    uint32_t muted;                            /* Color del texto secundario */
} ui_theme_t;

#define THEME_COUNT 9                          /* Cuántos temas hay (8 + Marino) */

/* ---- Valores guardados ---- */
typedef struct {
    uint8_t brightness;                        /* Brillo en % (10 a 100) */
    bool    sound_on;                          /* Sonido de toque activado */
    uint8_t volume;                            /* Volumen en % (0 a 100) */
    uint8_t font_style;                        /* Uno de font_style_t */
    uint8_t theme;                             /* Índice del tema (0 = rosa) */
    uint8_t clock_style;                       /* Uno de clock_style_t */
} settings_t;

/* Inicializa la NVS, lee los ajustes guardados y prepara el buzzer.
   Se llama una vez, antes que el WiFi (el WiFi también usa la NVS). */
esp_err_t settings_init(void);

/* Acceso de solo lectura a los ajustes actuales */
const settings_t *settings_get(void);

/* Cambian un ajuste, lo aplican y lo guardan. Llamar con el lock de LVGL tomado. */
/* save = false solo aplica (mientras se arrastra el slider); save = true además guarda en NVS. */
void settings_set_brightness(uint8_t percent, bool save);
void settings_set_sound(bool on);
void settings_set_volume(uint8_t percent, bool save);
void settings_set_font_style(font_style_t style);
void settings_set_theme(uint8_t index);
void settings_set_clock_style(clock_style_t style);

/* Aplica el brillo guardado (crea la capa de oscurecimiento). Llamar con lock de LVGL. */
void settings_apply_brightness(void);

/* Hace un "beep" corto en el buzzer si el sonido está activado */
void settings_beep(void);

/* Tema actual y lista de temas */
const ui_theme_t *settings_theme(void);
const ui_theme_t *settings_theme_at(uint8_t index);

/* Fuentes según el tipo de letra elegido */
const lv_font_t *settings_font_small(void);    /* Texto secundario */
const lv_font_t *settings_font_body(void);     /* Texto normal */
const lv_font_t *settings_font_title(void);    /* Títulos */
const lv_font_t *settings_font_big(void);      /* Saludo grande del inicio */

/* Nombre de cada tipo de letra (para los botones de ajustes) */
const char *settings_font_style_name(font_style_t style);

/* Nombre de cada estilo de reloj (para los botones de ajustes) */
const char *settings_clock_style_name(clock_style_t style);
