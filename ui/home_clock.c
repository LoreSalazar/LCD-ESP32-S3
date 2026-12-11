/*
 * home_clock.c
 * Reloj del inicio con 6 estilos.
 *
 * Todos los estilos se arman con las mismas capas (de atrás hacia adelante):
 *   adornos de atrás -> orejas del gato o del perrito
 *   bisel            -> aro exterior con degradado (y sombra)
 *   esfera           -> círculo interior con degradado
 *   escala           -> lv_scale redondo: rayitas de minutos e índices de hora (o números)
 *   adornos          -> cara del gato/perrito, subesferas del "Muy pro", corazón, textos...
 *   agujas           -> lv_line: hora, minuto y segundero (con cola)
 *   tapa             -> círculos al centro
 *
 * Lo que cambia entre estilos está en la tabla STYLES[] (colores, tamaños, adornos).
 *
 * IMPORTANTE: la escala no lleva márgenes ni borde, porque LVGL calcula el centro de las
 * agujas con el tamaño completo del objeto (con márgenes quedarían chuecas).
 */

#include "home_clock.h"                        /* Interfaz pública */
#include "settings.h"                          /* Estilo elegido y color del tema */
#include "clock.h"                             /* Hora por internet */
#include "fonts.h"                             /* Fuentes Inter e iconos */
#include <stdio.h>                             /* snprintf */

/* ------------------------------------------------------------------ */
/*  Iconos (FontAwesome)                                              */
/* ------------------------------------------------------------------ */
#define ICO_HEART "\xEF\x80\x84"               /* U+F004 corazón */
#define ICO_PAW   "\xEF\x86\xB0"               /* U+F1B0 huella */
#define ICO_BONE  "\xEF\x97\x97"               /* U+F5D7 hueso */
#define ICO_CAT   "\xEF\x9A\xBE"               /* U+F6BE gato */
#define ICO_DOG   "\xEF\x9B\x93"               /* U+F6D3 perro */

/* ------------------------------------------------------------------ */
/*  Tabla de estilos                                                  */
/* ------------------------------------------------------------------ */
typedef enum { DECO_NONE, DECO_SWISS, DECO_PINK, DECO_CAT, DECO_DOG, DECO_CHRONO } deco_t;

typedef struct {
    int32_t  size_pct;                         /* Tamaño del reloj (% del espacio; menos si lleva orejas) */
    uint32_t bezel_top, bezel_bot;             /* Bisel: degradado */
    int32_t  bezel_w;                          /* Grosor del bisel (px) */
    uint32_t dial_top, dial_bot;               /* Esfera: degradado */
    uint32_t tick;                             /* Rayitas de minutos */
    uint32_t index;                            /* Índices de hora */
    int32_t  index_len, index_w;               /* Largo y grosor de los índices (0 = sin índices) */
    uint32_t hand;                             /* Agujas de hora y minuto */
    uint32_t groove;                           /* Ranura de las agujas */
    bool     grooved;                          /* ¿Agujas con ranura? */
    uint32_t sec;                              /* Segundero */
    uint32_t cap;                              /* Tapa central */
    uint32_t text, muted;                      /* Textos sobre la esfera */
    bool     date_win;                         /* ¿Ventana de fecha? */
    uint32_t date_bg, date_fg;                 /* Colores de la ventana de fecha */
    const char *brand;                         /* Texto en la esfera (NULL = ninguno) */
    deco_t   deco;                             /* Adornos especiales */
    bool     flat;                             /* true = colores lisos (sin degradados) */
    /* Digital */
    uint32_t dig_top, dig_bot, dig_border;     /* Fondo y borde de la tarjeta */
    uint32_t dig_time, dig_sec, dig_text;      /* Hora, segundos y fecha */
    const char *dig_icon;                      /* Icono de la tarjeta (NULL = ninguno) */
    const char *dig_title;                     /* Encabezado de la tarjeta */
} clock_style_def_t;

static const clock_style_def_t STYLES[CLOCK_STYLE_COUNT] = {
    [CLOCK_STYLE_FORMAL] = {                   /* El de antes: bisel plateado y esfera negra */
        .size_pct = 100, .bezel_top = 0xF4F5F7, .bezel_bot = 0x8E959F, .bezel_w = 10,
        .dial_top = 0x000000, .dial_bot = 0x000000,
        .tick = 0x7C8594, .index = 0xF2F4F7, .index_len = 20, .index_w = 4,
        .hand = 0xF2F4F7, .groove = 0x1A1F28, .grooved = true, .sec = 0, /* 0 = color del tema */
        .cap = 0, .text = 0xC9CED6, .muted = 0x8A93A3,
        .date_win = true, .date_bg = 0xF3F1EC, .date_fg = 0x14181F, .brand = "LORENA", .deco = DECO_NONE,
        .dig_top = 0x232A36, .dig_bot = 0x0B0E14, .dig_border = 0x8E959F,
        .dig_time = 0xF2F4F7, .dig_sec = 0, .dig_text = 0xC9CED6, .dig_icon = NULL, .dig_title = "HORA DEL CENTRO",
    },
    [CLOCK_STYLE_PROFESIONAL] = {              /* Estilo reloj de estación suiza: blanco, barras negras, segundero rojo */
        .size_pct = 100, .bezel_top = 0xE9EBEE, .bezel_bot = 0xA3A9B1, .bezel_w = 8,
        .dial_top = 0xFFFFFF, .dial_bot = 0xF0F1F3,
        .tick = 0x111111, .index = 0x111111, .index_len = 34, .index_w = 9,
        .hand = 0x111111, .groove = 0, .grooved = false, .sec = 0xD9001B,
        .cap = 0x111111, .text = 0x4A4F57, .muted = 0x8A8F97,
        .date_win = false, .brand = "LORENA", .flat = true, .deco = DECO_SWISS,
        .dig_top = 0xFFFFFF, .dig_bot = 0xEDEFF2, .dig_border = 0xA3A9B1,
        .dig_time = 0x111111, .dig_sec = 0xD9001B, .dig_text = 0x4A4F57, .dig_icon = NULL, .dig_title = "HORA DEL CENTRO",
    },
    [CLOCK_STYLE_ROSITA] = {                   /* Oro rosa y esfera rosa pastel con números */
        .size_pct = 100, .bezel_top = 0xF9DCD2, .bezel_bot = 0xC98C7E, .bezel_w = 12,
        .dial_top = 0xFFEFF5, .dial_bot = 0xFFC9DD,
        .tick = 0xF29BBF, .index = 0xE0569A, .index_len = 8, .index_w = 3,
        .hand = 0xB03A6E, .groove = 0, .grooved = false, .sec = 0xFF4F9A,
        .cap = 0xFF4F9A, .text = 0xD63384, .muted = 0xC0749A,
        .date_win = false, .brand = "Lorena", .flat = true, .deco = DECO_PINK,
        .dig_top = 0xFFEFF5, .dig_bot = 0xFFC9DD, .dig_border = 0xE7A1B5,
        .dig_time = 0xB03A6E, .dig_sec = 0xFF4F9A, .dig_text = 0xC0749A, .dig_icon = ICO_HEART, .dig_title = "HORA DEL CENTRO",
    },
    [CLOCK_STYLE_GATO] = {                     /* Carita de gato negro con ojos verdes */
        .size_pct = 80, .bezel_top = 0x3B3B42, .bezel_bot = 0x1E1E22, .bezel_w = 14,
        .dial_top = 0x4A4A52, .dial_bot = 0x2C2C32,
        .tick = 0x6E6E78, .index = 0xD9D9DE, .index_len = 10, .index_w = 4,
        .hand = 0xF2F2F4, .groove = 0, .grooved = false, .sec = 0xFF8FB1,
        .cap = 0xFF8FB1, .text = 0xD9D9DE, .muted = 0x9A9AA3,
        .date_win = false, .brand = "MIAU", .flat = true, .deco = DECO_CAT,
        .dig_top = 0x3B3B42, .dig_bot = 0x1E1E22, .dig_border = 0x6E6E78,
        .dig_time = 0xF2F2F4, .dig_sec = 0xC8E05A, .dig_text = 0xD9D9DE, .dig_icon = ICO_CAT, .dig_title = "HORA DEL CENTRO",
    },
    [CLOCK_STYLE_PERRITO] = {                  /* Carita de perrito café con huellitas */
        .size_pct = 78, .bezel_top = 0xA86B35, .bezel_bot = 0x6E4220, .bezel_w = 14,
        .dial_top = 0xFBEBD2, .dial_bot = 0xEFD3A8,
        .tick = 0xD2B48C, .index = 0x8B5A2B, .index_len = 0, .index_w = 0, /* Las horas son huellitas */
        .hand = 0x5A3415, .groove = 0, .grooved = false, .sec = 0xE5484D,
        .cap = 0x5A3415, .text = 0x8B5A2B, .muted = 0xA98058,
        .date_win = false, .brand = "GUAU", .flat = true, .deco = DECO_DOG,
        .dig_top = 0xFBEBD2, .dig_bot = 0xEFD3A8, .dig_border = 0xA86B35,
        .dig_time = 0x5A3415, .dig_sec = 0xE5484D, .dig_text = 0x8B5A2B, .dig_icon = ICO_DOG, .dig_title = "HORA DEL CENTRO",
    },
    [CLOCK_STYLE_MUY_PRO] = {                  /* Cronógrafo: bisel con números, subesferas y naranja */
        .size_pct = 100, .bezel_top = 0x4A4F57, .bezel_bot = 0x16181C, .bezel_w = 40,
        .dial_top = 0x15171B, .dial_bot = 0x050607,
        .tick = 0x5C626C, .index = 0xF2F4F7, .index_len = 16, .index_w = 6,
        .hand = 0xE6EEE0, .groove = 0x1A1D22, .grooved = true, .sec = 0xFF6A13,
        .cap = 0xFF6A13, .text = 0xE6E8EC, .muted = 0x8A909A,
        .date_win = true, .date_bg = 0x1E2126, .date_fg = 0xF2F4F7, .brand = "LORENA", .flat = true, .deco = DECO_CHRONO,
        .dig_top = 0x15171B, .dig_bot = 0x050607, .dig_border = 0xFF6A13,
        .dig_time = 0xF2F4F7, .dig_sec = 0xFF6A13, .dig_text = 0x8A909A, .dig_icon = NULL, .dig_title = "HORA DEL CENTRO",
    },
};

static const char *DIAS[7]  = { "DOMINGO", "LUNES", "MARTES", "MIÉRCOLES", "JUEVES", "VIERNES", "SÁBADO" };
static const char *DIAS3[7] = { "DOM", "LUN", "MAR", "MIÉ", "JUE", "VIE", "SÁB" };
static const char *MESES[12] = { "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio",
                                 "agosto", "septiembre", "octubre", "noviembre", "diciembre" };
static const char *MES3[12] = { "ENE", "FEB", "MAR", "ABR", "MAY", "JUN",
                                "JUL", "AGO", "SEP", "OCT", "NOV", "DIC" };
static const char *NUMS[] = { "", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "", NULL }; /* Rosita: el 12 es un corazón */
static const char *BEZEL_NUMS[] = { "60", "5", "10", "15", "20", "25", "30", "35", "40", "45", "50", "55", "", NULL };

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static const clock_style_def_t *S;             /* Estilo actual */
static lv_obj_t *s_box;                        /* Contenedor actual del reloj */
static int32_t s_box_w, s_box_h;               /* Tamaño del contenedor */
static lv_obj_t *s_analog, *s_digital;         /* Los dos relojes */
static lv_obj_t *s_scale;                      /* Escala principal (las agujas viven aquí) */
static int32_t s_r;                            /* Radio de la escala */
static lv_obj_t *s_h, *s_h_groove, *s_h_tail;  /* Aguja de horas */
static lv_obj_t *s_m, *s_m_groove, *s_m_tail;  /* Aguja de minutos */
static lv_obj_t *s_s, *s_s_tail;               /* Segundero */
static lv_obj_t *s_sec_disc;                   /* Disco del segundero suizo */
static lv_obj_t *s_date_win;                   /* Ventana de fecha */
static lv_obj_t *s_pupil[2];                   /* Pupilas del gato (siguen al segundero) */
static int32_t s_pupil_x[2], s_pupil_y;        /* Posición base de las pupilas */
static lv_obj_t *s_sub_sec, *s_sub_sec_hand;   /* Subesfera de segundos (Muy pro) */
static lv_obj_t *s_sub_24, *s_sub_24_hand;     /* Subesfera de 24 horas (Muy pro) */
static int32_t s_sub_r;                        /* Radio de las subesferas */
static lv_obj_t *s_dig_time, *s_dig_sec, *s_dig_date; /* Digital */
static lv_obj_t *s_side_day, *s_side_date, *s_side_year; /* Bloque de fecha */
static lv_timer_t *s_timer;                    /* Actualiza cada segundo */
static bool s_show_digital = false;            /* Se recuerda al reconstruir la pantalla */
static lv_point_precise_t s_whisk[6][2];       /* Bigotes del gato (lv_line guarda el puntero) */

/* ------------------------------------------------------------------ */
/*  Ayudas                                                            */
/* ------------------------------------------------------------------ */
static uint32_t accent(void) { return settings_theme()->accent; } /* Color del tema */
static uint32_t col(uint32_t c) { return c ? c : accent(); }      /* 0 = usar el color del tema */

static lv_obj_t *blob(lv_obj_t *parent, int32_t w, int32_t h, uint32_t top, uint32_t bottom) /* Óvalo */
{
    if (S->flat) {                             /* Estilos lisos: un solo color (el tono de en medio) */
        top = lv_color_to_u32(lv_color_mix(lv_color_hex(top), lv_color_hex(bottom), LV_OPA_50)) & 0xFFFFFF;
        bottom = top;
    }
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, w, h);
    lv_obj_center(c);
    lv_obj_set_clickable(c, false);            /* El toque lo recibe el contenedor */
    lv_obj_set_scrollable(c, false);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(c, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(c, LV_GRAD_DIR_VER, 0);
    return c;
}

static lv_obj_t *circle(lv_obj_t *parent, int32_t d, uint32_t top, uint32_t bottom)
{
    return blob(parent, d, d, top, bottom);
}

static lv_obj_t *hand(lv_obj_t *scale, int32_t width, uint32_t color) /* Una aguja (línea) */
{
    lv_obj_t *l = lv_line_create(scale);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    return l;
}

static void set_hand(lv_obj_t *line, int32_t pct, int32_t value) /* Largo en % del radio y posición 0..59 */
{
    if (line) lv_scale_set_line_needle_value(s_scale, line, s_r * pct / 100, value % 60);
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int32_t spacing)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, "");
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_letter_space(l, spacing, 0);
    return l;
}

static void polar(int32_t angle_deg, int32_t radius, int32_t *x, int32_t *y) /* 0° = las 12, sentido horario */
{
    *x = (lv_trigo_sin(angle_deg) * radius) >> LV_TRIGO_SHIFT;
    *y = -((lv_trigo_cos(angle_deg) * radius) >> LV_TRIGO_SHIFT);
}

static lv_obj_t *mini_scale(lv_obj_t *parent, int32_t d, int32_t max, int32_t majors) /* Subesfera */
{
    lv_obj_t *ring = circle(parent, d, 0x1E2126, 0x0C0E11);
    lv_obj_set_style_border_width(ring, 2, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(0x3A3F47), 0);
    lv_obj_t *sc = lv_scale_create(ring);
    lv_obj_remove_style_all(sc);
    lv_obj_set_size(sc, d - 8, d - 8);
    lv_obj_center(sc);
    lv_obj_set_clickable(sc, false);
    lv_scale_set_mode(sc, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(sc, 0, max);
    lv_scale_set_angle_range(sc, 360);
    lv_scale_set_rotation(sc, 270);
    lv_scale_set_total_tick_count(sc, majors * 4 + 1);
    lv_scale_set_major_tick_every(sc, 4);
    lv_scale_set_label_show(sc, false);
    lv_obj_set_style_length(sc, 3, LV_PART_ITEMS);
    lv_obj_set_style_line_width(sc, 1, LV_PART_ITEMS);
    lv_obj_set_style_line_color(sc, lv_color_hex(0x5C626C), LV_PART_ITEMS);
    lv_obj_set_style_length(sc, 7, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(sc, 2, LV_PART_INDICATOR);
    lv_obj_set_style_line_color(sc, lv_color_hex(0xC9CED6), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(sc, 0, LV_PART_MAIN);
    return sc;
}

/* ------------------------------------------------------------------ */
/*  Actualización (cada segundo)                                      */
/* ------------------------------------------------------------------ */
static void update(lv_timer_t *t)
{
    (void)t;
    struct tm tm = { .tm_hour = 10, .tm_min = 10, .tm_sec = 30, .tm_mday = 1 }; /* Sin hora: 10:10 de adorno */
    const bool ok = clock_is_valid();
    if (ok) clock_local(clock_now(), &tm);

    /* Agujas: la escala va de 0 a 60. La hora avanza poco a poco con los minutos. */
    const int32_t hv = (tm.tm_hour % 12) * 5 + tm.tm_min / 12;
    set_hand(s_h, 52, hv);        set_hand(s_h_groove, 44, hv);        set_hand(s_h_tail, 12, hv + 30);
    set_hand(s_m, 80, tm.tm_min); set_hand(s_m_groove, 72, tm.tm_min); set_hand(s_m_tail, 12, tm.tm_min + 30);
    set_hand(s_s, 90, tm.tm_sec); set_hand(s_s_tail, 22, tm.tm_sec + 30);

    if (s_sec_disc) {                          /* Disco rojo del segundero suizo */
        int32_t x, y;
        polar(tm.tm_sec * 6, s_r * 62 / 100, &x, &y);
        lv_obj_align(s_sec_disc, LV_ALIGN_CENTER, x, y);
    }
    if (s_pupil[0]) {                          /* Los ojos del gato siguen al segundero */
        int32_t x, y;
        polar(tm.tm_sec * 6, s_r * 5 / 100, &x, &y);
        for (int i = 0; i < 2; i++) lv_obj_align(s_pupil[i], LV_ALIGN_CENTER, s_pupil_x[i] + x, s_pupil_y + y);
    }
    if (s_sub_sec) {                           /* Subesferas del Muy pro */
        lv_scale_set_line_needle_value(s_sub_sec, s_sub_sec_hand, s_sub_r * 80 / 100, tm.tm_sec);
        lv_scale_set_line_needle_value(s_sub_24, s_sub_24_hand, s_sub_r * 80 / 100, tm.tm_hour);
    }

    if (ok) {
        if (s_date_win) lv_label_set_text_fmt(s_date_win, "%s %d", DIAS3[tm.tm_wday], tm.tm_mday);
        lv_label_set_text_fmt(s_dig_time, "%02d:%02d", tm.tm_hour, tm.tm_min);
        lv_label_set_text_fmt(s_dig_sec, "%02d", tm.tm_sec);
        lv_label_set_text_fmt(s_dig_date, "%s  ·  %d %s %d", DIAS[tm.tm_wday], tm.tm_mday,
                              MES3[tm.tm_mon], tm.tm_year + 1900);
        if (s_side_day) {
            lv_label_set_text(s_side_day, DIAS[tm.tm_wday]);
            lv_label_set_text_fmt(s_side_date, "%d de\n%s", tm.tm_mday, MESES[tm.tm_mon]);
            lv_label_set_text_fmt(s_side_year, "%d", tm.tm_year + 1900);
        }
    } else {
        if (s_date_win) lv_label_set_text(s_date_win, "- -");
        lv_label_set_text(s_dig_time, "--:--");
        lv_label_set_text(s_dig_sec, "");
        lv_label_set_text(s_dig_date, "CONÉCTATE A WIFI PARA LA HORA");
        if (s_side_day) {
            lv_label_set_text(s_side_day, "SIN HORA");
            lv_label_set_text(s_side_date, "Conéctate\na WiFi");
            lv_label_set_text(s_side_year, "");
        }
    }
}

static void show(bool animate)                 /* Muestra el reloj elegido */
{
    lv_obj_t *on = s_show_digital ? s_digital : s_analog;
    lv_obj_t *off = s_show_digital ? s_analog : s_digital;
    lv_obj_set_hidden(off, true);
    lv_obj_set_hidden(on, false);
    if (animate) lv_obj_fade_in(on, 250, 0);   /* Aparece suavemente */
}

static void on_tap(lv_event_t *e) { (void)e; s_show_digital = !s_show_digital; show(true); }

static void on_delete(lv_event_t *e)           /* La pantalla se borró (al cambiar tema, letra o reloj) */
{
    /* La pantalla NUEVA se crea antes de borrar la vieja: solo se limpia si se borra el reloj actual. */
    if (lv_event_get_target_obj(e) != s_box) return;
    if (s_timer) { lv_timer_delete(s_timer); s_timer = NULL; }
    s_box = NULL;
    s_side_day = s_side_date = s_side_year = NULL;
}

/* ------------------------------------------------------------------ */
/*  Adornos de cada estilo                                            */
/* ------------------------------------------------------------------ */
/* Orejas del gato: triángulos de verdad (picudos), dibujados a mano en el evento de dibujo
   del grupo analógico. Como ese evento ocurre ANTES de dibujar a los hijos, quedan detrás del bisel. */
static int32_t s_ear_R;                        /* Radio del bisel (para ubicar las orejas) */

static void tri(lv_layer_t *layer, int32_t cx, int32_t cy, int32_t a1, int32_t r1, int32_t a2, int32_t r2,
                int32_t a3, int32_t r3, uint32_t color) /* Triángulo con 3 puntos en coordenadas polares */
{
    lv_draw_triangle_dsc_t t;
    lv_draw_triangle_dsc_init(&t);
    int32_t x, y;
    polar(a1, r1, &x, &y); t.p[0].x = cx + x; t.p[0].y = cy + y;
    polar(a2, r2, &x, &y); t.p[1].x = cx + x; t.p[1].y = cy + y;
    polar(a3, r3, &x, &y); t.p[2].x = cx + x; t.p[2].y = cy + y;
    t.color = lv_color_hex(color);
    t.opa = LV_OPA_COVER;
    lv_draw_triangle(layer, &t);
}

static void tuft(lv_layer_t *layer, int32_t cx, int32_t cy, int32_t a1, int32_t r1, int32_t a2, int32_t r2)
{                                              /* Un pelito blanco del interior de la oreja */
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    int32_t x, y;
    polar(a1, r1, &x, &y); l.p1.x = cx + x; l.p1.y = cy + y;
    polar(a2, r2, &x, &y); l.p2.x = cx + x; l.p2.y = cy + y;
    l.color = lv_color_hex(0xFFFFFF);
    l.opa = LV_OPA_70;
    l.width = 2;
    l.round_start = l.round_end = 1;
    lv_draw_line(layer, &l);
}

static void ears_cat_draw(lv_event_t *e)       /* Dibuja las dos orejas */
{
    lv_obj_t *obj = lv_event_get_current_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    const int32_t cx = (a.x1 + a.x2) / 2, cy = (a.y1 + a.y2) / 2, R = s_ear_R;
    for (int side = -1; side <= 1; side += 2) { /* -1 = izquierda, 1 = derecha (ángulos desde las 12) */
        const int32_t A = 360 + side * 44;      /* Dirección de la punta (un poco hacia afuera) */
        /* Orilla clara (da volumen), luego la oreja y el interior rosita */
        tri(layer, cx, cy, 360 + side * 14, R * 88 / 100, 360 + side * 72, R * 88 / 100, A, R * 146 / 100, 0x6A6A74);
        tri(layer, cx, cy, 360 + side * 17, R * 90 / 100, 360 + side * 69, R * 90 / 100, A, R * 140 / 100, S->bezel_bot);
        tri(layer, cx, cy, 360 + side * 27, R * 96 / 100, 360 + side * 59, R * 96 / 100, A, R * 126 / 100, 0xFF9FBE);
        /* Pelitos blancos que salen del interior (como gato de verdad) */
        tuft(layer, cx, cy, A, R * 97 / 100, A - 9, R * 112 / 100);  /* Abanico de 3 pelitos */
        tuft(layer, cx, cy, A, R * 97 / 100, A,     R * 116 / 100);
        tuft(layer, cx, cy, A, R * 97 / 100, A + 9, R * 112 / 100);
    }
}

static void ears_cat(lv_obj_t *parent, int32_t d)
{
    s_ear_R = d / 2;
    lv_obj_add_event_cb(parent, ears_cat_draw, LV_EVENT_DRAW_MAIN, NULL);
}

/* Orejas del perrito: largas y caídas, colgando desde arriba del bisel, con interior claro
   y la punta más oscura. Se giran desde su parte de arriba para que "cuelguen". */
static void ears_dog(lv_obj_t *parent, int32_t d)
{
    const int32_t R = d / 2;
    const int32_t cx = s_box_w / 2, cy = s_box_h / 2; /* Centro del reloj dentro del contenedor */
    const int32_t ew = d * 26 / 100, eh = d * 62 / 100; /* Tamaño de cada oreja */
    for (int side = -1; side <= 1; side += 2) {
        int32_t x, y;
        polar(360 + side * 38, R * 92 / 100, &x, &y); /* Donde "nace" la oreja (arriba a los lados) */
        lv_obj_t *ear = blob(parent, ew, eh, 0x5A3415, 0x5A3415);
        lv_obj_set_style_radius(ear, ew / 2, 0);  /* Bien redondeada (forma de gota alargada) */
        lv_obj_set_style_transform_pivot_x(ear, ew / 2, 0);
        lv_obj_set_style_transform_pivot_y(ear, 0, 0);
        lv_obj_set_style_transform_rotation(ear, -side * 330, 0); /* Cuelga 33° hacia afuera */
        lv_obj_set_align(ear, LV_ALIGN_TOP_LEFT);  /* Posición desde la esquina (no desde el centro) */
        lv_obj_set_pos(ear, cx + x - ew / 2, cy + y);
        lv_obj_t *in = blob(ear, ew * 58 / 100, eh * 70 / 100, 0xB98352, 0xB98352); /* Interior claro */
        lv_obj_set_style_radius(in, ew / 3, 0);
        lv_obj_align(in, LV_ALIGN_TOP_MID, 0, eh * 14 / 100);
        lv_obj_t *tip = blob(ear, ew, eh * 26 / 100, 0x3A2010, 0x3A2010); /* Punta oscura */
        lv_obj_set_style_radius(tip, ew / 2, 0);
        lv_obj_align(tip, LV_ALIGN_BOTTOM_MID, 0, 0);
    }
}

static void face_cat(void)                     /* Ojos, nariz y bigotes del gato */
{
    const int32_t r = s_r;
    for (int i = 0; i < 2; i++) {
        const int32_t sx = (i == 0 ? -1 : 1);
        lv_obj_t *eye = blob(s_scale, r * 34 / 100, r * 26 / 100, 0xD8EE6A, 0xA9C83C); /* Ojo verde-amarillo */
        lv_obj_align(eye, LV_ALIGN_CENTER, sx * r * 36 / 100, -r * 26 / 100);
        s_pupil_x[i] = sx * r * 36 / 100;
        s_pupil_y = -r * 26 / 100;
        s_pupil[i] = blob(s_scale, r * 7 / 100, r * 22 / 100, 0x0B0B0D, 0x0B0B0D); /* Pupila */
        lv_obj_t *glint = circle(eye, r * 6 / 100, 0xFFFFFF, 0xFFFFFF); /* Brillito */
        lv_obj_align(glint, LV_ALIGN_TOP_RIGHT, -r * 6 / 100, r * 4 / 100);
    }
    lv_obj_t *nose = blob(s_scale, r * 11 / 100, r * 11 / 100, 0xFF9FBE, 0xFF7FA6); /* Nariz rosa */
    lv_obj_set_style_radius(nose, 3, 0);
    lv_obj_set_style_transform_rotation(nose, 450, 0);
    lv_obj_set_style_transform_pivot_x(nose, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(nose, LV_PCT(50), 0);
    lv_obj_align(nose, LV_ALIGN_CENTER, 0, r * 22 / 100);

    static const int8_t wy[3][2] = { { 22, 12 }, { 28, 28 }, { 34, 44 } }; /* Bigotes: y inicial y final (% de r) */
    for (int i = 0; i < 6; i++) {
        const int side = i < 3 ? -1 : 1, k = i % 3;
        s_whisk[i][0].x = r + side * r * 16 / 100; s_whisk[i][0].y = r + r * wy[k][0] / 100;
        s_whisk[i][1].x = r + side * r * 62 / 100; s_whisk[i][1].y = r + r * wy[k][1] / 100;
        lv_obj_t *w = lv_line_create(s_scale);
        lv_line_set_points(w, s_whisk[i], 2);
        lv_obj_set_style_line_width(w, 2, 0);
        lv_obj_set_style_line_color(w, lv_color_hex(0xD9D9DE), 0);
        lv_obj_set_style_line_opa(w, LV_OPA_70, 0);
        lv_obj_set_style_line_rounded(w, true, 0);
        lv_obj_set_pos(w, 0, 0);
    }
}

static void face_dog(void)                     /* Huellitas en las horas, ojos, nariz y lengua */
{
    const int32_t r = s_r;
    for (int h = 0; h < 12; h++) {             /* Una huellita por hora */
        int32_t x, y;
        polar(h * 30, r * 84 / 100, &x, &y);
        lv_obj_t *p = text(s_scale, h % 3 == 0 ? &reloj_ico_24 : &reloj_ico_24, h % 3 == 0 ? 0x6E4220 : 0xB08356, 0);
        lv_label_set_text(p, h == 0 ? ICO_BONE : ICO_PAW);   /* A las 12, un hueso */
        lv_obj_align(p, LV_ALIGN_CENTER, x, y);
    }
    lv_obj_t *patch = blob(s_scale, r * 34 / 100, r * 30 / 100, 0xC48A52, 0xC48A52); /* Manchita en un ojo */
    lv_obj_align(patch, LV_ALIGN_CENTER, r * 30 / 100, -r * 24 / 100);
    for (int i = -1; i <= 1; i += 2) {         /* Ojos */
        lv_obj_t *eye = circle(s_scale, r * 17 / 100, 0x3A2412, 0x1E120A);
        lv_obj_align(eye, LV_ALIGN_CENTER, i * r * 30 / 100, -r * 24 / 100);
        lv_obj_t *g = circle(eye, r * 6 / 100, 0xFFFFFF, 0xFFFFFF);
        lv_obj_align(g, LV_ALIGN_TOP_RIGHT, -2, 3);
    }
    lv_obj_t *nose = blob(s_scale, r * 24 / 100, r * 16 / 100, 0x2A2A2A, 0x0B0B0B); /* Nariz */
    lv_obj_align(nose, LV_ALIGN_CENTER, 0, r * 24 / 100);
    lv_obj_t *tongue = blob(s_scale, r * 14 / 100, r * 18 / 100, 0xFF8FA3, 0xE5484D); /* Lengüita */
    lv_obj_set_style_radius(tongue, r * 7 / 100, 0);
    lv_obj_align(tongue, LV_ALIGN_CENTER, 0, r * 42 / 100);
}

static void face_pink(void)                    /* Corazón a las 12 */
{
    lv_obj_t *heart = text(s_scale, &reloj_ico_40, 0xFF4F9A, 0);
    lv_label_set_text(heart, ICO_HEART);
    lv_obj_align(heart, LV_ALIGN_TOP_MID, 0, 18);
}

static void face_chrono(lv_obj_t *bezel, int32_t d) /* Bisel con números y dos subesferas */
{
    lv_obj_t *bs = lv_scale_create(bezel);     /* Números del bisel (cada 5 minutos) */
    lv_obj_remove_style_all(bs);
    lv_obj_set_size(bs, d - 6, d - 6);
    lv_obj_center(bs);
    lv_obj_set_clickable(bs, false);
    lv_scale_set_mode(bs, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(bs, 0, 60);
    lv_scale_set_angle_range(bs, 360);
    lv_scale_set_rotation(bs, 270);
    lv_scale_set_total_tick_count(bs, 61);
    lv_scale_set_major_tick_every(bs, 5);
    lv_scale_set_label_show(bs, true);
    lv_scale_set_text_src(bs, BEZEL_NUMS);
    lv_obj_set_style_length(bs, 3, LV_PART_ITEMS);
    lv_obj_set_style_line_color(bs, lv_color_hex(0x8A909A), LV_PART_ITEMS);
    lv_obj_set_style_length(bs, 6, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(bs, 2, LV_PART_INDICATOR);
    lv_obj_set_style_line_color(bs, lv_color_hex(0xF2F4F7), LV_PART_INDICATOR);
    lv_obj_set_style_text_font(bs, &reloj_txt_14, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(bs, lv_color_hex(0xF2F4F7), LV_PART_INDICATOR);
    lv_obj_set_style_pad_radial(bs, 6, LV_PART_INDICATOR); /* Separación entre rayita y número */
    lv_obj_set_style_arc_width(bs, 0, LV_PART_MAIN);

    s_sub_r = s_r * 22 / 100;                  /* Subesferas a las 9 (segundos) y a las 3 (24 horas) */
    s_sub_sec = mini_scale(s_scale, s_sub_r * 2, 60, 4);
    lv_obj_align(lv_obj_get_parent(s_sub_sec), LV_ALIGN_CENTER, -s_r * 46 / 100, 0);
    s_sub_sec_hand = hand(s_sub_sec, 2, S->sec);
    s_sub_24 = mini_scale(s_scale, s_sub_r * 2, 24, 4);
    lv_obj_align(lv_obj_get_parent(s_sub_24), LV_ALIGN_CENTER, s_r * 46 / 100, 0);
    s_sub_24_hand = hand(s_sub_24, 2, 0xE6EEE0);
    lv_obj_t *l1 = text(s_scale, &lv_font_montserrat_12, S->muted, 2);
    lv_label_set_text(l1, "SEG");
    lv_obj_align(l1, LV_ALIGN_CENTER, -s_r * 46 / 100, s_sub_r + 12);
    lv_obj_t *l2 = text(s_scale, &lv_font_montserrat_12, S->muted, 2);
    lv_label_set_text(l2, "24 H");
    lv_obj_align(l2, LV_ALIGN_CENTER, s_r * 46 / 100, s_sub_r + 12);
    lv_obj_t *auto_lbl = text(s_scale, &lv_font_montserrat_12, S->muted, 3);
    lv_label_set_text(auto_lbl, "AUTOMATIC");
    lv_obj_align(auto_lbl, LV_ALIGN_CENTER, 0, -s_r * 30 / 100);
}

/* ------------------------------------------------------------------ */
/*  Analógico                                                         */
/* ------------------------------------------------------------------ */
static void analog_create(lv_obj_t *box, int32_t space)
{
    const int32_t d = space * S->size_pct / 100; /* Diámetro del bisel */

    s_analog = lv_obj_create(box);             /* Grupo del analógico */
    lv_obj_remove_style_all(s_analog);
    lv_obj_set_size(s_analog, LV_PCT(100), LV_PCT(100));
    lv_obj_set_clickable(s_analog, false);

    if (S->deco == DECO_CAT) ears_cat(s_analog, d); /* Orejas (detrás del bisel) */
    if (S->deco == DECO_DOG) ears_dog(s_analog, d);

    lv_obj_t *bezel = circle(s_analog, d, S->bezel_top, S->bezel_bot); /* Bisel */
    lv_obj_set_style_shadow_width(bezel, 30, 0);
    lv_obj_set_style_shadow_offset_y(bezel, 8, 0);
    lv_obj_set_style_shadow_opa(bezel, LV_OPA_40, 0);
    lv_obj_set_style_shadow_color(bezel, lv_color_black(), 0);

    const int32_t dd = d - 2 * S->bezel_w;     /* Diámetro de la esfera */
    lv_obj_t *dial = circle(bezel, dd, S->dial_top, S->dial_bot);
    lv_obj_set_style_border_width(dial, 2, 0);
    lv_obj_set_style_border_color(dial, lv_color_hex(0x05070A), 0);
    lv_obj_set_style_border_opa(dial, LV_OPA_50, 0);

    const int32_t sd = dd - 14;                /* Diámetro de la escala */
    s_r = sd / 2;
    s_scale = lv_scale_create(dial);
    lv_obj_remove_style_all(s_scale);          /* Sin márgenes, bordes ni fondo */
    lv_obj_set_size(s_scale, sd, sd);
    lv_obj_center(s_scale);
    lv_obj_set_clickable(s_scale, false);
    lv_scale_set_mode(s_scale, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(s_scale, 0, 60);        /* 60 minutos por vuelta */
    lv_scale_set_angle_range(s_scale, 360);
    lv_scale_set_rotation(s_scale, 270);       /* El 0 (las 12) arriba */
    lv_scale_set_total_tick_count(s_scale, 61);
    lv_scale_set_major_tick_every(s_scale, 5); /* Índice cada hora */
    lv_obj_set_style_length(s_scale, S->deco == DECO_SWISS ? 14 : 7, LV_PART_ITEMS);
    lv_obj_set_style_line_width(s_scale, S->deco == DECO_SWISS ? 3 : 1, LV_PART_ITEMS);
    lv_obj_set_style_line_color(s_scale, lv_color_hex(S->tick), LV_PART_ITEMS);
    lv_obj_set_style_length(s_scale, S->index_len, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(s_scale, S->index_w, LV_PART_INDICATOR);
    lv_obj_set_style_line_color(s_scale, lv_color_hex(S->index), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_scale, 0, LV_PART_MAIN);
    if (S->deco == DECO_PINK) {                /* Rosita: números 1..11 */
        lv_scale_set_label_show(s_scale, true);
        lv_scale_set_text_src(s_scale, NUMS);
        lv_obj_set_style_text_font(s_scale, &reloj_txt_30, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(s_scale, lv_color_hex(S->text), LV_PART_INDICATOR);
        lv_obj_set_style_pad_radial(s_scale, 8, LV_PART_INDICATOR);
    } else {
        lv_scale_set_label_show(s_scale, false);
    }

    switch (S->deco) {                         /* Adornos sobre la esfera */
        case DECO_CAT:    face_cat(); break;
        case DECO_DOG:    face_dog(); break;
        case DECO_PINK:   face_pink(); break;
        case DECO_CHRONO: face_chrono(bezel, d); break;
        case DECO_NONE: {                      /* Formal: punto de color a las 12 */
            lv_obj_t *dot = circle(s_scale, 8, accent(), accent());
            lv_obj_align(dot, LV_ALIGN_TOP_MID, 0, S->index_len + 8);
            break;
        }
        default: break;
    }

    if (S->brand) {                            /* Texto de la esfera */
        const bool face = (S->deco == DECO_CAT || S->deco == DECO_DOG);
        lv_obj_t *brand = text(s_scale, S->deco == DECO_PINK ? &reloj_txt_30 : &reloj_txt_14, S->text,
                               S->deco == DECO_PINK ? 1 : 4);
        lv_label_set_text(brand, S->brand);
        lv_obj_align(brand, LV_ALIGN_CENTER, 0, face ? s_r * 62 / 100 : -s_r * 42 / 100);
    }
    if (S->deco == DECO_NONE || S->deco == DECO_SWISS) { /* Modelo en la parte de abajo */
        lv_obj_t *model = text(s_scale, &lv_font_montserrat_12, S->muted, 3);
        lv_label_set_text(model, "ESP32-S3");
        lv_obj_align(model, LV_ALIGN_CENTER, 0, s_r * 50 / 100);
    }
    s_date_win = NULL;
    if (S->date_win) {                         /* Ventana de fecha */
        s_date_win = text(s_scale, &reloj_txt_14, S->date_fg, 1);
        lv_obj_set_style_bg_opa(s_date_win, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(s_date_win, lv_color_hex(S->date_bg), 0);
        lv_obj_set_style_radius(s_date_win, 4, 0);
        lv_obj_set_style_pad_hor(s_date_win, 7, 0);
        lv_obj_set_style_pad_ver(s_date_win, 3, 0);
        lv_obj_set_style_border_width(s_date_win, 1, 0);
        lv_obj_set_style_border_color(s_date_win, lv_color_hex(0x5C626C), 0);
        if (S->deco == DECO_CHRONO) lv_obj_align(s_date_win, LV_ALIGN_CENTER, 0, s_r * 50 / 100); /* A las 6 */
        else                        lv_obj_align(s_date_win, LV_ALIGN_CENTER, s_r * 52 / 100, 0); /* A las 3 */
    }

    /* Agujas: primero las colas, luego el cuerpo y encima la ranura */
    const bool swiss = (S->deco == DECO_SWISS);
    s_h_tail = hand(s_scale, swiss ? 12 : 8, S->hand);
    s_h = hand(s_scale, swiss ? 12 : 9, S->hand);
    s_h_groove = S->grooved ? hand(s_scale, 3, S->groove) : NULL;
    s_m_tail = hand(s_scale, swiss ? 9 : 6, S->hand);
    s_m = hand(s_scale, swiss ? 9 : 6, S->hand);
    s_m_groove = S->grooved ? hand(s_scale, 2, S->groove) : NULL;
    s_s_tail = hand(s_scale, 4, col(S->sec));
    s_s = hand(s_scale, swiss ? 3 : 2, col(S->sec));
    s_sec_disc = swiss ? circle(s_scale, s_r * 14 / 100, S->sec, S->sec) : NULL; /* Disco suizo */

    lv_obj_t *cap = circle(s_scale, 18, S->bezel_top, S->bezel_bot); /* Tapa central */
    lv_obj_t *cap2 = circle(cap, 10, col(S->cap), col(S->cap));
    circle(cap2, 4, 0x05070A, 0x05070A);       /* Eje */
}

/* ------------------------------------------------------------------ */
/*  Digital                                                           */
/* ------------------------------------------------------------------ */
static void digital_create(lv_obj_t *box, int32_t w, int32_t h)
{
    s_digital = lv_obj_create(box);            /* Tarjeta */
    lv_obj_remove_style_all(s_digital);
    lv_obj_set_size(s_digital, w, h);
    lv_obj_center(s_digital);
    lv_obj_set_clickable(s_digital, false);
    lv_obj_set_scrollable(s_digital, false);
    lv_obj_set_style_radius(s_digital, 32, 0);
    lv_obj_set_style_bg_opa(s_digital, LV_OPA_COVER, 0);
    const uint32_t dig_mid = lv_color_to_u32(lv_color_mix(lv_color_hex(S->dig_top), lv_color_hex(S->dig_bot), LV_OPA_50)) & 0xFFFFFF;
    lv_obj_set_style_bg_color(s_digital, lv_color_hex(S->flat ? dig_mid : S->dig_top), 0); /* Liso o degradado */
    lv_obj_set_style_bg_grad_color(s_digital, lv_color_hex(S->flat ? dig_mid : S->dig_bot), 0);
    lv_obj_set_style_bg_grad_dir(s_digital, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(s_digital, 2, 0);
    lv_obj_set_style_border_color(s_digital, lv_color_hex(S->dig_border), 0);
    lv_obj_set_style_shadow_width(s_digital, 30, 0);
    lv_obj_set_style_shadow_offset_y(s_digital, 8, 0);
    lv_obj_set_style_shadow_opa(s_digital, LV_OPA_40, 0);

    lv_obj_t *top = text(s_digital, &lv_font_montserrat_14, S->dig_text, 5); /* Encabezado */
    lv_label_set_text(top, S->dig_title);
    lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 30);
    if (S->dig_icon) {                         /* Icono (corazón, gato o perro) */
        lv_obj_t *ic = text(s_digital, &reloj_ico_40, col(S->dig_sec), 0);
        lv_label_set_text(ic, S->dig_icon);
        lv_obj_align(ic, LV_ALIGN_TOP_LEFT, 26, 20);
        lv_obj_t *ic2 = text(s_digital, &reloj_ico_24, col(S->dig_sec), 0);
        lv_label_set_text(ic2, S->deco == DECO_DOG ? ICO_PAW : S->deco == DECO_CAT ? ICO_PAW : ICO_HEART);
        lv_obj_align(ic2, LV_ALIGN_TOP_RIGHT, -28, 28);
    }

    lv_obj_t *row = lv_obj_create(s_digital);  /* Fila: hora grande + segundos */
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_clickable(row, false);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, -6);
    s_dig_time = text(row, &reloj_128, S->dig_time, 0);
    s_dig_sec = text(row, &reloj_48, col(S->dig_sec), 0);
    lv_obj_set_style_pad_bottom(s_dig_sec, 22, 0);

    lv_obj_t *line = lv_obj_create(s_digital); /* Línea fina */
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, w - 90, 1);
    lv_obj_set_style_bg_opa(line, LV_OPA_40, 0);
    lv_obj_set_style_bg_color(line, lv_color_hex(S->dig_text), 0);
    lv_obj_align(line, LV_ALIGN_BOTTOM_MID, 0, -70);

    s_dig_date = text(s_digital, &reloj_txt_14, S->dig_text, 3);
    lv_obj_align(s_dig_date, LV_ALIGN_BOTTOM_MID, 0, -36);
}

/* ------------------------------------------------------------------ */
/*  Público                                                           */
/* ------------------------------------------------------------------ */
void home_clock_create(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (s_timer) { lv_timer_delete(s_timer); s_timer = NULL; }
    S = &STYLES[settings_get()->clock_style % CLOCK_STYLE_COUNT]; /* Estilo elegido en Ajustes */
    s_pupil[0] = s_pupil[1] = NULL;
    s_sub_sec = s_sub_24 = NULL;

    lv_obj_t *box = lv_obj_create(parent);     /* Área que se puede tocar */
    lv_obj_remove_style_all(box);
    s_box = box;
    s_box_w = w;
    s_box_h = h;
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, w, h);
    lv_obj_set_scrollable(box, false);
    lv_obj_add_event_cb(box, on_tap, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(box, on_delete, LV_EVENT_DELETE, NULL);

    analog_create(box, (w < h ? w : h) - 16);  /* Lo más grande que quepa (deja lugar a la sombra) */
    digital_create(box, w - 16, h * 72 / 100);

    show(false);
    update(NULL);
    s_timer = lv_timer_create(update, 1000, NULL); /* Cada segundo */
}

void home_date_create(lv_obj_t *parent, int32_t x, int32_t y)
{
    s_side_day = text(parent, &reloj_txt_14, settings_theme()->accent, 4); /* DOMINGO */
    lv_obj_set_pos(s_side_day, x, y);
    s_side_date = text(parent, &reloj_txt_30, settings_theme()->text, 0); /* 6 de / diciembre */
    lv_obj_set_pos(s_side_date, x - 2, y + 24);
    s_side_year = text(parent, &reloj_txt_14, settings_theme()->muted, 3); /* 2026 */
    lv_obj_set_pos(s_side_year, x, y + 104);
}
