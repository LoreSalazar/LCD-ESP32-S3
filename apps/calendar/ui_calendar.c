/*
 * ui_calendar.c
 * Calendario del mes (izquierda) y eventos del día seleccionado (derecha).
 * Los días que tienen eventos se ven resaltados.
 * Con el sobre del encabezado se registra el correo de Google (y el código privado iCal).
 */

#include "ui_calendar.h"                       /* Interfaz pública */
#include "calendar_sync.h"                     /* Cuenta y eventos */
#include "ui.h"                                /* Navegación y ayudas */
#include "settings.h"                          /* Tema y fuentes */
#include "clock.h"                             /* Fecha de hoy */
#include "board_display.h"                     /* Resolución */
#include <stdio.h>                             /* snprintf */
#include <string.h>                            /* strlen */

static const char *MESES_LARGOS[12] = { "Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                                        "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre" };
static const char *DIAS[7] = { "Do", "Lu", "Ma", "Mi", "Ju", "Vi", "Sa" }; /* El calendario empieza en domingo */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static lv_obj_t *s_cal;                        /* Widget de calendario */
static lv_obj_t *s_month_lbl;                  /* "Diciembre 2026" */
static lv_obj_t *s_day_lbl;                    /* Día seleccionado */
static lv_obj_t *s_status;                     /* Estado de la descarga */
static lv_obj_t *s_events;                     /* Lista de eventos del día */
static lv_obj_t *s_email_ta, *s_key_ta, *s_setup_kb; /* Pantalla de registro */
static lv_obj_t *s_setup_msg;                  /* Mensaje de la pantalla de registro */
static int s_show_y = 2026, s_show_m = 1;      /* Mes que se está mostrando */
static lv_calendar_date_t s_sel = { 2026, 1, 1 }; /* Día seleccionado */
static lv_calendar_date_t s_marks[CAL_EVENTS_MAX]; /* Días con eventos (resaltados) */
static char s_status_txt[80] = "";             /* Último mensaje de estado */

static void show_day(void);                    /* Declaración adelantada */

/* ------------------------------------------------------------------ */
/*  Mes y días resaltados                                             */
/* ------------------------------------------------------------------ */
static void update_marks(void)                 /* Resalta los días con eventos */
{
    size_t n = 0;
    for (int i = 0; i < calendar_event_count(); i++) {
        const cal_event_t *e = calendar_event_at(i);
        if (n > 0 && s_marks[n - 1].year == e->year && s_marks[n - 1].month == e->month &&
            s_marks[n - 1].day == e->day) continue; /* Mismo día que el anterior (ya están ordenados) */
        s_marks[n].year = e->year; s_marks[n].month = e->month; s_marks[n].day = e->day;
        n++;
    }
    if (s_cal) lv_calendar_set_highlighted_dates(s_cal, s_marks, n);
}

static void show_month(void)                   /* Muestra s_show_y / s_show_m */
{
    if (s_cal == NULL) return;
    lv_calendar_set_month_shown(s_cal, s_show_y, s_show_m);
    lv_label_set_text_fmt(s_month_lbl, "%s %d", MESES_LARGOS[s_show_m - 1], s_show_y);
}

static void on_prev(lv_event_t *e)             /* Mes anterior */
{
    (void)e;
    if (--s_show_m < 1) { s_show_m = 12; s_show_y--; }
    show_month();
}

static void on_next(lv_event_t *e)             /* Mes siguiente */
{
    (void)e;
    if (++s_show_m > 12) { s_show_m = 1; s_show_y++; }
    show_month();
}

static void on_day_draw(lv_event_t *e)         /* Pinta los días con el color del tema */
{
    lv_draw_task_t *task = lv_event_get_draw_task(e);
    lv_obj_t *btnm = lv_event_get_current_target_obj(e);
    const lv_draw_dsc_base_t *base = lv_draw_task_get_draw_dsc(task);
    if (base == NULL || base->part != LV_PART_ITEMS) return;
    const uint32_t id = base->id1;             /* Qué día (botón) se está dibujando */
    const lv_color_t accent = lv_color_hex(settings_theme()->accent);
    lv_draw_fill_dsc_t *fill = lv_draw_task_get_fill_dsc(task);
    lv_draw_border_dsc_t *border = lv_draw_task_get_border_dsc(task);
    if (lv_buttonmatrix_has_button_ctrl(btnm, id, LV_BUTTONMATRIX_CTRL_CUSTOM_2)) { /* Con eventos */
        if (fill) { fill->color = accent; fill->opa = LV_OPA_40; }
        if (border) border->color = accent;
    }
    if (lv_buttonmatrix_has_button_ctrl(btnm, id, LV_BUTTONMATRIX_CTRL_CUSTOM_1)) { /* Hoy */
        if (border) { border->color = accent; border->width = 3; border->opa = LV_OPA_COVER; }
    }
}

static void on_day(lv_event_t *e)              /* Tocaron un día */
{
    lv_calendar_date_t d;
    if (lv_calendar_get_pressed_date(lv_event_get_current_target_obj(e), &d) == LV_RESULT_OK) {
        s_sel = d;                             /* Día elegido */
        show_day();                            /* Muestra sus eventos */
    }
}

/* ------------------------------------------------------------------ */
/*  Lista de eventos del día                                          */
/* ------------------------------------------------------------------ */
static void show_day(void)
{
    if (s_events == NULL) return;
    const ui_theme_t *th = settings_theme();
    lv_obj_clean(s_events);                    /* Borra la lista anterior */
    lv_label_set_text_fmt(s_day_lbl, "%d de %s %d", s_sel.day,
                          MESES_LARGOS[s_sel.month - 1], s_sel.year);
    lv_label_set_text(s_status, s_status_txt);

    if (!calendar_has_account()) {             /* Sin correo registrado */
        lv_obj_t *l = ui_label_create(s_events, "Registra tu correo de Google con el boton del sobre "
                                      "(arriba a la derecha) para ver tus eventos.",
                                      settings_font_body(), lv_color_hex(th->text));
        lv_obj_set_width(l, LV_PCT(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
        return;
    }

    int shown = 0;
    for (int i = 0; i < calendar_event_count(); i++) {
        const cal_event_t *e = calendar_event_at(i);
        if (e->year != s_sel.year || e->month != s_sel.month || e->day != s_sel.day) continue;
        lv_obj_t *row = lv_obj_create(s_events); /* Tarjeta del evento */
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(row, lv_color_hex(th->soft), 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_pad_all(row, 10, 0);
        lv_obj_set_scrollable(row, false);
        char hora[16];
        if (e->start_min < 0) snprintf(hora, sizeof(hora), "Todo el dia");
        else snprintf(hora, sizeof(hora), "%02d:%02d", e->start_min / 60, e->start_min % 60);
        lv_obj_t *h = ui_label_create(row, hora, settings_font_small(), lv_color_hex(th->accent));
        lv_obj_align(h, LV_ALIGN_TOP_LEFT, 0, 0);
        lv_obj_t *t = ui_label_create(row, e->summary, settings_font_body(), lv_color_hex(th->text));
        lv_obj_set_width(t, LV_PCT(100));
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_align(t, LV_ALIGN_TOP_LEFT, 0, 24);
        shown++;
    }
    if (shown == 0) {
        ui_label_create(s_events, "Sin eventos este dia.", settings_font_body(), lv_color_hex(th->muted));
    }
}

/* ------------------------------------------------------------------ */
/*  Descarga                                                          */
/* ------------------------------------------------------------------ */
static void on_sync_done(bool ok, const char *msg) /* Lo llama calendar_sync (con el candado tomado) */
{
    (void)ok;
    char fecha[24] = "";
    if (ok && clock_is_valid()) {              /* Hora de la actualización */
        struct tm t;
        clock_local(clock_now(), &t);
        snprintf(fecha, sizeof(fecha), " (%02d:%02d)", t.tm_hour, t.tm_min);
    }
    snprintf(s_status_txt, sizeof(s_status_txt), "%s%s", msg, fecha);
    update_marks();                            /* Resalta los días nuevos */
    show_day();                                /* Redibuja los eventos */
}

static void start_sync(void)                   /* Intenta descargar */
{
    if (!calendar_has_account()) {
        snprintf(s_status_txt, sizeof(s_status_txt), "Primero registra tu correo");
    } else if (calendar_sync_busy()) {
        snprintf(s_status_txt, sizeof(s_status_txt), "Descargando...");
    } else if (!clock_is_valid()) {
        snprintf(s_status_txt, sizeof(s_status_txt), "Conectate a WiFi para obtener la fecha");
    } else {
        snprintf(s_status_txt, sizeof(s_status_txt), "Descargando..."); /* Antes de empezar */
        if (s_status) lv_label_set_text(s_status, s_status_txt);
        if (!calendar_sync_start(on_sync_done)) {
            snprintf(s_status_txt, sizeof(s_status_txt), "Sin WiFi: conectate para actualizar");
        }
    }
    if (s_status) lv_label_set_text(s_status, s_status_txt);
}

void ui_calendar_autosync(void)                /* Al llegar la hora de internet */
{
    if (calendar_has_account() && calendar_event_count() == 0) start_sync();
}

static void on_refresh(lv_event_t *e) { (void)e; start_sync(); } /* Botón de actualizar */

/* ------------------------------------------------------------------ */
/*  Pantalla del calendario                                           */
/* ------------------------------------------------------------------ */
void ui_calendar_open(void)                    /* Desde el icono del calendario */
{
    if (clock_is_valid()) {                    /* Si ya sabemos la fecha, "hoy" es real */
        struct tm t;
        clock_local(clock_now(), &t);
        lv_calendar_set_today_date(s_cal, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        s_show_y = t.tm_year + 1900; s_show_m = t.tm_mon + 1;
        s_sel.year = s_show_y; s_sel.month = s_show_m; s_sel.day = t.tm_mday;
    }
    show_month();
    update_marks();
    show_day();
    ui_go(UI_SCREEN_CALENDAR, true);
    ui_calendar_autosync();                    /* Primera descarga si hace falta */
}

static void on_account(lv_event_t *e)          /* Botón del sobre: registrar correo */
{
    (void)e;
    lv_textarea_set_text(s_email_ta, calendar_email());
    lv_textarea_set_text(s_key_ta, calendar_key());
    lv_label_set_text(s_setup_msg, "");
    lv_keyboard_set_textarea(s_setup_kb, s_email_ta);
    ui_go(UI_SCREEN_CALENDAR_SETUP, true);
}

lv_obj_t *ui_calendar_create(void)
{
    const ui_theme_t *th = settings_theme();
    lv_obj_t *scr = ui_screen_create();
    lv_obj_t *hdr = ui_header_create(scr, "Calendario", UI_SCREEN_HOME, NULL);

    lv_obj_t *acc = ui_icon_button_create(hdr, LV_SYMBOL_ENVELOPE, 48, &lv_font_montserrat_24); /* Cuenta */
    lv_obj_align(acc, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(acc, on_account, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ref = ui_icon_button_create(hdr, LV_SYMBOL_REFRESH, 48, &lv_font_montserrat_24); /* Actualizar */
    lv_obj_align(ref, LV_ALIGN_RIGHT_MID, -60, 0);
    lv_obj_add_event_cb(ref, on_refresh, LV_EVENT_CLICKED, NULL);

    /* ---- Mes (izquierda) ---- */
    lv_obj_t *nav = lv_obj_create(scr);        /* Fila: < Mes año > */
    lv_obj_remove_style_all(nav);
    lv_obj_set_size(nav, 440, 44);
    lv_obj_align(nav, LV_ALIGN_TOP_LEFT, 16, UI_HEADER_HEIGHT + 8);
    lv_obj_t *prev = ui_icon_button_create(nav, LV_SYMBOL_LEFT, 44, &lv_font_montserrat_20);
    lv_obj_set_style_bg_color(prev, lv_color_hex(th->accent), 0);
    lv_obj_set_style_bg_opa(prev, LV_OPA_COVER, 0);
    lv_obj_align(prev, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_add_event_cb(prev, on_prev, LV_EVENT_CLICKED, NULL);
    lv_obj_t *next = ui_icon_button_create(nav, LV_SYMBOL_RIGHT, 44, &lv_font_montserrat_20);
    lv_obj_set_style_bg_color(next, lv_color_hex(th->accent), 0);
    lv_obj_set_style_bg_opa(next, LV_OPA_COVER, 0);
    lv_obj_align(next, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(next, on_next, LV_EVENT_CLICKED, NULL);
    s_month_lbl = ui_label_create(nav, "", settings_font_title(), lv_color_hex(th->text));
    lv_obj_center(s_month_lbl);

    s_cal = lv_calendar_create(scr);           /* Calendario */
    lv_obj_set_size(s_cal, 440, BOARD_LCD_V_RES - UI_HEADER_HEIGHT - 70);
    lv_obj_align(s_cal, LV_ALIGN_TOP_LEFT, 16, UI_HEADER_HEIGHT + 60);
    lv_calendar_set_day_names(s_cal, DIAS);    /* Días en español */
    lv_obj_set_style_text_font(s_cal, settings_font_small(), 0);
    lv_obj_set_style_border_width(s_cal, 0, 0);
    lv_obj_set_style_radius(s_cal, 14, 0);
    lv_obj_t *days = lv_calendar_get_btnmatrix(s_cal);
    lv_obj_set_style_text_font(days, settings_font_body(), 0);
    lv_obj_add_event_cb(days, on_day_draw, LV_EVENT_DRAW_TASK_ADDED, NULL); /* Colores del tema */
    lv_obj_add_event_cb(s_cal, on_day, LV_EVENT_VALUE_CHANGED, NULL);

    /* ---- Eventos (derecha) ---- */
    const int32_t rx = 472, rw = BOARD_LCD_H_RES - rx - 16;
    s_day_lbl = ui_label_create(scr, "", settings_font_title(), lv_color_hex(th->text));
    lv_obj_set_pos(s_day_lbl, rx, UI_HEADER_HEIGHT + 16);
    s_status = ui_label_create(scr, "", settings_font_small(), lv_color_hex(th->muted));
    lv_obj_set_width(s_status, rw);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(s_status, rx, UI_HEADER_HEIGHT + 48);

    s_events = lv_obj_create(scr);             /* Lista desplazable de eventos */
    lv_obj_remove_style_all(s_events);
    lv_obj_set_pos(s_events, rx, UI_HEADER_HEIGHT + 76);
    lv_obj_set_size(s_events, rw, BOARD_LCD_V_RES - UI_HEADER_HEIGHT - 86);
    lv_obj_set_flex_flow(s_events, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_events, 8, 0);
    lv_obj_set_scroll_dir(s_events, LV_DIR_VER);
    lv_obj_set_scrollable(s_events, true);

    if (clock_is_valid()) {                    /* "Hoy" (si ya se conoce la fecha) */
        struct tm t;
        clock_local(clock_now(), &t);
        lv_calendar_set_today_date(s_cal, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    }
    show_month();
    update_marks();
    show_day();
    return scr;
}

/* ------------------------------------------------------------------ */
/*  Pantalla de registro del correo                                   */
/* ------------------------------------------------------------------ */
static void on_ta_focus(lv_event_t *e)         /* Tocaron un campo: el teclado escribe ahí */
{
    lv_keyboard_set_textarea(s_setup_kb, lv_event_get_target_obj(e));
}

static void on_save(lv_event_t *e)             /* Botón Guardar o tecla OK */
{
    (void)e;
    const char *email = lv_textarea_get_text(s_email_ta);
    if (strchr(email, '@') == NULL || strlen(email) < 5) { /* Revisión sencilla del correo */
        lv_label_set_text(s_setup_msg, "Escribe un correo valido, por ejemplo nombre@gmail.com");
        return;
    }
    calendar_set_account(email, lv_textarea_get_text(s_key_ta)); /* Guarda en la flash */
    s_status_txt[0] = '\0';
    ui_go(UI_SCREEN_CALENDAR, false);          /* Regresa al calendario */
    start_sync();                              /* Descarga los eventos */
    show_day();
}

lv_obj_t *ui_calendar_setup_create(void)
{
    const ui_theme_t *th = settings_theme();
    lv_obj_t *scr = ui_screen_create();
    ui_header_create(scr, "Cuenta de calendario", UI_SCREEN_CALENDAR, NULL);

    lv_obj_t *l1 = ui_label_create(scr, "Correo", settings_font_body(), lv_color_hex(th->text));
    lv_obj_set_pos(l1, 20, UI_HEADER_HEIGHT + 20);
    s_email_ta = lv_textarea_create(scr);      /* Campo del correo */
    lv_textarea_set_one_line(s_email_ta, true);
    lv_textarea_set_max_length(s_email_ta, CAL_EMAIL_MAX);
    lv_textarea_set_placeholder_text(s_email_ta, "nombre@gmail.com");
    lv_obj_set_size(s_email_ta, 440, 48);
    lv_obj_set_pos(s_email_ta, 200, UI_HEADER_HEIGHT + 8);
    lv_obj_add_event_cb(s_email_ta, on_ta_focus, LV_EVENT_FOCUSED, NULL);

    lv_obj_t *l2 = ui_label_create(scr, "Codigo privado", settings_font_body(), lv_color_hex(th->text));
    lv_obj_set_pos(l2, 20, UI_HEADER_HEIGHT + 76);
    s_key_ta = lv_textarea_create(scr);        /* Campo del código privado */
    lv_textarea_set_one_line(s_key_ta, true);
    lv_textarea_set_max_length(s_key_ta, CAL_KEY_MAX);
    lv_textarea_set_placeholder_text(s_key_ta, "opcional: private-xxxxxxxx");
    lv_obj_set_size(s_key_ta, 440, 48);
    lv_obj_set_pos(s_key_ta, 200, UI_HEADER_HEIGHT + 64);
    lv_obj_add_event_cb(s_key_ta, on_ta_focus, LV_EVENT_FOCUSED, NULL);

    lv_obj_t *save = lv_button_create(scr);    /* Guardar */
    lv_obj_set_size(save, 124, 104);
    lv_obj_set_pos(save, 660, UI_HEADER_HEIGHT + 8);
    lv_obj_set_style_bg_color(save, lv_color_hex(th->accent), 0);
    lv_obj_add_event_cb(save, on_save, LV_EVENT_CLICKED, NULL);
    lv_obj_center(ui_label_create(save, LV_SYMBOL_SAVE "\nGuardar", settings_font_body(), lv_color_white()));

    lv_obj_t *help = ui_label_create(scr,
        "Codigo: en Google Calendar (computadora) > Configuracion > tu calendario > Integrar el "
        "calendario > Direccion secreta en formato iCal. Sin codigo, el calendario debe ser publico.",
        settings_font_small(), lv_color_hex(th->muted));
    lv_obj_set_width(help, BOARD_LCD_H_RES - 40);
    lv_label_set_long_mode(help, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(help, 20, UI_HEADER_HEIGHT + 122);

    s_setup_msg = ui_label_create(scr, "", settings_font_small(), lv_color_hex(0xC62828)); /* Errores */
    lv_obj_set_pos(s_setup_msg, 20, UI_HEADER_HEIGHT + 162);

    s_setup_kb = lv_keyboard_create(scr);      /* Teclado */
    lv_obj_set_size(s_setup_kb, BOARD_LCD_H_RES, 240);
    lv_obj_align(s_setup_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_text_font(s_setup_kb, &lv_font_montserrat_20, 0);
    lv_obj_set_style_bg_color(s_setup_kb, lv_color_hex(th->soft), 0);
    lv_obj_set_style_bg_color(s_setup_kb, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_text_color(s_setup_kb, lv_color_hex(0x333333), LV_PART_ITEMS);
    lv_keyboard_set_textarea(s_setup_kb, s_email_ta);
    lv_obj_add_event_cb(s_setup_kb, on_save, LV_EVENT_READY, NULL); /* Tecla OK = Guardar */
    return scr;
}
