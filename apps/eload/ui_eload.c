/*
 * ui_eload.c
 * Panel de control de la carga electrónica.
 *
 *  Izquierda: medidas grandes (V, A, W) y abajo Ah, Wh, tiempo y temperatura.
 *  Derecha:   modo (CC / CV / CR / CP), valor con botones - y +, paso del ajuste,
 *             botón grande de ENCENDER / APAGAR y el estado (simulación o falla).
 *
 * Un lv_timer copia el estado de eload.c cada 200 ms y actualiza los textos.
 */

#include "ui_eload.h"                          /* Interfaz pública */
#include "eload.h"                             /* Control de la carga */
#include "ui.h"                                /* Pantalla base y encabezado */
#include "settings.h"                          /* Tema */
#include "fonts.h"                             /* Fuentes de números */
#include "board_display.h"                     /* Resolución */
#include <stdio.h>                             /* snprintf */

/* ---- Colores del panel (tipo instrumento, no dependen del tema) ---- */
#define C_PANEL   0x1B1F27                     /* Fondo de las tarjetas */
#define C_LABEL   0x8A93A3                     /* Títulos chicos */
#define C_VOLT    0x4FC3F7                     /* Azul: voltaje */
#define C_AMP     0xFF6B6B                     /* Rojo: corriente */
#define C_WATT    0xFFB547                     /* Naranja: potencia */
#define C_TEXT    0xECEFF4                     /* Texto claro */
#define C_ON      0x2E9E5B                     /* Verde: encender */
#define C_OFF     0xD64545                     /* Rojo: apagar */

static const char *MODOS[] = { "CC", "CV", "CR", "CP", "" };
static const char *TITULOS[ELOAD_MODE_COUNT] = { "CORRIENTE FIJA", "VOLTAJE FIJO", "RESISTENCIA FIJA", "POTENCIA FIJA" };
static const float PASOS[] = { 0.001f, 0.01f, 0.1f, 1.0f };
static const char *PASOS_TXT[] = { "Paso 0.001", "Paso 0.01", "Paso 0.1", "Paso 1" };

/* ------------------------------------------------------------------ */
/*  Estado de la pantalla                                             */
/* ------------------------------------------------------------------ */
static lv_obj_t *s_v, *s_i, *s_p;              /* Valores grandes */
static lv_obj_t *s_ah, *s_wh, *s_time, *s_temp;/* Valores chicos */
static lv_obj_t *s_modes;                      /* Botones de modo */
static lv_obj_t *s_set_title, *s_set_val, *s_set_unit; /* Valor fijado */
static lv_obj_t *s_step_lbl;                   /* Texto del paso */
static lv_obj_t *s_onoff, *s_onoff_lbl;        /* Botón encender/apagar */
static lv_obj_t *s_state;                      /* Estado / fallas */
static lv_timer_t *s_timer;                    /* Refresco de 200 ms */
static lv_obj_t *s_scr;                        /* Pantalla actual (para no borrar el timer de la nueva) */
static int s_step = 2;                         /* Índice en PASOS (0.1 por defecto) */

/* ------------------------------------------------------------------ */
/*  Ayudas                                                            */
/* ------------------------------------------------------------------ */
static lv_obj_t *panel(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h) /* Tarjeta oscura */
{
    lv_obj_t *p = lv_obj_create(parent);
    lv_obj_remove_style_all(p);
    lv_obj_set_pos(p, x, y);
    lv_obj_set_size(p, w, h);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(p, lv_color_hex(C_PANEL), 0);
    lv_obj_set_style_radius(p, 14, 0);
    lv_obj_set_style_pad_all(p, 12, 0);
    lv_obj_set_scrollable(p, false);
    return p;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *txt)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static lv_obj_t *readout(lv_obj_t *parent, int32_t y, const char *title, const char *unit, uint32_t color)
{                                              /* Tarjeta de una medida grande */
    lv_obj_t *p = panel(parent, 16, y, 420, 98);
    lv_obj_t *t = label(p, &lv_font_montserrat_14, C_LABEL, title);
    lv_obj_set_style_text_letter_space(t, 3, 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 4, 0);
    lv_obj_t *row = lv_obj_create(p);          /* Fila número + unidad, pegada a la derecha */
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_align(row, LV_ALIGN_BOTTOM_RIGHT, -6, 4);
    lv_obj_t *v = label(row, &eload_56, color, "0.000");
    lv_obj_t *u = label(row, &lv_font_montserrat_32, color, unit);
    lv_obj_set_style_pad_bottom(u, 10, 0);    /* Unidad alineada con la base del número */
    return v;
}

static lv_obj_t *mini(lv_obj_t *parent, int32_t x, const char *title) /* Valor chico de la fila de abajo */
{
    lv_obj_t *t = label(parent, &lv_font_montserrat_12, C_LABEL, title);
    lv_obj_set_style_text_letter_space(t, 2, 0);
    lv_obj_set_pos(t, x, 0);
    lv_obj_t *v = label(parent, &lv_font_montserrat_20, C_TEXT, "-");
    lv_obj_set_pos(v, x, 22);
    return v;
}

static void fmt_value(char *buf, size_t len, eload_mode_t m, float v) /* Decimales según el modo */
{
    if (m == ELOAD_MODE_CC) snprintf(buf, len, "%.3f", v);
    else if (m == ELOAD_MODE_CR && v >= 100) snprintf(buf, len, "%.1f", v);
    else snprintf(buf, len, "%.2f", v);
}

static void show_setpoint(void)                /* Actualiza el valor fijado y su título */
{
    const eload_mode_t m = eload_get_mode();
    char b[64];                                /* Búfer amplio: ESP-IDF marca error si podría no caber */
    fmt_value(b, sizeof(b), m, eload_get_value(m));
    lv_label_set_text(s_set_val, b);
    lv_label_set_text(s_set_unit, eload_mode_unit(m));
    lv_label_set_text(s_set_title, TITULOS[m]);
    lv_label_set_text(s_step_lbl, PASOS_TXT[s_step]);
}

/* ------------------------------------------------------------------ */
/*  Refresco cada 200 ms                                              */
/* ------------------------------------------------------------------ */
static void refresh(lv_timer_t *t)
{
    (void)t;
    const eload_mode_t m = eload_get_mode();   /* El modo pudo cambiar desde otro lado */
    if (!lv_buttonmatrix_has_button_ctrl(s_modes, m, LV_BUTTONMATRIX_CTRL_CHECKED)) {
        lv_buttonmatrix_set_button_ctrl(s_modes, m, LV_BUTTONMATRIX_CTRL_CHECKED);
    }
    show_setpoint();
    eload_status_t st;
    eload_get_status(&st);
    char b[64];                                /* Búfer amplio: ESP-IDF marca error si podría no caber */
    snprintf(b, sizeof(b), "%.3f", (double)st.volts);  lv_label_set_text(s_v, b);
    snprintf(b, sizeof(b), "%.3f", (double)st.amps);   lv_label_set_text(s_i, b);
    snprintf(b, sizeof(b), st.watts < 10 ? "%.3f" : "%.2f", (double)st.watts); lv_label_set_text(s_p, b);
    snprintf(b, sizeof(b), "%.3f Ah", (double)st.amp_hours);  lv_label_set_text(s_ah, b);
    snprintf(b, sizeof(b), "%.3f Wh", (double)st.watt_hours); lv_label_set_text(s_wh, b);
    snprintf(b, sizeof(b), "%02lu:%02lu:%02lu", (unsigned long)(st.seconds / 3600),
             (unsigned long)(st.seconds / 60 % 60), (unsigned long)(st.seconds % 60));
    lv_label_set_text(s_time, b);
    snprintf(b, sizeof(b), "%.0f C", (double)st.temp_c); lv_label_set_text(s_temp, b);
    lv_obj_set_style_text_color(s_temp, lv_color_hex(st.temp_c > ELOAD_T_MAX - 10 ? C_OFF : C_TEXT), 0);

    lv_obj_set_style_bg_color(s_onoff, lv_color_hex(st.on ? C_OFF : C_ON), 0); /* Rojo = está prendida */
    lv_label_set_text(s_onoff_lbl, st.on ? LV_SYMBOL_POWER "  APAGAR" : LV_SYMBOL_POWER "  ENCENDER");

    if (st.fault != ELOAD_FAULT_NONE) {        /* Falla: en rojo */
        lv_label_set_text_fmt(s_state, LV_SYMBOL_WARNING " %s", eload_fault_text(st.fault));
        lv_obj_set_style_text_color(s_state, lv_color_hex(C_OFF), 0);
    } else if (st.simulated) {
        lv_label_set_text(s_state, "Modo simulacion (sin hardware)");
        lv_obj_set_style_text_color(s_state, lv_color_hex(settings_theme()->muted), 0);
    } else {
        lv_label_set_text_fmt(s_state, "Hardware OK   |   pedido %.3f A", (double)st.i_target);
        lv_obj_set_style_text_color(s_state, lv_color_hex(settings_theme()->muted), 0);
    }
}

/* ------------------------------------------------------------------ */
/*  Eventos                                                           */
/* ------------------------------------------------------------------ */
static void on_mode(lv_event_t *e)             /* Cambian el modo (apaga la carga) */
{
    eload_set_mode((eload_mode_t)lv_buttonmatrix_get_selected_button(lv_event_get_target_obj(e)));
    show_setpoint();
    refresh(NULL);
}

static void on_plus_minus(lv_event_t *e)       /* Botones - y + (también al mantener presionado) */
{
    const int dir = (int)(intptr_t)lv_event_get_user_data(e);
    const eload_mode_t m = eload_get_mode();
    eload_set_value(m, eload_get_value(m) + dir * PASOS[s_step]);
    show_setpoint();
}

static void on_step(lv_event_t *e)             /* Cambia el paso: 0.001 -> 0.01 -> 0.1 -> 1 */
{
    (void)e;
    s_step = (s_step + 1) % 4;
    show_setpoint();
}

static void on_onoff(lv_event_t *e)
{
    (void)e;
    eload_status_t st;
    eload_get_status(&st);
    eload_set_on(!st.on);
    refresh(NULL);
}

static void on_reset(lv_event_t *e) { (void)e; eload_reset_counters(); refresh(NULL); }

static void on_delete(lv_event_t *e)           /* Al reconstruir la pantalla (tema/letra) */
{
    if (lv_event_get_target_obj(e) != s_scr) return; /* Se borró una pantalla vieja: no tocar el timer */
    if (s_timer) { lv_timer_delete(s_timer); s_timer = NULL; }
    s_scr = NULL;
}

static lv_obj_t *round_btn(lv_obj_t *parent, const char *txt, int32_t w, int32_t h, uint32_t color)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_t *l = label(b, &lv_font_montserrat_24, 0xFFFFFF, txt);
    lv_obj_center(l);
    return b;
}

/* ------------------------------------------------------------------ */
/*  Construcción                                                      */
/* ------------------------------------------------------------------ */
lv_obj_t *ui_eload_create(void)
{
    lv_obj_t *scr = ui_screen_create();
    s_scr = scr;
    ui_header_create(scr, "Carga electronica", UI_SCREEN_APPS, NULL); /* Regresa a Aplicaciones */
    const int32_t top = UI_HEADER_HEIGHT + 10;

    /* ---- Izquierda: medidas ---- */
    s_v = readout(scr, top, "VOLTAJE", "V", C_VOLT);
    s_i = readout(scr, top + 106, "CORRIENTE", "A", C_AMP);
    s_p = readout(scr, top + 212, "POTENCIA", "W", C_WATT);
    lv_obj_t *row = panel(scr, 16, top + 318, 420, BOARD_LCD_V_RES - (top + 318) - 10);
    s_ah = mini(row, 4, "CARGA");
    s_wh = mini(row, 110, "ENERGIA");
    s_time = mini(row, 216, "TIEMPO");
    s_temp = mini(row, 330, "TEMP.");

    /* ---- Derecha: controles ---- */
    const int32_t rx = 452, rw = BOARD_LCD_H_RES - rx - 16;
    s_modes = lv_buttonmatrix_create(scr);     /* CC CV CR CP */
    lv_buttonmatrix_set_map(s_modes, MODOS);
    lv_buttonmatrix_set_button_ctrl_all(s_modes, LV_BUTTONMATRIX_CTRL_CHECKABLE);
    lv_buttonmatrix_set_one_checked(s_modes, true);
    lv_buttonmatrix_set_button_ctrl(s_modes, eload_get_mode(), LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_obj_set_pos(s_modes, rx, top);
    lv_obj_set_size(s_modes, rw, 60);
    lv_obj_set_style_pad_all(s_modes, 4, 0);
    lv_obj_set_style_text_font(s_modes, &lv_font_montserrat_20, 0);
    lv_obj_set_style_bg_color(s_modes, lv_color_hex(settings_theme()->accent), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_add_event_cb(s_modes, on_mode, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *sp = panel(scr, rx, top + 70, rw, 160); /* Valor fijado */
    s_set_title = label(sp, &lv_font_montserrat_14, C_LABEL, "");
    lv_obj_set_style_text_letter_space(s_set_title, 3, 0);
    lv_obj_align(s_set_title, LV_ALIGN_TOP_LEFT, 4, 0);
    s_step_lbl = label(sp, &lv_font_montserrat_14, C_LABEL, "");
    lv_obj_align(s_step_lbl, LV_ALIGN_TOP_RIGHT, -4, 0);
    lv_obj_add_flag(s_step_lbl, LV_OBJ_FLAG_CLICKABLE);    /* Tocar "Paso" cambia el paso */
    lv_obj_set_ext_click_area(s_step_lbl, 16);
    lv_obj_add_event_cb(s_step_lbl, on_step, LV_EVENT_CLICKED, NULL);
    s_set_unit = label(sp, &lv_font_montserrat_24, C_TEXT, "");
    lv_obj_align(s_set_unit, LV_ALIGN_TOP_RIGHT, -6, 40);
    s_set_val = label(sp, &eload_40, C_TEXT, "");
    lv_obj_align(s_set_val, LV_ALIGN_TOP_RIGHT, -46, 30);
    lv_obj_t *minus = round_btn(sp, LV_SYMBOL_MINUS, 92, 56, 0x3A4150);
    lv_obj_align(minus, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(minus, on_plus_minus, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    lv_obj_add_event_cb(minus, on_plus_minus, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)-1);
    lv_obj_t *step = round_btn(sp, "Paso", 92, 56, 0x2A303B);
    lv_obj_align(step, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(step, on_step, LV_EVENT_CLICKED, NULL);
    lv_obj_t *plus = round_btn(sp, LV_SYMBOL_PLUS, 92, 56, 0x3A4150);
    lv_obj_align(plus, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(plus, on_plus_minus, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    lv_obj_add_event_cb(plus, on_plus_minus, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)1);

    s_onoff = round_btn(scr, "", rw, 76, C_ON); /* ENCENDER / APAGAR */
    s_onoff_lbl = lv_obj_get_child(s_onoff, 0);
    lv_obj_set_style_text_font(s_onoff_lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(s_onoff, rx, top + 240);
    lv_obj_add_event_cb(s_onoff, on_onoff, LV_EVENT_CLICKED, NULL);

    s_state = label(scr, &lv_font_montserrat_14, settings_theme()->muted, "");
    lv_obj_set_width(s_state, rw - 110);
    lv_label_set_long_mode(s_state, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_state, rx + 2, top + 330);
    lv_obj_t *reset = round_btn(scr, LV_SYMBOL_REFRESH, 96, 48, 0x3A4150); /* Contadores a cero */
    lv_obj_set_pos(reset, rx + rw - 96, top + 326);
    lv_obj_add_event_cb(reset, on_reset, LV_EVENT_CLICKED, NULL);

    show_setpoint();
    if (s_timer) lv_timer_delete(s_timer);
    s_timer = lv_timer_create(refresh, 200, NULL);
    lv_obj_add_event_cb(scr, on_delete, LV_EVENT_DELETE, NULL);
    refresh(NULL);
    return scr;
}
