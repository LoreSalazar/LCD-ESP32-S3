/*
 * ui_settings.c
 * Pantalla de ajustes con 4 tarjetas: Brillo, Sonido, Tipo de letra y Color de fondo.
 * Cada cambio se aplica y se guarda con el módulo "settings".
 */

#include "ui_settings.h"                       /* Interfaz pública de este módulo */
#include "ui.h"                                /* Navegación y ayudas */
#include "settings.h"                          /* Lógica de ajustes */
#include "board_display.h"                     /* Resolución */
#include "fonts.h"                             /* Arial y Times para la vista previa */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static lv_obj_t *s_bright_value;               /* Texto "80%" del brillo */
static lv_obj_t *s_volume_value;               /* Texto "60%" del volumen */
static lv_obj_t *s_volume_slider;              /* Slider de volumen (se desactiva sin sonido) */

/* ------------------------------------------------------------------ */
/*  Ayudas de diseño                                                  */
/* ------------------------------------------------------------------ */
static lv_obj_t *card_create(lv_obj_t *parent, const char *icon, const char *title) /* Tarjeta con icono y título */
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *card = lv_obj_create(parent);    /* Contenedor de la tarjeta */
    lv_obj_set_width(card, LV_PCT(100));       /* Todo el ancho */
    lv_obj_set_height(card, LV_SIZE_CONTENT);  /* Alto según su contenido */
    lv_obj_set_style_bg_color(card, lv_color_hex(th->soft), 0); /* Fondo suave */
    lv_obj_set_style_border_width(card, 0, 0); /* Sin borde */
    lv_obj_set_style_radius(card, 16, 0);      /* Esquinas redondas */
    lv_obj_set_style_pad_all(card, 16, 0);     /* Margen interno */
    lv_obj_set_style_pad_row(card, 12, 0);     /* Espacio entre renglones */
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN); /* Contenido en columna */
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE); /* La tarjeta no se desplaza */

    lv_obj_t *row = lv_obj_create(card);       /* Renglón del título */
    lv_obj_remove_style_all(row);              /* Sin estilos (invisible) */
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT); /* Ancho completo */
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); /* Icono y texto en fila */
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); /* Centrados */
    lv_obj_set_style_pad_column(row, 12, 0);   /* Espacio entre icono y texto */
    ui_label_create(row, icon, &lv_font_montserrat_24, lv_color_hex(th->accent)); /* Icono (siempre Montserrat) */
    ui_label_create(row, title, settings_font_title(), lv_color_hex(th->text));  /* Título con la letra elegida */
    return card;                               /* Regresa la tarjeta */
}

static lv_obj_t *slider_row_create(lv_obj_t *card, int32_t min, int32_t max, int32_t value,
                                   lv_obj_t **out_value_label) /* Renglón con slider y porcentaje */
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *row = lv_obj_create(card);       /* Renglón */
    lv_obj_remove_style_all(row);              /* Invisible */
    lv_obj_set_size(row, LV_PCT(100), 40);     /* Alto fijo */
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); /* En fila */
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); /* Centrados */
    lv_obj_set_style_pad_column(row, 20, 0);   /* Espacio entre slider y texto */
    lv_obj_set_style_pad_hor(row, 12, 0);      /* Margen a los lados (para la perilla) */

    lv_obj_t *s = lv_slider_create(row);       /* Slider */
    lv_obj_set_flex_grow(s, 1);                /* Ocupa el espacio disponible */
    lv_obj_set_height(s, 14);                  /* Grosor de la barra */
    lv_slider_set_range(s, min, max);          /* Rango de valores */
    lv_slider_set_value(s, value, LV_ANIM_OFF);/* Valor actual */
    lv_obj_set_ext_click_area(s, 16);          /* Más fácil de tocar */
    lv_obj_set_style_bg_color(s, lv_color_hex(th->accent), LV_PART_INDICATOR); /* Parte llena */
    lv_obj_set_style_bg_color(s, lv_color_hex(th->accent), LV_PART_KNOB);      /* Perilla */

    lv_obj_t *v = ui_label_create(row, "", settings_font_body(), lv_color_hex(th->text)); /* Texto del % */
    lv_obj_set_width(v, 70);                   /* Ancho fijo (no "brinca" al cambiar) */
    lv_label_set_text_fmt(v, "%d%%", (int)value); /* Valor inicial */
    *out_value_label = v;                      /* Regresa la etiqueta */
    return s;                                  /* Regresa el slider */
}

/* ------------------------------------------------------------------ */
/*  Eventos                                                           */
/* ------------------------------------------------------------------ */
static void on_brightness(lv_event_t *e)       /* Se mueve o se suelta el slider de brillo */
{
    lv_obj_t *s = lv_event_get_target_obj(e);  /* El slider */
    const int32_t v = lv_slider_get_value(s);  /* Valor actual */
    lv_label_set_text_fmt(s_bright_value, "%d%%", (int)v); /* Actualiza el texto */
    const bool released = lv_event_get_code(e) == LV_EVENT_RELEASED; /* ¿Se soltó? */
    settings_set_brightness((uint8_t)v, released); /* Aplica siempre; guarda solo al soltar */
}

static void on_volume(lv_event_t *e)           /* Se mueve o se suelta el slider de volumen */
{
    lv_obj_t *s = lv_event_get_target_obj(e);  /* El slider */
    const int32_t v = lv_slider_get_value(s);  /* Valor actual */
    lv_label_set_text_fmt(s_volume_value, "%d%%", (int)v); /* Actualiza el texto */
    const bool released = lv_event_get_code(e) == LV_EVENT_RELEASED; /* ¿Se soltó? */
    settings_set_volume((uint8_t)v, released); /* Aplica; guarda al soltar */
    if (released) {                            /* Al soltar... */
        settings_beep();                       /* ...beep de prueba con el volumen nuevo */
    }
}

static void on_sound_switch(lv_event_t *e)     /* Interruptor de sonido */
{
    lv_obj_t *sw = lv_event_get_target_obj(e); /* El interruptor */
    const bool on = lv_obj_has_state(sw, LV_STATE_CHECKED); /* ¿Encendido? */
    settings_set_sound(on);                    /* Guarda */
    if (on) {
        lv_obj_remove_state(s_volume_slider, LV_STATE_DISABLED); /* Activa el volumen */
        settings_beep();                       /* Beep de confirmación */
    } else {
        lv_obj_add_state(s_volume_slider, LV_STATE_DISABLED);    /* Desactiva el volumen */
    }
}

static void on_font(lv_event_t *e)             /* Toque en un tipo de letra */
{
    const font_style_t f = (font_style_t)(uintptr_t)lv_event_get_user_data(e); /* Cuál */
    if (f == settings_get()->font_style) return; /* Si ya es el actual, nada */
    settings_set_font_style(f);                /* Guarda */
    ui_rebuild();                              /* Vuelve a dibujar todo con la letra nueva */
}

static void on_clock(lv_event_t *e)            /* Toque en un estilo de reloj */
{
    const clock_style_t c = (clock_style_t)(uintptr_t)lv_event_get_user_data(e); /* Cuál */
    if (c == settings_get()->clock_style) return; /* Si ya es el actual, nada */
    settings_set_clock_style(c);               /* Guarda */
    ui_rebuild();                              /* Vuelve a dibujar el inicio con el reloj nuevo */
}

static void on_theme(lv_event_t *e)            /* Toque en un color */
{
    const uint8_t idx = (uint8_t)(uintptr_t)lv_event_get_user_data(e); /* Cuál */
    if (idx == settings_get()->theme) return;  /* Si ya es el actual, nada */
    settings_set_theme(idx);                   /* Guarda */
    ui_rebuild();                              /* Vuelve a dibujar todo con el color nuevo */
}

/* ------------------------------------------------------------------ */
/*  Tarjetas                                                          */
/* ------------------------------------------------------------------ */
static void brightness_card(lv_obj_t *parent)
{
    lv_obj_t *card = card_create(parent, LV_SYMBOL_EYE_OPEN, "Brillo"); /* Tarjeta */
    lv_obj_t *s = slider_row_create(card, 10, 100, settings_get()->brightness, &s_bright_value); /* 10% a 100% */
    lv_obj_add_event_cb(s, on_brightness, LV_EVENT_VALUE_CHANGED, NULL); /* Mientras se arrastra */
    lv_obj_add_event_cb(s, on_brightness, LV_EVENT_RELEASED, NULL);      /* Al soltar */
}

static void sound_card(lv_obj_t *parent)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    const settings_t *cfg = settings_get();    /* Ajustes actuales */
    lv_obj_t *card = card_create(parent, LV_SYMBOL_VOLUME_MAX, "Sonido"); /* Tarjeta */

    lv_obj_t *row = lv_obj_create(card);       /* Renglón del interruptor */
    lv_obj_remove_style_all(row);              /* Invisible */
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT); /* Ancho completo */
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); /* En fila */
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); /* Texto a la izq., switch a la der. */
    lv_obj_set_style_pad_hor(row, 12, 0);      /* Margen */
    ui_label_create(row, "Sonido al tocar", settings_font_body(), lv_color_hex(th->text)); /* Texto */

    lv_obj_t *sw = lv_switch_create(row);      /* Interruptor */
    lv_obj_set_size(sw, 64, 34);               /* Tamaño */
    lv_obj_set_style_bg_color(sw, lv_color_hex(th->accent), LV_PART_INDICATOR | LV_STATE_CHECKED); /* Color encendido */
    if (cfg->sound_on) {                       /* Si el sonido está activado */
        lv_obj_add_state(sw, LV_STATE_CHECKED);/* aparece encendido */
    }
    lv_obj_add_event_cb(sw, on_sound_switch, LV_EVENT_VALUE_CHANGED, NULL); /* Al cambiar */

    s_volume_slider = slider_row_create(card, 0, 100, cfg->volume, &s_volume_value); /* Volumen 0 a 100 */
    lv_obj_add_event_cb(s_volume_slider, on_volume, LV_EVENT_VALUE_CHANGED, NULL); /* Mientras se arrastra */
    lv_obj_add_event_cb(s_volume_slider, on_volume, LV_EVENT_RELEASED, NULL);      /* Al soltar */
    if (!cfg->sound_on) {                      /* Sin sonido... */
        lv_obj_add_state(s_volume_slider, LV_STATE_DISABLED); /* ...el volumen se desactiva */
    }

    lv_obj_t *note = ui_label_create(card, "Conecta un buzzer pasivo entre GPIO6 (conector Sensor AD) y GND.",
                                     settings_font_small(), lv_color_hex(th->muted)); /* Nota de hardware */
    lv_obj_set_width(note, LV_PCT(100));       /* Ancho completo */
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP); /* Si no cabe, salta de línea */
}

static void font_card(lv_obj_t *parent)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *card = card_create(parent, LV_SYMBOL_EDIT, "Tipo de letra"); /* Tarjeta */

    lv_obj_t *row = lv_obj_create(card);       /* Renglón de botones */
    lv_obj_remove_style_all(row);              /* Invisible */
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT); /* Ancho completo */
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); /* En fila */
    lv_obj_set_style_pad_column(row, 12, 0);   /* Espacio entre botones */

    for (int f = 0; f < FONT_STYLE_COUNT; f++) { /* Un botón por estilo */
        const bool sel = (f == settings_get()->font_style); /* ¿Es el actual? */
        lv_obj_t *b = lv_button_create(row);   /* Botón */
        lv_obj_set_size(b, 100, 50);           /* Tamaño (5 botones caben en la tarjeta) */
        lv_obj_set_style_radius(b, 12, 0);     /* Esquinas redondas */
        lv_obj_set_style_shadow_width(b, 0, 0);/* Sin sombra */
        lv_obj_set_style_bg_color(b, sel ? lv_color_hex(th->accent) : lv_color_white(), 0); /* Relleno si está elegido */
        lv_obj_add_event_cb(b, on_font, LV_EVENT_CLICKED, (void *)(uintptr_t)f); /* Al tocar: cambia la letra */

        const lv_font_t *preview = f == FONT_STYLE_RETRO ? &lv_font_unscii_16 :
                                   f == FONT_STYLE_ARIAL ? &arial_20 :
                                   f == FONT_STYLE_TIMES ? &times_20 :
                                   f == FONT_STYLE_LARGE ? &lv_font_montserrat_24 :
                                                           &lv_font_montserrat_20; /* Cada botón muestra su propia letra */
        lv_obj_t *l = ui_label_create(b, settings_font_style_name((font_style_t)f), preview,
                                      sel ? lv_color_white() : lv_color_hex(th->text)); /* Nombre */
        lv_obj_center(l);                      /* Centrado */
    }
}

static void clock_card(lv_obj_t *parent)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *card = card_create(parent, LV_SYMBOL_LOOP, "Estilo del reloj"); /* Tarjeta */

    lv_obj_t *row = lv_obj_create(card);       /* Renglón de botones */
    lv_obj_remove_style_all(row);              /* Invisible */
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP); /* En fila (y si no caben, en dos) */
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_style_pad_row(row, 10, 0);

    for (int c = 0; c < CLOCK_STYLE_COUNT; c++) { /* Un botón por estilo */
        const bool sel = (c == settings_get()->clock_style);
        lv_obj_t *b = lv_button_create(row);
        lv_obj_set_size(b, 112, 50);
        lv_obj_set_style_radius(b, 12, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_bg_color(b, sel ? lv_color_hex(th->accent) : lv_color_white(), 0);
        lv_obj_add_event_cb(b, on_clock, LV_EVENT_CLICKED, (void *)(uintptr_t)c);
        lv_obj_t *l = ui_label_create(b, settings_clock_style_name((clock_style_t)c), &lv_font_montserrat_16,
                                      sel ? lv_color_white() : lv_color_hex(th->text));
        lv_obj_center(l);
    }
}

static void theme_card(lv_obj_t *parent)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *card = card_create(parent, LV_SYMBOL_IMAGE, "Color de fondo"); /* Tarjeta */

    lv_obj_t *row = lv_obj_create(card);       /* Renglón de colores */
    lv_obj_remove_style_all(row);              /* Invisible */
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT); /* Ancho completo */
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP); /* En fila; si no caben, siguen abajo */
    lv_obj_set_style_pad_column(row, 14, 0);   /* Espacio horizontal */
    lv_obj_set_style_pad_row(row, 10, 0);      /* Espacio vertical */

    for (uint8_t i = 0; i < THEME_COUNT; i++) {/* Un círculo por tema */
        const ui_theme_t *t = settings_theme_at(i); /* El tema i */
        const bool sel = (i == settings_get()->theme); /* ¿Es el actual? */

        lv_obj_t *cell = lv_obj_create(row);   /* Celda: círculo + nombre */
        lv_obj_remove_style_all(cell);         /* Invisible */
        lv_obj_set_size(cell, 76, LV_SIZE_CONTENT); /* Ancho fijo */
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN); /* Círculo arriba, nombre abajo */
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); /* Centrados */
        lv_obj_set_style_pad_row(cell, 4, 0);  /* Espacio entre círculo y nombre */

        lv_obj_t *dot = lv_button_create(cell);/* Círculo de color (es un botón) */
        lv_obj_set_size(dot, 56, 56);          /* Tamaño */
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0); /* Redondo */
        lv_obj_set_style_bg_color(dot, lv_color_hex(t->bg), 0); /* Relleno: color de fondo del tema */
        lv_obj_set_style_border_color(dot, lv_color_hex(t->accent), 0); /* Aro: color de acento del tema */
        lv_obj_set_style_border_width(dot, sel ? 6 : 3, 0); /* Aro más grueso si está elegido */
        lv_obj_set_style_shadow_width(dot, 0, 0); /* Sin sombra */
        lv_obj_add_event_cb(dot, on_theme, LV_EVENT_CLICKED, (void *)(uintptr_t)i); /* Al tocar: cambia el color */
        if (sel) {                             /* Si está elegido... */
            lv_obj_center(ui_label_create(dot, LV_SYMBOL_OK, &lv_font_montserrat_20,
                                          lv_color_hex(t->accent))); /* ...una palomita al centro */
        }
        ui_label_create(cell, t->name, settings_font_small(), lv_color_hex(th->text)); /* Nombre del color */
    }
}

/* ------------------------------------------------------------------ */
/*  Pantalla                                                          */
/* ------------------------------------------------------------------ */
lv_obj_t *ui_settings_create(void)
{
    lv_obj_t *scr = ui_screen_create();        /* Pantalla con fondo del tema */
    ui_header_create(scr, "Ajustes", UI_SCREEN_HOME, NULL); /* Encabezado (regresa al inicio) */

    lv_obj_t *content = lv_obj_create(scr);    /* Contenedor desplazable de las tarjetas */
    lv_obj_remove_style_all(content);          /* Invisible */
    lv_obj_set_size(content, BOARD_LCD_H_RES, BOARD_LCD_V_RES - UI_HEADER_HEIGHT); /* Debajo del encabezado */
    lv_obj_align(content, LV_ALIGN_BOTTOM_MID, 0, 0); /* Abajo */
    lv_obj_set_style_pad_all(content, 16, 0);  /* Margen */
    lv_obj_set_style_pad_row(content, 14, 0);  /* Espacio entre tarjetas */
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN); /* Tarjetas una debajo de otra */
    lv_obj_set_scroll_dir(content, LV_DIR_VER);/* Se desplaza con el dedo hacia arriba/abajo */
    lv_obj_add_flag(content, LV_OBJ_FLAG_SCROLLABLE); /* Permite desplazarse */

    brightness_card(content);                  /* Tarjeta de brillo */
    sound_card(content);                       /* Tarjeta de sonido */
    font_card(content);                        /* Tarjeta de letra */
    clock_card(content);                       /* Tarjeta del estilo del reloj */
    theme_card(content);                       /* Tarjeta de color */
    return scr;                                /* Regresa la pantalla */
}
