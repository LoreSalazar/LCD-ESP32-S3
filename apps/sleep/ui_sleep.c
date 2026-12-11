/*
 * ui_sleep.c
 * Izquierda: eliges la noche (Lun..Dom), mueves las barras de "me dormí" y "desperté"
 *            y guardas. Las horas van en pasos de 15 minutos.
 * Derecha:   gráfica de barras de la semana, promedio y semanas anteriores.
 * Cada lunes a las 10:00 la gráfica se reinicia y el promedio pasa al historial.
 */

#include "ui_sleep.h"                          /* Interfaz pública */
#include "sleep_store.h"                       /* Datos guardados */
#include "ui.h"                                /* Navegación y ayudas */
#include "settings.h"                          /* Tema y fuentes */
#include "clock.h"                             /* Fecha */
#include "board_display.h"                     /* Resolución */
#include <stdio.h>                             /* snprintf */
#include <string.h>                            /* strlen */

#define STEP_MIN   15                          /* Cada paso de la barra = 15 minutos */
#define BED_FIRST  (18 * 60)                   /* La barra de dormir empieza a las 18:00... */
#define WAKE_FIRST (3 * 60)                    /* ...y la de despertar a las 03:00 */
#define SLIDER_MAX 40                          /* 40 pasos = 10 horas de recorrido */
#define MAX_SLEEP  (16 * 60)                   /* Más de 16 h se considera error */

static const char *DIAS_BTN[] = { "Lun", "Mar", "Mie", "Jue", "Vie", "Sab", "Dom", "" }; /* Botones */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static lv_obj_t *s_nights;                     /* Botones Lun..Dom */
static lv_obj_t *s_bed, *s_wake;               /* Barras deslizantes */
static lv_obj_t *s_bed_lbl, *s_wake_lbl;       /* "Me dormi: 23:00" */
static lv_obj_t *s_dur_lbl;                    /* "Dormiste 8 h 0 min" */
static lv_obj_t *s_msg;                        /* Mensajes */
static lv_obj_t *s_week_lbl;                   /* "Semana desde el lun 30 nov" */
static lv_obj_t *s_chart;                      /* Gráfica */
static lv_chart_series_t *s_ser;               /* Serie de barras */
static lv_obj_t *s_avg_lbl;                    /* Promedio de la semana */
static lv_obj_t *s_hist_lbl;                   /* Semanas anteriores */
static int s_night = 0;                        /* Noche elegida (0 = lunes) */

/* ------------------------------------------------------------------ */
/*  Cálculos                                                          */
/* ------------------------------------------------------------------ */
static int bed_minute(void)  { return (BED_FIRST + lv_slider_get_value(s_bed) * STEP_MIN) % 1440; }
static int wake_minute(void) { return WAKE_FIRST + lv_slider_get_value(s_wake) * STEP_MIN; }

static int duration(void)                      /* Minutos dormidos (cruza la medianoche) */
{
    return (wake_minute() - bed_minute() + 1440) % 1440;
}

static void fmt_hm(char *buf, size_t len, int minutes) /* 485 -> "8 h 05 min" */
{
    snprintf(buf, len, "%d h %02d min", minutes / 60, minutes % 60);
}

/* ------------------------------------------------------------------ */
/*  Actualizar la pantalla                                            */
/* ------------------------------------------------------------------ */
static void update_sliders_text(void)          /* Textos de las barras y la duración */
{
    char d[24];
    const int b = bed_minute(), w = wake_minute(), dur = duration();
    lv_label_set_text_fmt(s_bed_lbl, "Me dormi:  %02d:%02d", b / 60, b % 60);
    lv_label_set_text_fmt(s_wake_lbl, "Desperte:  %02d:%02d", w / 60, w % 60);
    fmt_hm(d, sizeof(d), dur);
    if (dur == 0 || dur > MAX_SLEEP) lv_label_set_text(s_dur_lbl, "Revisa las horas");
    else lv_label_set_text_fmt(s_dur_lbl, "Dormiste %s", d);
}

static void refresh(void)                      /* Gráfica, promedio e historial */
{
    if (s_chart == NULL) return;
    const sleep_data_t *sd = sleep_store_get();
    for (int i = 0; i < 7; i++) {              /* Una barra por noche, en décimas de hora */
        lv_chart_set_series_value_by_id(s_chart, s_ser, i,
            sd->mins[i] ? (int32_t)(sd->mins[i] / 6) : LV_CHART_POINT_NONE);
    }
    lv_chart_refresh(s_chart);

    if (sd->week_start) {                      /* Inicio de la semana */
        char f[24];
        clock_format_date(sd->week_start, f, sizeof(f));
        lv_label_set_text_fmt(s_week_lbl, "Semana desde el lunes %s", f);
    } else {
        lv_label_set_text(s_week_lbl, "Esta semana (conectate a WiFi para la fecha)");
    }

    int nights;
    const uint16_t avg = sleep_store_week_avg(&nights);
    if (nights) {
        char a[24];
        fmt_hm(a, sizeof(a), avg);
        lv_label_set_text_fmt(s_avg_lbl, "Promedio: %s (%d %s)", a, nights, nights == 1 ? "noche" : "noches");
    } else {
        lv_label_set_text(s_avg_lbl, "Promedio: sin registros");
    }

    char h[160] = "Semanas anteriores: ";      /* Historial: "30 nov 7.2 h" ... */
    if (sd->hist_n == 0) {
        strcat(h, "aun no hay");
    }
    for (int i = 0; i < sd->hist_n && i < 4; i++) {
        char f[24], item[40];
        clock_format_date(sd->hist[i].week_start, f, sizeof(f));
        char *sp = strrchr(f, ' ');            /* Sin el año: "30 nov" */
        if (sp) *sp = '\0';
        snprintf(item, sizeof(item), "%s%s %d.%d h", i ? ",  " : "", f,
                 sd->hist[i].avg_min / 60, (sd->hist[i].avg_min % 60) / 6);
        strncat(h, item, sizeof(h) - strlen(h) - 1);
    }
    lv_label_set_text(s_hist_lbl, h);
}

/* ------------------------------------------------------------------ */
/*  Eventos                                                           */
/* ------------------------------------------------------------------ */
static void on_slider(lv_event_t *e) { (void)e; update_sliders_text(); } /* Se movió una barra */

static void on_night(lv_event_t *e)            /* Eligieron una noche */
{
    s_night = (int)lv_buttonmatrix_get_selected_button(lv_event_get_target_obj(e));
    lv_label_set_text(s_msg, "");
}

static void on_save(lv_event_t *e)             /* Guardar la noche */
{
    (void)e;
    const int dur = duration();
    if (dur == 0 || dur > MAX_SLEEP) {
        lv_label_set_text(s_msg, "Las horas no tienen sentido, revisalas.");
        return;
    }
    sleep_store_set_night(s_night, (uint16_t)dur,
                          (uint8_t)lv_slider_get_value(s_bed), (uint8_t)lv_slider_get_value(s_wake));
    lv_label_set_text_fmt(s_msg, clock_is_valid() ? "Guardado: noche del %s" :
                          "Guardado (%s). Sin hora de internet: conectate a WiFi.", DIAS_BTN[s_night]);
    refresh();
}

static void tick_cb(lv_timer_t *t)             /* Cada 30 s: ¿ya es lunes 10:00? */
{
    (void)t;
    if (sleep_store_tick()) refresh();         /* Semana nueva: gráfica en blanco */
}

void ui_sleep_start_timer(void)
{
    lv_timer_create(tick_cb, 30000, NULL);     /* Vive mientras la placa esté encendida */
}

void ui_sleep_open(void)                       /* Desde el icono Zzz */
{
    sleep_store_tick();                        /* Por si cambió la semana mientras estaba apagada */
    if (clock_is_valid()) {                    /* La noche de "ayer": hace 14 horas */
        struct tm t;
        clock_local(clock_now() - 14 * 3600, &t);
        s_night = (t.tm_wday + 6) % 7;         /* 0 = lunes */
    }
    lv_buttonmatrix_set_button_ctrl(s_nights, s_night, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_buttonmatrix_set_selected_button(s_nights, s_night);
    const sleep_data_t *sd = sleep_store_get();
    lv_slider_set_value(s_bed, sd->last_bed, LV_ANIM_OFF);   /* Últimas horas usadas */
    lv_slider_set_value(s_wake, sd->last_wake, LV_ANIM_OFF);
    update_sliders_text();
    lv_label_set_text(s_msg, "");
    refresh();
    ui_go(UI_SCREEN_SLEEP, true);
}

/* ------------------------------------------------------------------ */
/*  Construcción                                                      */
/* ------------------------------------------------------------------ */
static lv_obj_t *make_slider(lv_obj_t *scr, int32_t y, const ui_theme_t *th) /* Barra con el tema */
{
    lv_obj_t *s = lv_slider_create(scr);
    lv_obj_set_width(s, 330);
    lv_obj_set_pos(s, 30, y);
    lv_slider_set_range(s, 0, SLIDER_MAX);
    lv_obj_set_style_bg_color(s, lv_color_hex(th->soft), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, lv_color_hex(th->accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, lv_color_hex(th->accent), LV_PART_KNOB);
    lv_obj_set_ext_click_area(s, 14);          /* Más fácil de tocar */
    lv_obj_add_event_cb(s, on_slider, LV_EVENT_VALUE_CHANGED, NULL);
    return s;
}

lv_obj_t *ui_sleep_create(void)
{
    const ui_theme_t *th = settings_theme();
    lv_obj_t *scr = ui_screen_create();
    ui_header_create(scr, "Zzz  Horas de dormir", UI_SCREEN_HOME, NULL);
    const lv_color_t txt = lv_color_hex(th->text), muted = lv_color_hex(th->muted);

    /* ---- Registro (izquierda) ---- */
    lv_obj_t *l = ui_label_create(scr, "Noche del:", settings_font_small(), muted);
    lv_obj_set_pos(l, 20, UI_HEADER_HEIGHT + 8);
    s_nights = lv_buttonmatrix_create(scr);    /* Lun..Dom (solo uno marcado) */
    lv_buttonmatrix_set_map(s_nights, DIAS_BTN);
    lv_buttonmatrix_set_button_ctrl_all(s_nights, LV_BUTTONMATRIX_CTRL_CHECKABLE);
    lv_buttonmatrix_set_one_checked(s_nights, true);
    lv_obj_set_size(s_nights, 360, 52);
    lv_obj_set_pos(s_nights, 16, UI_HEADER_HEIGHT + 30);
    lv_obj_set_style_pad_all(s_nights, 4, 0);
    lv_obj_set_style_pad_gap(s_nights, 4, 0);
    lv_obj_set_style_text_font(s_nights, settings_font_small(), 0);
    lv_obj_set_style_bg_color(s_nights, lv_color_hex(th->accent), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_add_event_cb(s_nights, on_night, LV_EVENT_VALUE_CHANGED, NULL);

    s_bed_lbl = ui_label_create(scr, "", settings_font_body(), txt);
    lv_obj_set_pos(s_bed_lbl, 20, UI_HEADER_HEIGHT + 96);
    s_bed = make_slider(scr, UI_HEADER_HEIGHT + 132, th);

    s_wake_lbl = ui_label_create(scr, "", settings_font_body(), txt);
    lv_obj_set_pos(s_wake_lbl, 20, UI_HEADER_HEIGHT + 164);
    s_wake = make_slider(scr, UI_HEADER_HEIGHT + 200, th);

    s_dur_lbl = ui_label_create(scr, "", settings_font_title(), lv_color_hex(th->accent));
    lv_obj_set_pos(s_dur_lbl, 20, UI_HEADER_HEIGHT + 236);

    lv_obj_t *save = lv_button_create(scr);    /* Guardar */
    lv_obj_set_size(save, 360, 56);
    lv_obj_set_pos(save, 16, UI_HEADER_HEIGHT + 278);
    lv_obj_set_style_bg_color(save, lv_color_hex(th->accent), 0);
    lv_obj_add_event_cb(save, on_save, LV_EVENT_CLICKED, NULL);
    lv_obj_center(ui_label_create(save, LV_SYMBOL_SAVE "  Guardar noche", settings_font_body(), lv_color_white()));

    s_msg = ui_label_create(scr, "", settings_font_small(), muted);
    lv_obj_set_width(s_msg, 360);
    lv_label_set_long_mode(s_msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_msg, 20, UI_HEADER_HEIGHT + 344);

    /* ---- Gráfica (derecha) ---- */
    lv_obj_t *card = lv_obj_create(scr);       /* Tarjeta blanca */
    lv_obj_set_size(card, 392, BOARD_LCD_V_RES - UI_HEADER_HEIGHT - 16);
    lv_obj_set_pos(card, 392, UI_HEADER_HEIGHT + 8);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_set_scrollable(card, false);

    s_week_lbl = ui_label_create(card, "", settings_font_small(), lv_color_hex(0x555555));
    lv_obj_set_width(s_week_lbl, 370);
    lv_label_set_long_mode(s_week_lbl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(s_week_lbl, 0, 0);

    static const char *Y_TXT[] = { "12h", "9h", "6h", "3h", "0h" }; /* Etiquetas del eje Y */
    for (int i = 0; i < 5; i++) {
        lv_obj_t *y = ui_label_create(card, Y_TXT[i], &lv_font_montserrat_12, lv_color_hex(0x777777));
        lv_obj_set_pos(y, 0, 26 + i * 45);
    }

    s_chart = lv_chart_create(card);           /* Gráfica de barras */
    lv_chart_set_type(s_chart, LV_CHART_TYPE_BAR);
    lv_obj_set_size(s_chart, 330, 196);
    lv_obj_set_pos(s_chart, 36, 32);
    lv_chart_set_point_count(s_chart, 7);      /* Lunes a domingo */
    lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 120); /* 0 a 12 h (en décimas) */
    lv_chart_set_div_line_count(s_chart, 5, 0); /* Líneas cada 3 h */
    lv_obj_set_style_pad_all(s_chart, 0, 0);
    lv_obj_set_style_pad_column(s_chart, 14, 0); /* Espacio entre barras */
    lv_obj_set_style_border_width(s_chart, 0, 0);
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_line_color(s_chart, lv_color_hex(0xDDDDDD), 0);
    lv_obj_set_style_radius(s_chart, 6, LV_PART_ITEMS);
    s_ser = lv_chart_add_series(s_chart, lv_color_hex(th->accent), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_values(s_chart, s_ser, LV_CHART_POINT_NONE);

    lv_obj_t *xrow = lv_obj_create(card);      /* Lun..Dom debajo de las barras */
    lv_obj_remove_style_all(xrow);
    lv_obj_set_size(xrow, 330, 20);
    lv_obj_set_pos(xrow, 36, 234);
    lv_obj_set_flex_flow(xrow, LV_FLEX_FLOW_ROW);
    for (int i = 0; i < 7; i++) {
        lv_obj_t *d = ui_label_create(xrow, DIAS_BTN[i], &lv_font_montserrat_14, lv_color_hex(0x555555));
        lv_obj_set_width(d, 330 / 7);
        lv_obj_set_style_text_align(d, LV_TEXT_ALIGN_CENTER, 0);
    }

    s_avg_lbl = ui_label_create(card, "", settings_font_body(), lv_color_hex(th->accent));
    lv_obj_set_pos(s_avg_lbl, 0, 266);

    s_hist_lbl = ui_label_create(card, "", settings_font_small(), lv_color_hex(0x555555));
    lv_obj_set_width(s_hist_lbl, 370);
    lv_label_set_long_mode(s_hist_lbl, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(s_hist_lbl, 0, 302);

    lv_obj_t *note = ui_label_create(card, "Se reinicia cada lunes a las 10:00", &lv_font_montserrat_12,
                                     lv_color_hex(0x888888));
    lv_obj_align(note, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    const sleep_data_t *sd = sleep_store_get(); /* Valores iniciales */
    lv_slider_set_value(s_bed, sd->last_bed, LV_ANIM_OFF);
    lv_slider_set_value(s_wake, sd->last_wake, LV_ANIM_OFF);
    lv_buttonmatrix_set_button_ctrl(s_nights, s_night, LV_BUTTONMATRIX_CTRL_CHECKED);
    update_sliders_text();
    refresh();
    return scr;
}
