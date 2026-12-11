/*
 * settings.c
 * Lógica de los ajustes: guardado en NVS, brillo, sonido, fuentes y temas.
 *
 * Brillo: esta placa solo puede encender o apagar la luz de fondo (no tiene PWM).
 *         Por eso el brillo se simula con una capa negra semitransparente
 *         encima de todo (lv_layer_top). 100% = sin capa.
 * Sonido: la placa no trae bocina. El sonido de toque sale por un buzzer
 *         PASIVO conectado al GPIO6 (conector "Sensor AD") y a GND.
 */

#include "settings.h"                          /* Interfaz pública de este módulo */

#include "nvs_flash.h"                         /* Inicializar la partición NVS */
#include "nvs.h"                               /* Leer y escribir valores en NVS */
#include "driver/ledc.h"                       /* PWM (LEDC) para generar el tono del buzzer */
#include "esp_timer.h"                         /* Temporizador para cortar el beep */
#include "esp_log.h"                           /* Mensajes al monitor */
#include "board_display.h"                     /* BOARD_BUZZER_GPIO */
#include "fonts.h"                             /* Fuentes Arial y Times New Roman */

static const char *TAG = "settings";           /* Etiqueta de los mensajes */

#define NVS_NAMESPACE   "ajustes"              /* "Carpeta" de la NVS donde guardamos */
#define BEEP_FREQ_HZ    2700                   /* Frecuencia del beep (típica de buzzers pasivos) */
#define BEEP_MS         35                     /* Duración del beep en milisegundos */
#define LEDC_MODE       LEDC_LOW_SPEED_MODE    /* Modo del PWM */
#define LEDC_TIMER      LEDC_TIMER_0           /* Timer del PWM que usamos */
#define LEDC_CHANNEL    LEDC_CHANNEL_0         /* Canal del PWM que usamos */
#define LEDC_RES        LEDC_TIMER_10_BIT      /* Resolución: 10 bits (0 a 1023) */

/* ------------------------------------------------------------------ */
/*  Temas de color (el primero, rosa, es el de fábrica)               */
/* ------------------------------------------------------------------ */
static const ui_theme_t s_themes[THEME_COUNT] = {
    /*  nombre        fondo     acento    suave     texto     secundario */
    { "Rosa",       0xF8C8DC, 0xD6336C, 0xFCE4EC, 0x4A2335, 0x9C6B80 },
    { "Lila",       0xE1D5F5, 0x7E57C2, 0xF3EDFB, 0x35264F, 0x7D6E99 },
    { "Azul",       0xCFE6FA, 0x1E88E5, 0xEAF4FD, 0x1D3550, 0x6B86A3 },
    { "Menta",      0xCDEFE3, 0x26A69A, 0xE8F8F2, 0x1F4038, 0x6A9488 },
    { "Durazno",    0xFFDCC8, 0xF4511E, 0xFFF0E7, 0x4E2A1C, 0x9E7462 },
    { "Amarillo",   0xFFF1B8, 0xF9A825, 0xFFF9DD, 0x4A3B10, 0x8F7F4A },
    { "Gris",       0xE6E6EA, 0x546E7A, 0xF5F5F7, 0x2B2F33, 0x7A8088 },
    { "Noche",      0x1E1E2A, 0xEC407A, 0x2D2D3D, 0xF1F1F5, 0x9A9AB0 },
    { "Marino",     0x235284, 0x3271a5, 0x3982b8, 0x4194cb, 0x46a2da }, //MI FUENTE
};

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static settings_t s_cfg = {                    /* Valores de fábrica */
    .brightness = 100,                         /* Brillo al 100% */
    .sound_on = true,                          /* Sonido activado */
    .volume = 60,                              /* Volumen al 60% */
    .font_style = FONT_STYLE_MODERN,           /* Letra moderna */
    .theme = 0,                                /* Tema rosa */
};
static lv_obj_t *s_dim_layer;                  /* Capa negra que simula el brillo */
static esp_timer_handle_t s_beep_timer;        /* Temporizador que apaga el beep */
static bool s_buzzer_ready = false;            /* true si el PWM se configuró bien */

/* ------------------------------------------------------------------ */
/*  NVS                                                               */
/* ------------------------------------------------------------------ */
static void nvs_save_u8(const char *key, uint8_t value) /* Guarda un byte en la NVS */
{
    nvs_handle_t h;                            /* Manejador de la NVS abierta */
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) { /* Abre para escritura */
        ESP_LOGW(TAG, "No se pudo abrir la NVS");  /* Avisa si falla */
        return;                                /* Y no guarda */
    }
    nvs_set_u8(h, key, value);                 /* Escribe el valor */
    nvs_commit(h);                             /* Confirma la escritura en flash */
    nvs_close(h);                              /* Cierra */
}

static void nvs_load(void)                     /* Lee todos los ajustes guardados */
{
    nvs_handle_t h;                            /* Manejador de la NVS */
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) { /* La primera vez no existe: */
        ESP_LOGI(TAG, "Sin ajustes guardados, usando valores de fabrica"); /* se usan los de fábrica */
        return;                                /* Salimos */
    }
    uint8_t v;                                 /* Variable temporal */
    if (nvs_get_u8(h, "brillo", &v) == ESP_OK)  s_cfg.brightness = v;     /* Brillo */
    if (nvs_get_u8(h, "sonido", &v) == ESP_OK)  s_cfg.sound_on = (v != 0);/* Sonido sí/no */
    if (nvs_get_u8(h, "volumen", &v) == ESP_OK) s_cfg.volume = v;         /* Volumen */
    if (nvs_get_u8(h, "letra", &v) == ESP_OK)   s_cfg.font_style = v;     /* Tipo de letra */
    if (nvs_get_u8(h, "color", &v) == ESP_OK)   s_cfg.theme = v;          /* Tema de color */
    if (nvs_get_u8(h, "reloj", &v) == ESP_OK)   s_cfg.clock_style = v;    /* Estilo del reloj */
    nvs_close(h);                              /* Cierra */

    if (s_cfg.brightness < 10 || s_cfg.brightness > 100) s_cfg.brightness = 100; /* Valida rangos */
    if (s_cfg.volume > 100) s_cfg.volume = 60;                                   /* por si hay basura */
    if (s_cfg.font_style >= FONT_STYLE_COUNT) s_cfg.font_style = FONT_STYLE_MODERN;
    if (s_cfg.clock_style >= CLOCK_STYLE_COUNT) s_cfg.clock_style = CLOCK_STYLE_FORMAL; /* Valor raro: Formal */
    if (s_cfg.theme >= THEME_COUNT) s_cfg.theme = 0;
}

/* ------------------------------------------------------------------ */
/*  Buzzer                                                            */
/* ------------------------------------------------------------------ */
static void beep_stop_cb(void *arg)            /* Se ejecuta al terminar el beep */
{
    (void)arg;                                 /* No usamos el argumento */
    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, 0); /* Ciclo de trabajo 0 = silencio */
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL); /* Aplica el cambio */
}

static void buzzer_init(void)                  /* Configura el PWM del buzzer */
{
    const ledc_timer_config_t timer = {        /* Timer que define la frecuencia del tono */
        .speed_mode = LEDC_MODE,               /* Modo de baja velocidad */
        .duty_resolution = LEDC_RES,           /* 10 bits */
        .timer_num = LEDC_TIMER,               /* Timer 0 */
        .freq_hz = BEEP_FREQ_HZ,               /* 2.7 kHz */
        .clk_cfg = LEDC_AUTO_CLK,              /* Reloj automático */
    };
    const ledc_channel_config_t ch = {         /* Canal que saca el PWM por el pin */
        .gpio_num = BOARD_BUZZER_GPIO,         /* GPIO6 */
        .speed_mode = LEDC_MODE,               /* Mismo modo */
        .channel = LEDC_CHANNEL,               /* Canal 0 */
        .timer_sel = LEDC_TIMER,               /* Usa el timer 0 */
        .duty = 0,                             /* Empieza en silencio */
        .hpoint = 0,                           /* Sin desfase */
    };
    const esp_timer_create_args_t targs = {    /* Temporizador para cortar el beep */
        .callback = beep_stop_cb,              /* Función que se llama al vencer */
        .name = "beep",                        /* Nombre (para depurar) */
    };
    if (ledc_timer_config(&timer) == ESP_OK &&          /* Configura el timer... */
        ledc_channel_config(&ch) == ESP_OK &&           /* ...el canal... */
        esp_timer_create(&targs, &s_beep_timer) == ESP_OK) { /* ...y el temporizador */
        s_buzzer_ready = true;                 /* Todo bien: el buzzer está listo */
    } else {
        ESP_LOGW(TAG, "No se pudo iniciar el buzzer"); /* Si algo falla, solo no habrá sonido */
    }
}

void settings_beep(void)                       /* Beep corto al tocar */
{
    if (!s_buzzer_ready || !s_cfg.sound_on || s_cfg.volume == 0) { /* Sin buzzer, sonido apagado o volumen 0 */
        return;                                /* No suena */
    }
    const uint32_t max_duty = 512;             /* 50% de 1024: el máximo volumen de un buzzer pasivo */
    const uint32_t duty = (max_duty * s_cfg.volume) / 100; /* Volumen = qué tan ancho es el pulso */
    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty); /* Ajusta el ciclo de trabajo */
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL); /* Empieza a sonar */
    esp_timer_stop(s_beep_timer);              /* Reinicia el temporizador si ya estaba corriendo */
    esp_timer_start_once(s_beep_timer, BEEP_MS * 1000); /* Apaga el sonido en 35 ms */
}

/* ------------------------------------------------------------------ */
/*  Brillo                                                            */
/* ------------------------------------------------------------------ */
void settings_apply_brightness(void)           /* Aplica el brillo con la capa negra */
{
    if (s_dim_layer == NULL) {                 /* La primera vez se crea la capa */
        s_dim_layer = lv_obj_create(lv_layer_top()); /* En la capa superior: queda encima de todas las pantallas */
        lv_obj_remove_style_all(s_dim_layer);  /* Sin bordes ni estilos por defecto */
        lv_obj_set_size(s_dim_layer, LV_PCT(100), LV_PCT(100)); /* Cubre toda la pantalla */
        lv_obj_set_style_bg_color(s_dim_layer, lv_color_black(), 0); /* Color negro */
        lv_obj_remove_flag(s_dim_layer, LV_OBJ_FLAG_CLICKABLE); /* No bloquea los toques */
    }
    if (s_cfg.brightness >= 100) {             /* Brillo máximo: */
        lv_obj_add_flag(s_dim_layer, LV_OBJ_FLAG_HIDDEN); /* se oculta la capa (no gasta tiempo) */
    } else {
        const lv_opa_t opa = (lv_opa_t)((100 - s_cfg.brightness) * 23 / 10); /* 10% de brillo = opacidad 207 */
        lv_obj_set_style_bg_opa(s_dim_layer, opa, 0); /* Qué tan oscura es la capa */
        lv_obj_remove_flag(s_dim_layer, LV_OBJ_FLAG_HIDDEN); /* La muestra */
    }
}

/* ------------------------------------------------------------------ */
/*  API pública                                                       */
/* ------------------------------------------------------------------ */
esp_err_t settings_init(void)
{
    esp_err_t err = nvs_flash_init();          /* Inicializa la NVS */
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) { /* Si está llena o vieja... */
        nvs_flash_erase();                     /* ...se borra */
        err = nvs_flash_init();                /* ...y se inicializa de nuevo */
    }
    if (err != ESP_OK) {                       /* Si aun así falla */
        return err;                            /* se regresa el error */
    }
    nvs_load();                                /* Lee los ajustes guardados */
    buzzer_init();                             /* Prepara el buzzer */
    ESP_LOGI(TAG, "Brillo %u%%, sonido %s, letra %u, tema %s", s_cfg.brightness,
             s_cfg.sound_on ? "si" : "no", s_cfg.font_style, s_themes[s_cfg.theme].name); /* Resumen */
    return ESP_OK;                             /* Listo */
}

const settings_t *settings_get(void) { return &s_cfg; } /* Regresa los ajustes actuales */

void settings_set_brightness(uint8_t percent, bool save) /* Cambia el brillo */
{
    s_cfg.brightness = percent < 10 ? 10 : (percent > 100 ? 100 : percent); /* Limita entre 10 y 100 */
    settings_apply_brightness();               /* Lo aplica de inmediato */
    if (save) {                                /* Solo al soltar el slider... */
        nvs_save_u8("brillo", s_cfg.brightness); /* ...se guarda (la flash se desgasta con muchas escrituras) */
    }
}

void settings_set_sound(bool on)               /* Activa o desactiva el sonido */
{
    s_cfg.sound_on = on;                       /* Cambia el valor */
    nvs_save_u8("sonido", on ? 1 : 0);         /* Lo guarda */
}

void settings_set_volume(uint8_t percent, bool save) /* Cambia el volumen */
{
    s_cfg.volume = percent > 100 ? 100 : percent; /* Limita a 100 */
    if (save) {                                /* Solo al soltar el slider... */
        nvs_save_u8("volumen", s_cfg.volume);  /* ...se guarda */
    }
}

void settings_set_font_style(font_style_t style) /* Cambia el tipo de letra */
{
    if (style >= FONT_STYLE_COUNT) return;     /* Ignora valores inválidos */
    s_cfg.font_style = (uint8_t)style;         /* Cambia el valor */
    nvs_save_u8("letra", s_cfg.font_style);    /* Lo guarda */
}

void settings_set_theme(uint8_t index)         /* Cambia el color de fondo */
{
    if (index >= THEME_COUNT) return;          /* Ignora valores inválidos */
    s_cfg.theme = index;                       /* Cambia el valor */
    nvs_save_u8("color", s_cfg.theme);         /* Lo guarda */
}

const ui_theme_t *settings_theme(void) { return &s_themes[s_cfg.theme]; }   /* Tema actual */
const ui_theme_t *settings_theme_at(uint8_t i) { return &s_themes[i % THEME_COUNT]; } /* Tema por índice */

/* Fuentes: cada estilo define 4 tamaños. Los iconos siempre usan Montserrat
   (la fuente Unscii no tiene símbolos), eso lo maneja cada pantalla. */
const lv_font_t *settings_font_small(void)
{
    switch (s_cfg.font_style) {                /* Según el estilo elegido */
        //*********************** ESPACIO PARA COLOCAR NUEVAS FUENTES *****************************/
    case FONT_STYLE_ARIAL: return &arial_16;              /* Arial */
    case FONT_STYLE_TIMES: return &times_16;              /* Times New Roman */
    case FONT_STYLE_LARGE: return &lv_font_montserrat_20; /* Grande */
    case FONT_STYLE_RETRO: return &lv_font_unscii_16;     /* Retro */
    default:               return &lv_font_montserrat_16; /* Moderna */
    }
}

const lv_font_t *settings_font_body(void)
{
    switch (s_cfg.font_style) {
    case FONT_STYLE_ARIAL: return &arial_20;
    case FONT_STYLE_TIMES: return &times_20;
    case FONT_STYLE_LARGE: return &lv_font_montserrat_24;
    case FONT_STYLE_RETRO: return &lv_font_unscii_16;
    default:               return &lv_font_montserrat_20;
    }
}

const lv_font_t *settings_font_title(void)
{
    switch (s_cfg.font_style) {
    case FONT_STYLE_LARGE: return &lv_font_montserrat_28;
    case FONT_STYLE_ARIAL: return &arial_24;
    case FONT_STYLE_TIMES: return &times_24;
    case FONT_STYLE_RETRO: return &lv_font_unscii_16;
    default:               return &lv_font_montserrat_24;
    }
}

const lv_font_t *settings_font_big(void)
{
    switch (s_cfg.font_style) {                /* Fuente del saludo grande del inicio */
    case FONT_STYLE_RETRO: return &lv_font_unscii_16;     /* (se amplía 3x en ui.c) */
    case FONT_STYLE_ARIAL: return &arial_48;
    case FONT_STYLE_TIMES: return &times_48;
    default:               return &lv_font_montserrat_48;
    }
}

const char *settings_font_style_name(font_style_t style)
{
    static const char *names[FONT_STYLE_COUNT] = { "Moderna", "Grande", "Retro", "Clásica", "Formal" }; /* Nombres visibles */
    return style < FONT_STYLE_COUNT ? names[style] : "?"; /* Regresa el nombre */
}

void settings_set_clock_style(clock_style_t style) /* Cambia el estilo del reloj */
{
    if (style >= CLOCK_STYLE_COUNT) return;    /* Ignora valores inválidos */
    s_cfg.clock_style = (uint8_t)style;        /* Cambia el valor */
    nvs_save_u8("reloj", s_cfg.clock_style);   /* Lo guarda */
}

const char *settings_clock_style_name(clock_style_t style)
{
    static const char *names[CLOCK_STYLE_COUNT] = { "Formal", "Profesional", "Rosita", "Gato", "Perrito", "Muy pro" };
    return (style < CLOCK_STYLE_COUNT) ? names[style] : "?";
}
