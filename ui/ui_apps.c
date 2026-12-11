#include "ui_apps.h"                           /* Interfaz pública */
#include "ui.h"                                /* Pantalla base, navegación y botones */
#include "board_display.h"                     /* Resolución de la pantalla */
#include "settings.h"                          /* Colores del tema */

static lv_obj_t *s_content;                    /* Área limpia de toda la pantalla */

static void on_tile(lv_event_t *e)             /* Toque en una aplicación */
{
    ui_go((ui_screen_t)(intptr_t)lv_event_get_user_data(e), true);
}

static void tile(lv_obj_t *parent, const char *icon, const char *name, ui_screen_t screen) /* Cuadro de app */
{
    const ui_theme_t *th = settings_theme();
    lv_obj_t *t = lv_button_create(parent);
    lv_obj_set_size(t, 160, 150);
    lv_obj_set_style_radius(t, 24, 0);
    lv_obj_set_style_shadow_width(t, 0, 0);
    lv_obj_set_style_bg_color(t, lv_color_hex(th->accent), 0);
    lv_obj_add_event_cb(t, on_tile, LV_EVENT_CLICKED, (void *)(intptr_t)screen);
    lv_obj_t *i = lv_label_create(t);
    lv_label_set_text(i, icon);
    lv_obj_set_style_text_font(i, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(i, lv_color_white(), 0);
    lv_obj_align(i, LV_ALIGN_CENTER, 0, -16);
    lv_obj_t *n = lv_label_create(t);
    lv_label_set_text(n, name);
    lv_obj_set_style_text_font(n, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(n, lv_color_white(), 0);
    lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(n, LV_ALIGN_BOTTOM_MID, 0, -6);
}

static void on_back(lv_event_t *e)             /* Toque en la flecha */
{
    (void)e;
    ui_go(UI_SCREEN_HOME, false);              /* Regresa al inicio (animación hacia la derecha) */
}

lv_obj_t *ui_apps_create(void)
{
    lv_obj_t *scr = ui_screen_create();        /* Pantalla con el fondo del tema */

    s_content = lv_obj_create(scr);            /* Área de trabajo: ahora es TODA la pantalla */
    lv_obj_remove_style_all(s_content);        /* Transparente, sin borde ni márgenes */
    lv_obj_set_size(s_content, BOARD_LCD_H_RES, BOARD_LCD_V_RES);
    lv_obj_center(s_content);

    /* ---- Aquí van tus widgets, creados dentro de s_content ---- */
    lv_obj_set_flex_flow(s_content, LV_FLEX_FLOW_ROW_WRAP); /* Cuadros en fila (y bajan si no caben) */
    lv_obj_set_style_pad_top(s_content, 84, 0);             /* Debajo de la flecha */
    lv_obj_set_style_pad_left(s_content, 24, 0);
    lv_obj_set_style_pad_column(s_content, 20, 0);
    lv_obj_set_style_pad_row(s_content, 20, 0);
    tile(s_content, LV_SYMBOL_CHARGE, "Carga\nelectronica", UI_SCREEN_ELOAD); /* Carga electrónica */

    lv_obj_t *back = ui_icon_button_create(scr, LV_SYMBOL_LEFT, 48, &lv_font_montserrat_24); /* Flecha */
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 12, 12);  /* Esquina superior izquierda */
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL); /* Al tocar: regresa */

    return scr;
}
