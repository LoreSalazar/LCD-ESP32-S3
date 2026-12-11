/*
 * ui.c
 * Navegación, pantalla de inicio y ayudas de interfaz.
 *
 * Inicio: fondo del tema (rosa por defecto) y, a la derecha, una barra vertical
 * del color de acento con dos iconos: WiFi (arriba) y Ajustes (abajo de él).
 */

#include "ui.h"                                /* Interfaz pública de este módulo */
#include "ui_wifi.h"                           /* Pantallas de WiFi */
#include "ui_settings.h"                       /* Pantalla de ajustes */
#include "settings.h"                          /* Tema, fuentes y beep */
#include "wifi_manager.h"                      /* Estado del WiFi */
#include "board_display.h"                     /* Resolución de la pantalla */
#include "esp_lvgl_port.h"                     /* lvgl_port_lock / unlock */
#include "fonts.h"                             /* Iconos de hoja y calendario */
#include "ui_notes.h"                          /* Bloc de notas */
#include "ui_calendar.h"                       /* Calendario */
#include "ui_sleep.h"                          /* Registro de sueño */
#include "ui_apps.h"                           /* Pantalla de aplicaciones */
#include "ui_eload.h"                          /* Carga electrónica */
#include "home_clock.h"                        /* Reloj grande del inicio */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static lv_obj_t *s_screens[UI_SCREEN_COUNT];   /* Una pantalla por cada ui_screen_t */
static ui_screen_t s_current = UI_SCREEN_HOME; /* Pantalla que se está mostrando */
static lv_obj_t *s_home_wifi_icon;             /* Icono de WiFi de la barra (cambia de opacidad) */
static lv_obj_t *s_book_icon;                  /* Implementación PERSONAL de un icono de libro*/

/* ------------------------------------------------------------------ */
/*  Ayudas                                                            */
/* ------------------------------------------------------------------ */
lv_obj_t *ui_label_create(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);     /* Crea la etiqueta */
    lv_label_set_text(l, text);                /* Le pone el texto */
    lv_obj_set_style_text_font(l, font, 0);    /* Fuente */
    lv_obj_set_style_text_color(l, color, 0);  /* Color */
    return l;                                  /* La regresa */
}

lv_obj_t *ui_screen_create(void)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *scr = lv_obj_create(NULL);       /* Pantalla nueva (sin padre) */
    lv_obj_set_style_bg_color(scr, lv_color_hex(th->bg), 0); /* Color de fondo del tema */
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0); /* Fondo opaco */
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE); /* La pantalla no se desplaza */
    return scr;                                /* La regresa */
}

lv_obj_t *ui_icon_button_create(lv_obj_t *parent, const char *symbol, int32_t size, const lv_font_t *icon_font)
{
    /******************CREO QUE SE TRATA DE LOS CUADRADOS PARA TIPO DE LETRA ********/
    lv_obj_t *b = lv_button_create(parent);    /* Crea un botón */
    lv_obj_set_size(b, size, size);            /* Cuadrado */
    lv_obj_set_style_bg_color(b, lv_color_white(), 0); /* Blanco... */
    lv_obj_set_style_bg_opa(b, LV_OPA_20, 0);  /* ...casi transparente */
    lv_obj_set_style_bg_opa(b, LV_OPA_40, LV_STATE_PRESSED); /* Más visible al presionarlo */
    lv_obj_set_style_shadow_width(b, 0, 0);    /* Sin sombra */
    lv_obj_set_style_radius(b, 14, 0);         /* Esquinas redondeadas */
    lv_obj_set_ext_click_area(b, 8);           /* Área de toque un poco más grande que el botón */

    lv_obj_t *ico = ui_label_create(b, symbol, icon_font, lv_color_white()); /* Icono blanco */
    lv_obj_center(ico);                        /* Centrado en el botón */
    return b;                                  /* Lo regresa */
}

static void on_header_back(lv_event_t *e)      /* Botón "regresar" de cualquier encabezado */
{
    const ui_screen_t to = (ui_screen_t)(uintptr_t)lv_event_get_user_data(e); /* A qué pantalla regresar */
    ui_go(to, false);                          /* Regresa deslizando a la derecha */
}

lv_obj_t *ui_header_create(lv_obj_t *scr, const char *title, ui_screen_t back_to, lv_obj_t **out_title)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *h = lv_obj_create(scr);          /* Contenedor del encabezado */
    lv_obj_set_size(h, BOARD_LCD_H_RES, UI_HEADER_HEIGHT); /* Todo el ancho */
    lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 0);   /* Arriba */
    lv_obj_set_style_bg_color(h, lv_color_hex(th->accent), 0); /* Color de acento */
    lv_obj_set_style_radius(h, 0, 0);          /* Sin esquinas redondas */
    lv_obj_set_style_border_width(h, 0, 0);    /* Sin borde */
    lv_obj_set_style_pad_hor(h, 14, 0);        /* Margen a los lados */
    lv_obj_remove_flag(h, LV_OBJ_FLAG_SCROLLABLE); /* No se desplaza */

    lv_obj_t *back = ui_icon_button_create(h, LV_SYMBOL_LEFT, 48, &lv_font_montserrat_24); /* Botón regresar */
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0); /* A la izquierda */
    lv_obj_add_event_cb(back, on_header_back, LV_EVENT_CLICKED, (void *)(uintptr_t)back_to); /* Al tocar, regresa */

    lv_obj_t *t = ui_label_create(h, title, settings_font_title(), lv_color_white()); /* Título */
    lv_obj_set_width(t, BOARD_LCD_H_RES - 200); /* Ancho máximo */
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT); /* Si no cabe, termina en "..." */
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 68, 0); /* Junto al botón de regresar */
    if (out_title) {                           /* Si lo piden... */
        *out_title = t;                        /* ...regresa la etiqueta del título */
    }
    return h;                                  /* Regresa el encabezado */
}

/* ------------------------------------------------------------------ */
/*  Navegación                                                        */
/* ------------------------------------------------------------------ */
void ui_go(ui_screen_t screen, bool forward)
{
    if (screen >= UI_SCREEN_COUNT || s_screens[screen] == NULL) { /* Pantalla inválida */
        return;                                /* No hace nada */
    }
    s_current = screen;                        /* Recuerda cuál se muestra */
    lv_screen_load_anim(s_screens[screen],     /* Carga la pantalla */
                        forward ? LV_SCR_LOAD_ANIM_MOVE_LEFT : LV_SCR_LOAD_ANIM_MOVE_RIGHT, /* Dirección */
                        250, 0, false);        /* 250 ms, sin retraso, sin borrar la anterior */
}

/* ------------------------------------------------------------------ */
/*  Pantalla de inicio                                                */
/* ------------------------------------------------------------------ */
void ui_home_refresh(void)
{
    if (s_home_wifi_icon == NULL) {            /* Si aún no existe la pantalla */
        return;                                /* No hay nada que actualizar */
    }
    /* El icono de WiFi de la barra indica si hay conexión: a todo color o medio transparente */
    lv_obj_set_style_opa(s_home_wifi_icon, wifi_manager_is_connected() ? LV_OPA_COVER : LV_OPA_50, 0);
}

static void on_wifi_icon(lv_event_t *e)        /* Toque en el icono de WiFi */
{
    (void)e;                                   /* Sin uso */
    ui_go(UI_SCREEN_WIFI_LIST, true);          /* Va a la lista de redes */
    ui_wifi_start_scan();                      /* Y empieza a buscar */
}

static void on_settings_icon(lv_event_t *e)    /* Toque en el icono de ajustes */
{
    (void)e;                                   /* Sin uso */
    ui_go(UI_SCREEN_SETTINGS, true);           /* Va a ajustes */
}

static void on_book_icon(lv_event_t *e)        /* Toque en el icono de hoja */
{
    (void)e;                                   /* Sin uso */
    ui_notes_open();                           /* Abre el bloc de notas */
}

static void on_calendar_icon(lv_event_t *e)    /* Toque en el icono del calendario */
{
    (void)e;
    ui_calendar_open();                        /* Abre el calendario */
}

static void on_apps_icon(lv_event_t *e)        /* Toque en el icono de aplicaciones */
{
    (void)e;
    ui_go(UI_SCREEN_APPS, true);               /* Abre la ventana de aplicaciones */
}

static void on_sleep_icon(lv_event_t *e)       /* Toque en el icono Zzz */
{
    (void)e;
    ui_sleep_open();                           /* Abre el registro de sueño */
}

static lv_obj_t *home_create(void)
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *scr = ui_screen_create();        /* Pantalla con el fondo del tema */

    /* ---- Barra vertical de iconos (derecha) ---- */
    lv_obj_t *bar = lv_obj_create(scr);        /* Contenedor de la barra */
    lv_obj_set_size(bar, UI_BAR_WIDTH, BOARD_LCD_V_RES); /* Angosta y de todo el alto */
    lv_obj_align(bar, LV_ALIGN_TOP_RIGHT, 0, 0); /* Pegada a la derecha */
    lv_obj_set_style_bg_color(bar, lv_color_hex(th->accent), 0); /* Rosa fuerte (color de acento) */
    lv_obj_set_style_radius(bar, 0, 0);        /* Sin esquinas redondas */
    lv_obj_set_style_border_width(bar, 0, 0);  /* Sin borde */
    lv_obj_set_style_pad_top(bar, 12, 0);      /* Margen superior */
    lv_obj_set_style_pad_bottom(bar, 0, 0);    /* Sin margen inferior: caben 6 iconos */
    lv_obj_set_style_pad_row(bar, 12, 0);      /* Espacio entre iconos */
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_COLUMN); /* Iconos uno debajo del otro */
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); /* Arriba y centrados */
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE); /* No se desplaza */

    lv_obj_t *btn_wifi = ui_icon_button_create(bar, LV_SYMBOL_WIFI, 64, &lv_font_montserrat_32); /* Icono WiFi */
    lv_obj_add_event_cb(btn_wifi, on_wifi_icon, LV_EVENT_CLICKED, NULL); /* Al tocar: lista de redes */
    s_home_wifi_icon = btn_wifi;               /* Se guarda para cambiar su opacidad */

    lv_obj_t *btn_set = ui_icon_button_create(bar, LV_SYMBOL_SETTINGS, 64, &lv_font_montserrat_32); /* Tuerca */
    lv_obj_add_event_cb(btn_set, on_settings_icon, LV_EVENT_CLICKED, NULL);

    s_book_icon = ui_icon_button_create(bar, MI_SYMBOL_NOTA, 64, &icono_nota_32); /* Hoja */
    lv_obj_add_event_cb(s_book_icon, on_book_icon, LV_EVENT_CLICKED, NULL);       /* Al tocar */

    lv_obj_t *btn_cal = ui_icon_button_create(bar, MI_SYMBOL_CALENDARIO, 64, &icono_nota_32); /* Calendario */
    lv_obj_add_event_cb(btn_cal, on_calendar_icon, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btn_zzz = ui_icon_button_create(bar, "Zzz", 64, &lv_font_montserrat_24); /* Dormir */
    lv_obj_add_event_cb(btn_zzz, on_sleep_icon, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btn_apps = ui_icon_button_create(bar, MI_SYMBOL_APPS, 64, &icono_nota_32); /* Aplicaciones */
    lv_obj_add_event_cb(btn_apps, on_apps_icon, LV_EVENT_CLICKED, NULL);

    /* ---- Reloj al centro de todo el espacio libre (a la izquierda de la barra) ---- */
    home_clock_create(scr, 8, 8, BOARD_LCD_H_RES - UI_BAR_WIDTH - 16, BOARD_LCD_V_RES - 16);

    ui_home_refresh();                         /* Opacidad del icono de WiFi */
    return scr;                                /* Regresa la pantalla */
}

/* ------------------------------------------------------------------ */
/*  Creación y reconstrucción                                         */
/* ------------------------------------------------------------------ */
static void create_all(void)                   /* Crea todas las pantallas con el tema y letra actuales */
{
    s_screens[UI_SCREEN_HOME] = home_create();                       /* Inicio */
    s_screens[UI_SCREEN_WIFI_LIST] = ui_wifi_list_create();          /* Lista de redes */
    s_screens[UI_SCREEN_WIFI_PASSWORD] = ui_wifi_password_create();  /* Contraseña */
    s_screens[UI_SCREEN_SETTINGS] = ui_settings_create();            /* Ajustes */
    s_screens[UI_SCREEN_NOTES] = ui_notes_list_create();             /* Lista de notas */
    s_screens[UI_SCREEN_NOTE_EDIT] = ui_notes_edit_create();         /* Editor de notas */
    s_screens[UI_SCREEN_CALENDAR] = ui_calendar_create();            /* Calendario */
    s_screens[UI_SCREEN_CALENDAR_SETUP] = ui_calendar_setup_create(); /* Correo del calendario */
    s_screens[UI_SCREEN_SLEEP] = ui_sleep_create();                  /* Registro de sueño */
    s_screens[UI_SCREEN_APPS] = ui_apps_create();                    /* Aplicaciones */
    s_screens[UI_SCREEN_ELOAD] = ui_eload_create();                  /* Carga electrónica */
}

static void on_any_click(lv_event_t *e)        /* Se llama en CADA toque de cualquier botón */
{
    (void)e;                                   /* Sin uso */
    settings_beep();                           /* Hace "beep" si el sonido está activado */
}

void ui_init(lv_indev_t *touch)
{
    if (lvgl_port_lock(0)) {                   /* Toma el candado de LVGL (estamos fuera de su tarea) */
        settings_apply_brightness();           /* Crea la capa de brillo */
        create_all();                          /* Crea las pantallas */
        lv_screen_load(s_screens[UI_SCREEN_HOME]); /* Muestra el inicio */
        lv_indev_add_event_cb(touch, on_any_click, LV_EVENT_CLICKED, NULL); /* Beep en cada clic */
        ui_sleep_start_timer();                /* Revisa cada 30 s si ya es lunes 10:00 */
        lvgl_port_unlock();                    /* Suelta el candado */
    }
}

void ui_rebuild(void)
{
    lv_obj_t *old[UI_SCREEN_COUNT];            /* Pantallas viejas */
    for (int i = 0; i < UI_SCREEN_COUNT; i++) {
        old[i] = s_screens[i];                 /* Se guardan para borrarlas después */
    }
    s_home_wifi_icon = NULL;                   /* Evita usar el icono viejo mientras tanto */
    create_all();                              /* Crea las nuevas con el tema / letra nuevos */
    lv_screen_load(s_screens[s_current]);      /* Muestra la misma pantalla en la que estaba (sin animación) */
    for (int i = 0; i < UI_SCREEN_COUNT; i++) {
        lv_obj_delete_async(old[i]);           /* Borra las viejas cuando sea seguro */
    }
}
