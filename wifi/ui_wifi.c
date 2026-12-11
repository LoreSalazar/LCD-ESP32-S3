/*
 * ui_wifi.c
 * Pantalla 1: lista de redes (toca una para conectarte).
 * Pantalla 2: contraseña con teclado táctil y botón Conectar.
 *
 * Los callbacks del WiFi llegan desde otras tareas, por eso cada uno toma
 * el candado de LVGL (lvgl_port_lock) antes de tocar la pantalla.
 */

#include "ui_wifi.h"                           /* Interfaz pública de este módulo */
#include "ui.h"                                /* Navegación y ayudas */
#include "settings.h"                          /* Tema y fuentes */
#include "board_display.h"                     /* Resolución */
#include "esp_lvgl_port.h"                     /* lvgl_port_lock / unlock */
#include <string.h>                            /* strlen, strncpy, strcmp, memcpy */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
/* Lista */
static lv_obj_t *s_list;                       /* Contenedor de las filas */
static lv_obj_t *s_list_msg;                   /* Mensaje: "buscando", "N redes", errores */
static lv_obj_t *s_list_spinner;               /* Ruedita de "cargando" */
static lv_obj_t *s_btn_refresh;                /* Botón de volver a buscar */
static wifi_ap_record_t s_aps[WIFI_MANAGER_MAX_APS]; /* Copia de las redes mostradas */
static uint16_t s_ap_count;                    /* Cuántas hay */

/* Contraseña */
static lv_obj_t *s_pass_title;                 /* Título con el nombre de la red */
static lv_obj_t *s_ta;                         /* Campo de texto de la contraseña */
static lv_obj_t *s_btn_eye;                    /* Botón mostrar/ocultar */
static lv_obj_t *s_eye_icon;                   /* Icono del ojo */
static lv_obj_t *s_btn_connect;                /* Botón Conectar */
static lv_obj_t *s_pass_msg;                   /* Mensajes: instrucciones / error / conectado */
static lv_obj_t *s_pass_spinner;               /* Ruedita mientras conecta */
static lv_obj_t *s_kb;                         /* Teclado */
static char s_sel_ssid[33];                    /* Red elegida */
static wifi_auth_mode_t s_sel_auth;            /* Seguridad de la red elegida */

/* ------------------------------------------------------------------ */
/*  Utilidades                                                        */
/* ------------------------------------------------------------------ */
static const char *auth_text(wifi_auth_mode_t a) /* Nombre corto de la seguridad */
{
    switch (a) {
    case WIFI_AUTH_OPEN:            return "Abierta";
    case WIFI_AUTH_WEP:             return "WEP";
    case WIFI_AUTH_WPA_PSK:         return "WPA";
    case WIFI_AUTH_WPA2_PSK:        return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/WPA2";
    case WIFI_AUTH_WPA3_PSK:        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/WPA3";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "Empresarial";
    default:                        return "Segura";
    }
}

static lv_color_t rssi_color(int8_t rssi)      /* Color del icono según la señal */
{
    if (rssi >= -55) return lv_color_hex(0x2E9E5B); /* Excelente: verde */
    if (rssi >= -65) return lv_color_hex(0x7CB342); /* Buena: verde claro */
    if (rssi >= -75) return lv_color_hex(0xF2A33A); /* Regular: naranja */
    return lv_color_hex(0xE0533D);                  /* Débil: rojo */
}

static void msg_set(lv_obj_t *label, const char *text, uint32_t color) /* Cambia texto y color de un mensaje */
{
    lv_label_set_text(label, text);            /* Texto */
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0); /* Color */
}

/* ================================================================== */
/*  Lista de redes                                                    */
/* ================================================================== */
static void open_password(uint16_t idx);       /* Declaración adelantada */

static void on_row_clicked(lv_event_t *e)      /* Toque en una fila */
{
    const uint16_t idx = (uint16_t)(uintptr_t)lv_event_get_user_data(e); /* Qué fila fue */
    if (idx >= s_ap_count) return;             /* Índice inválido: nada */
    if (s_aps[idx].ssid[0] == '\0') {          /* Red oculta (sin nombre) */
        msg_set(s_list_msg, "Las redes ocultas no se pueden elegir.", settings_theme()->muted); /* Aviso */
        return;                                /* No abre el teclado */
    }
    open_password(idx);                        /* Abre la pantalla de contraseña */
}

static void row_add(uint16_t idx)              /* Agrega una fila a la lista */
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    const wifi_ap_record_t *ap = &s_aps[idx];  /* Red de esta fila */
    const char *ssid = (const char *)ap->ssid; /* Su nombre */
    const bool current = wifi_manager_is_connected() && ssid[0] &&
                         strcmp(ssid, wifi_manager_ssid()) == 0; /* ¿Es la red a la que ya estamos conectados? */

    lv_obj_t *row = lv_obj_create(s_list);     /* Contenedor de la fila */
    lv_obj_set_size(row, LV_PCT(100), 64);     /* Todo el ancho, 64 px de alto */
    lv_obj_set_style_bg_color(row, lv_color_hex(th->soft), 0); /* Fondo suave */
    lv_obj_set_style_bg_color(row, lv_color_hex(th->bg), LV_STATE_PRESSED); /* Cambia al presionar */
    lv_obj_set_style_border_width(row, current ? 2 : 0, 0); /* Borde si es la red actual */
    lv_obj_set_style_border_color(row, lv_color_hex(th->accent), 0); /* Borde del color de acento */
    lv_obj_set_style_radius(row, 12, 0);       /* Esquinas redondas */
    lv_obj_set_style_pad_hor(row, 16, 0);      /* Margen lateral */
    lv_obj_set_style_pad_ver(row, 0, 0);       /* Sin margen vertical */
    lv_obj_set_style_pad_column(row, 14, 0);   /* Espacio entre elementos */
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW); /* Elementos en fila */
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); /* Centrados verticalmente */
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE); /* La fila no se desplaza sola */
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE); /* Se puede tocar */
    lv_obj_add_event_cb(row, on_row_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)idx); /* Al tocar: abre contraseña */

    lv_obj_t *ico = ui_label_create(row, LV_SYMBOL_WIFI, &lv_font_montserrat_24, rssi_color(ap->rssi)); /* Icono de señal */
    (void)ico;                                 /* No se vuelve a usar */

    lv_obj_t *name = ui_label_create(row, ssid[0] ? ssid : "(red oculta)", settings_font_body(),
                                     lv_color_hex(ssid[0] ? th->text : th->muted)); /* Nombre */
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT); /* Si es muy largo termina en "..." */
    lv_obj_set_flex_grow(name, 1);             /* Ocupa el espacio que sobra */

    lv_obj_t *info = ui_label_create(row, "", settings_font_small(), lv_color_hex(th->muted)); /* Detalle */
    if (current) {                             /* Si es la red actual */
        lv_label_set_text(info, "Conectado");  /* Lo dice */
        lv_obj_set_style_text_color(info, lv_color_hex(th->accent), 0); /* En color de acento */
    } else {                                   /* Si no */
        lv_label_set_text_fmt(info, "%s   %d dBm", auth_text(ap->authmode), (int)ap->rssi); /* Seguridad y señal */
    }

    ui_label_create(row, LV_SYMBOL_RIGHT, &lv_font_montserrat_16, lv_color_hex(th->muted)); /* Flechita ">" */
}

static void list_set_busy(bool busy)           /* Muestra u oculta el estado de "buscando" */
{
    if (busy) {                                /* Empieza a buscar */
        lv_obj_clean(s_list);                  /* Borra las filas anteriores */
        s_ap_count = 0;                        /* Ya no hay redes válidas */
        lv_obj_remove_flag(s_list_spinner, LV_OBJ_FLAG_HIDDEN); /* Muestra la ruedita */
        lv_obj_add_state(s_btn_refresh, LV_STATE_DISABLED);     /* Desactiva "volver a buscar" */
        msg_set(s_list_msg, "Buscando redes...", settings_theme()->text); /* Mensaje */
    } else {                                   /* Terminó */
        lv_obj_add_flag(s_list_spinner, LV_OBJ_FLAG_HIDDEN);    /* Oculta la ruedita */
        lv_obj_remove_state(s_btn_refresh, LV_STATE_DISABLED);  /* Reactiva el botón */
    }
}

void ui_wifi_start_scan(void)                  /* Pide un escaneo (desde la tarea de LVGL) */
{
    if (wifi_manager_scan()) {                 /* Si el módulo aceptó el pedido... */
        list_set_busy(true);                   /* ...muestra "buscando" */
    } else if (wifi_manager_is_connecting()) { /* Si no, y es porque se está conectando */
        msg_set(s_list_msg, "Espera a que termine la conexion.", settings_theme()->muted); /* Aviso */
    }
}

static void on_refresh(lv_event_t *e)          /* Botón de volver a buscar */
{
    (void)e;                                   /* Sin uso */
    ui_wifi_start_scan();                      /* Busca de nuevo */
}

lv_obj_t *ui_wifi_list_create(void)            /* Construye la pantalla de la lista */
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *scr = ui_screen_create();        /* Pantalla con fondo del tema */
    lv_obj_t *hdr = ui_header_create(scr, "Redes disponibles", UI_SCREEN_HOME, NULL); /* Encabezado (regresa al inicio) */

    s_btn_refresh = ui_icon_button_create(hdr, LV_SYMBOL_REFRESH, 48, &lv_font_montserrat_24); /* Botón refrescar */
    lv_obj_align(s_btn_refresh, LV_ALIGN_RIGHT_MID, 0, 0); /* A la derecha del encabezado */
    lv_obj_add_event_cb(s_btn_refresh, on_refresh, LV_EVENT_CLICKED, NULL); /* Al tocar: buscar */

    s_list_msg = ui_label_create(scr, "Toca el icono de refrescar para buscar redes",
                                 settings_font_small(), lv_color_hex(th->text)); /* Mensaje inicial */
    lv_obj_align(s_list_msg, LV_ALIGN_TOP_LEFT, 24, UI_HEADER_HEIGHT + 12); /* Debajo del encabezado */

    s_list = lv_obj_create(scr);               /* Contenedor desplazable de las filas */
    lv_obj_set_size(s_list, BOARD_LCD_H_RES - 32, BOARD_LCD_V_RES - UI_HEADER_HEIGHT - 50); /* Tamaño */
    lv_obj_align(s_list, LV_ALIGN_BOTTOM_MID, 0, -8); /* Abajo */
    lv_obj_set_style_bg_opa(s_list, LV_OPA_TRANSP, 0); /* Fondo transparente */
    lv_obj_set_style_border_width(s_list, 0, 0); /* Sin borde */
    lv_obj_set_style_pad_all(s_list, 4, 0);    /* Margen interno */
    lv_obj_set_style_pad_row(s_list, 8, 0);    /* Espacio entre filas */
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN); /* Filas una debajo de otra */
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER); /* Se desplaza solo vertical */

    s_list_spinner = lv_spinner_create(scr);   /* Ruedita de carga */
    lv_obj_set_size(s_list_spinner, 90, 90);   /* Tamaño */
    lv_obj_align(s_list_spinner, LV_ALIGN_CENTER, 0, 30); /* Al centro */
    lv_obj_set_style_arc_color(s_list_spinner, lv_color_hex(th->accent), LV_PART_INDICATOR); /* Arco que gira */
    lv_obj_set_style_arc_color(s_list_spinner, lv_color_hex(th->soft), LV_PART_MAIN); /* Arco de fondo */
    lv_obj_add_flag(s_list_spinner, LV_OBJ_FLAG_HIDDEN); /* Oculta al inicio */

    s_ap_count = 0;                            /* Lista vacía */
    return scr;                                /* Regresa la pantalla */
}

/* ================================================================== */
/*  Contraseña                                                        */
/* ================================================================== */
static void pass_set_busy(bool busy)           /* Bloquea o libera la pantalla mientras conecta */
{
    if (busy) {
        lv_obj_remove_flag(s_pass_spinner, LV_OBJ_FLAG_HIDDEN); /* Muestra la ruedita */
        lv_obj_add_state(s_btn_connect, LV_STATE_DISABLED);     /* Desactiva Conectar */
        lv_obj_add_state(s_kb, LV_STATE_DISABLED);              /* Desactiva el teclado */
    } else {
        lv_obj_add_flag(s_pass_spinner, LV_OBJ_FLAG_HIDDEN);    /* Oculta la ruedita */
        lv_obj_remove_state(s_btn_connect, LV_STATE_DISABLED);  /* Reactiva Conectar */
        lv_obj_remove_state(s_kb, LV_STATE_DISABLED);           /* Reactiva el teclado */
    }
}

static void connect_now(const char *password)  /* Pide la conexión al módulo de WiFi */
{
    pass_set_busy(true);                       /* Bloquea la pantalla */
    msg_set(s_pass_msg, "Conectando...", settings_theme()->text); /* Mensaje */
    if (wifi_manager_connect(s_sel_ssid, password) != ESP_OK) { /* Si no pudo ni empezar */
        pass_set_busy(false);                  /* Libera la pantalla */
        msg_set(s_pass_msg, "No se pudo iniciar la conexion.", 0xC62828); /* Error en rojo */
    }
}

static void try_connect(void)                  /* Valida la contraseña y conecta */
{
    if (wifi_manager_is_connecting()) return;  /* Ya está conectando: nada */
    const char *pwd = lv_textarea_get_text(s_ta); /* Lo que escribió el usuario */
    const bool needs_8 = s_sel_auth != WIFI_AUTH_OPEN && s_sel_auth != WIFI_AUTH_WEP; /* WPA/WPA2/WPA3 piden 8+ */
    if (needs_8 && strlen(pwd) < 8) {          /* Si es muy corta */
        msg_set(s_pass_msg, "La contrasena debe tener al menos 8 caracteres.", 0xC62828); /* Avisa */
        return;                                /* No intenta */
    }
    connect_now(pwd);                          /* Conecta con la contraseña del usuario */
}

static void on_connect(lv_event_t *e) { (void)e; try_connect(); } /* Botón Conectar */

static void on_kb(lv_event_t *e)               /* Teclas especiales del teclado */
{
    if (lv_event_get_code(e) == LV_EVENT_READY) {  /* Tecla OK (palomita) */
        try_connect();                         /* Conecta */
    } else {                                   /* Tecla de cerrar teclado */
        ui_go(UI_SCREEN_WIFI_LIST, false);     /* Regresa a la lista */
    }
}

static void on_eye(lv_event_t *e)              /* Mostrar / ocultar contraseña */
{
    (void)e;                                   /* Sin uso */
    const bool hidden = lv_textarea_get_password_mode(s_ta); /* ¿Está oculta? */
    lv_textarea_set_password_mode(s_ta, !hidden); /* Invierte */
    lv_label_set_text(s_eye_icon, hidden ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN); /* Cambia el icono */
}

static void open_password(uint16_t idx)        /* Prepara la pantalla de contraseña para una red */
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    strncpy(s_sel_ssid, (const char *)s_aps[idx].ssid, sizeof(s_sel_ssid) - 1); /* Guarda el nombre */
    s_sel_ssid[sizeof(s_sel_ssid) - 1] = '\0'; /* Asegura el fin de cadena */
    s_sel_auth = s_aps[idx].authmode;          /* Guarda la seguridad */

    lv_label_set_text(s_pass_title, s_sel_ssid); /* Título = nombre de la red */
    lv_textarea_set_text(s_ta, "");            /* Campo vacío */
    lv_textarea_set_password_mode(s_ta, true); /* Contraseña oculta */
    lv_label_set_text(s_eye_icon, LV_SYMBOL_EYE_OPEN); /* Icono del ojo abierto */
    pass_set_busy(false);                      /* Pantalla libre */

    const bool open = (s_sel_auth == WIFI_AUTH_OPEN); /* ¿Red sin contraseña? */
    if (open) {                                /* Red abierta: */
        lv_obj_add_flag(s_ta, LV_OBJ_FLAG_HIDDEN);       /* sin campo */
        lv_obj_add_flag(s_btn_eye, LV_OBJ_FLAG_HIDDEN);  /* sin ojo */
        lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);       /* sin teclado */
    } else {                                   /* Red con contraseña: */
        lv_obj_remove_flag(s_ta, LV_OBJ_FLAG_HIDDEN);    /* muestra el campo */
        lv_obj_remove_flag(s_btn_eye, LV_OBJ_FLAG_HIDDEN); /* el ojo */
        lv_obj_remove_flag(s_kb, LV_OBJ_FLAG_HIDDEN);    /* y el teclado */
        lv_keyboard_set_mode(s_kb, LV_KEYBOARD_MODE_TEXT_LOWER); /* Empieza en minúsculas */
        msg_set(s_pass_msg, "Escribe la contrasena y toca Conectar", th->muted); /* Instrucción */
    }
    ui_go(UI_SCREEN_WIFI_PASSWORD, true);      /* Muestra la pantalla */
    if (open) {                                /* Si es abierta... */
        connect_now("");                       /* ...se conecta directo sin contraseña */
    }
}

lv_obj_t *ui_wifi_password_create(void)        /* Construye la pantalla de contraseña */
{
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    lv_obj_t *scr = ui_screen_create();        /* Pantalla con fondo del tema */
    ui_header_create(scr, "", UI_SCREEN_WIFI_LIST, &s_pass_title); /* Encabezado (regresa a la lista) */

    s_ta = lv_textarea_create(scr);            /* Campo de la contraseña */
    lv_obj_set_size(s_ta, 500, 56);            /* Tamaño */
    lv_obj_align(s_ta, LV_ALIGN_TOP_LEFT, 24, UI_HEADER_HEIGHT + 14); /* Debajo del encabezado */
    lv_textarea_set_one_line(s_ta, true);      /* Una sola línea */
    lv_textarea_set_password_mode(s_ta, true); /* Muestra puntos en vez de letras */
    lv_textarea_set_password_show_time(s_ta, 600); /* Deja ver cada letra 0.6 s */
    lv_textarea_set_max_length(s_ta, 63);      /* Máximo de WPA2: 63 caracteres */
    lv_textarea_set_placeholder_text(s_ta, "Contrasena"); /* Texto guía */
    lv_obj_set_style_text_font(s_ta, &lv_font_montserrat_24, 0); /* Montserrat siempre (tiene el punto de contraseña) */
    lv_obj_set_style_radius(s_ta, 12, 0);      /* Esquinas redondas */
    lv_obj_set_style_border_color(s_ta, lv_color_hex(th->accent), 0); /* Borde de acento */
    lv_obj_add_state(s_ta, LV_STATE_FOCUSED);  /* Enfocado: muestra el cursor */

    s_btn_eye = lv_button_create(scr);         /* Botón del ojo */
    lv_obj_set_size(s_btn_eye, 56, 56);        /* Tamaño */
    lv_obj_align_to(s_btn_eye, s_ta, LV_ALIGN_OUT_RIGHT_MID, 10, 0); /* A la derecha del campo */
    lv_obj_set_style_bg_color(s_btn_eye, lv_color_white(), 0); /* Blanco */
    lv_obj_set_style_radius(s_btn_eye, 12, 0); /* Esquinas redondas */
    lv_obj_add_event_cb(s_btn_eye, on_eye, LV_EVENT_CLICKED, NULL); /* Al tocar: mostrar/ocultar */
    s_eye_icon = ui_label_create(s_btn_eye, LV_SYMBOL_EYE_OPEN, &lv_font_montserrat_24,
                                 lv_color_hex(th->accent)); /* Icono */
    lv_obj_center(s_eye_icon);                 /* Centrado */

    s_btn_connect = lv_button_create(scr);     /* Botón Conectar */
    lv_obj_set_size(s_btn_connect, 160, 56);   /* Tamaño */
    lv_obj_align(s_btn_connect, LV_ALIGN_TOP_RIGHT, -24, UI_HEADER_HEIGHT + 14); /* Arriba a la derecha */
    lv_obj_set_style_bg_color(s_btn_connect, lv_color_hex(th->accent), 0); /* Color de acento */
    lv_obj_set_style_radius(s_btn_connect, 12, 0); /* Esquinas redondas */
    lv_obj_add_event_cb(s_btn_connect, on_connect, LV_EVENT_CLICKED, NULL); /* Al tocar: conectar */
    lv_obj_center(ui_label_create(s_btn_connect, "Conectar", settings_font_body(), lv_color_white())); /* Texto */

    s_pass_msg = ui_label_create(scr, "", settings_font_small(), lv_color_hex(th->muted)); /* Mensajes */
    lv_obj_align(s_pass_msg, LV_ALIGN_TOP_LEFT, 28, UI_HEADER_HEIGHT + 80); /* Debajo del campo */

    s_pass_spinner = lv_spinner_create(scr);   /* Ruedita pequeña */
    lv_obj_set_size(s_pass_spinner, 28, 28);   /* Tamaño */
    lv_obj_set_style_arc_width(s_pass_spinner, 4, LV_PART_MAIN);      /* Grosor del fondo */
    lv_obj_set_style_arc_width(s_pass_spinner, 4, LV_PART_INDICATOR); /* Grosor del arco */
    lv_obj_set_style_arc_color(s_pass_spinner, lv_color_hex(th->accent), LV_PART_INDICATOR); /* Color */
    lv_obj_align(s_pass_spinner, LV_ALIGN_TOP_RIGHT, -30, UI_HEADER_HEIGHT + 78); /* Posición */
    lv_obj_add_flag(s_pass_spinner, LV_OBJ_FLAG_HIDDEN); /* Oculta al inicio */

    s_kb = lv_keyboard_create(scr);            /* Teclado en pantalla */
    lv_obj_set_size(s_kb, BOARD_LCD_H_RES, 290); /* Todo el ancho, 290 px de alto */
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, 0); /* Abajo */
    lv_keyboard_set_textarea(s_kb, s_ta);      /* Escribe en el campo de contraseña */
    lv_obj_set_style_text_font(s_kb, &lv_font_montserrat_20, 0); /* Montserrat (tiene los iconos de teclas) */
    lv_obj_set_style_bg_color(s_kb, lv_color_hex(th->soft), 0); /* Fondo del teclado */
    lv_obj_set_style_bg_color(s_kb, lv_color_white(), LV_PART_ITEMS); /* Teclas blancas */
    lv_obj_set_style_text_color(s_kb, lv_color_hex(0x333333), LV_PART_ITEMS); /* Letras oscuras */
    lv_obj_set_style_bg_color(s_kb, lv_color_hex(th->bg), LV_PART_ITEMS | LV_STATE_PRESSED); /* Tecla presionada */
    lv_obj_add_event_cb(s_kb, on_kb, LV_EVENT_READY, NULL);  /* Tecla OK */
    lv_obj_add_event_cb(s_kb, on_kb, LV_EVENT_CANCEL, NULL); /* Tecla cerrar */
    return scr;                                /* Regresa la pantalla */
}

/* ================================================================== */
/*  Callbacks del módulo de WiFi (vienen de otras tareas)              */
/* ================================================================== */
static void go_home_cb(lv_timer_t *t)          /* Se ejecuta 1.5 s después de conectar */
{
    (void)t;                                   /* Sin uso */
    ui_go(UI_SCREEN_HOME, false);              /* Regresa al inicio */
}

static void cb_scan_done(const wifi_ap_record_t *aps, uint16_t n, esp_err_t err) /* Terminó el escaneo */
{
    if (!lvgl_port_lock(0)) return;            /* Toma el candado de LVGL */
    list_set_busy(false);                      /* Quita el "buscando" */
    memcpy(s_aps, aps, n * sizeof(aps[0]));    /* Copia las redes */
    s_ap_count = n;                            /* Cuántas son */
    const ui_theme_t *th = settings_theme();   /* Tema actual */
    if (err != ESP_OK) {                       /* Error */
        msg_set(s_list_msg, "No se pudo buscar redes. Intenta de nuevo.", 0xC62828);
    } else if (n == 0) {                       /* Ninguna red */
        msg_set(s_list_msg, "No se encontraron redes de 2.4 GHz", th->muted);
    } else {                                   /* Hay redes */
        lv_label_set_text_fmt(s_list_msg, "%u redes. Toca una para conectarte.", n); /* Cuántas */
        lv_obj_set_style_text_color(s_list_msg, lv_color_hex(th->text), 0); /* Color normal */
        for (uint16_t i = 0; i < n; i++) {     /* Una fila por red */
            row_add(i);
        }
    }
    lvgl_port_unlock();                        /* Suelta el candado */
}

static void cb_connected(const char *ssid, const char *ip) /* Ya hay internet */
{
    (void)ssid;                                /* El nombre ya lo tenemos */
    if (!lvgl_port_lock(0)) return;            /* Toma el candado */
    ui_home_refresh();                         /* Actualiza el inicio */
    if (lv_screen_active() == lv_obj_get_screen(s_pass_msg)) { /* Si estamos en la pantalla de contraseña */
        pass_set_busy(false);                  /* Libera la pantalla */
        lv_label_set_text_fmt(s_pass_msg, "Conectado!  IP: %s", ip); /* Mensaje de éxito */
        lv_obj_set_style_text_color(s_pass_msg, lv_color_hex(0x2E9E5B), 0); /* En verde */
        lv_timer_t *t = lv_timer_create(go_home_cb, 1500, NULL); /* En 1.5 s... */
        lv_timer_set_repeat_count(t, 1);       /* ...una sola vez: regresa al inicio */
    }
    lvgl_port_unlock();                        /* Suelta el candado */
}

static void cb_failed(wifi_fail_reason_t r)    /* No se pudo conectar */
{
    if (!lvgl_port_lock(0)) return;            /* Toma el candado */
    pass_set_busy(false);                      /* Libera la pantalla para reintentar */
    const char *txt = r == WIFI_FAIL_BAD_PASSWORD ? "Contrasena incorrecta. Intenta de nuevo." :
                      r == WIFI_FAIL_NOT_FOUND    ? "No se encontro la red. Acercate al modem." :
                                                    "No se pudo conectar. Intenta de nuevo."; /* Mensaje según el motivo */
    msg_set(s_pass_msg, txt, 0xC62828);        /* En rojo */
    ui_home_refresh();                         /* Actualiza el inicio */
    lvgl_port_unlock();                        /* Suelta el candado */
}

static void cb_lost(void)                      /* Se cayó la conexión */
{
    if (!lvgl_port_lock(0)) return;            /* Toma el candado */
    ui_home_refresh();                         /* El inicio muestra "sin conexión" */
    lvgl_port_unlock();                        /* Suelta el candado */
}

const wifi_manager_callbacks_t *ui_wifi_callbacks(void) /* Entrega los callbacks al módulo de WiFi */
{
    static const wifi_manager_callbacks_t cbs = { /* Tabla de funciones */
        .on_scan_done = cb_scan_done,
        .on_connected = cb_connected,
        .on_connect_failed = cb_failed,
        .on_connection_lost = cb_lost,
    };
    return &cbs;                               /* La regresa */
}
