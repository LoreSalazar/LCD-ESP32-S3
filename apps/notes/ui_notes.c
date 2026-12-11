/*
 * ui_notes.c
 * Bloc de notas como el del celular:
 *   - Lista: todas las notas (la más reciente arriba), botón "+" para crear
 *     y bote de basura en cada nota para borrarla.
 *   - Editor: texto con teclado. Al regresar, la nota se guarda sola.
 *     Si la dejas vacía, no se guarda (o se borra si ya existía).
 */

#include "ui_notes.h"                          /* Interfaz pública */
#include "notes_store.h"                       /* Guardado de notas */
#include "ui.h"                                /* Navegación y ayudas */
#include "settings.h"                          /* Tema y fuentes */
#include "clock.h"                             /* Fecha de cada nota */
#include "board_display.h"                     /* Resolución */
#include <stdio.h>                             /* snprintf */
#include <string.h>                            /* strchr, strlen, strncpy */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static lv_obj_t *s_list;                       /* Contenedor de las tarjetas de notas */
static lv_obj_t *s_list_info;                  /* "3 notas" o "Aún no tienes notas" */
static lv_obj_t *s_edit_title;                 /* Título del encabezado del editor */
static lv_obj_t *s_edit_ta;                    /* Área de texto de la nota */
static lv_obj_t *s_edit_trash;                 /* Botón de borrar del editor */
static lv_obj_t *s_edit_kb;                    /* Teclado */
static uint16_t s_edit_id;                     /* Nota abierta (0 = nueva) */
static char s_buf[NOTE_TEXT_MAX + 1];          /* Texto temporal (static: no gasta pila) */

static void list_refresh(void);                /* Declaraciones adelantadas */
static void open_editor(uint16_t id);

/* ------------------------------------------------------------------ */
/*  Utilidades                                                        */
/* ------------------------------------------------------------------ */
static void first_line(const char *text, char *out, size_t len) /* Copia la primera línea */
{
    while (*text == '\n') text++;              /* Salta líneas vacías al inicio */
    size_t n = 0;
    while (text[n] && text[n] != '\n' && n < len - 1) { /* Hasta el salto de línea */
        out[n] = text[n];
        n++;
    }
    out[n] = '\0';
}

static void second_line(const char *text, char *out, size_t len) /* Copia el resto (vista previa) */
{
    while (*text == '\n') text++;              /* Salta líneas vacías */
    const char *nl = strchr(text, '\n');       /* Fin de la primera línea */
    if (nl == NULL) { out[0] = '\0'; return; } /* Solo tiene una línea */
    while (*nl == '\n') nl++;                  /* Salta saltos de línea */
    first_line(nl, out, len);                  /* Siguiente línea con texto */
}

/* ------------------------------------------------------------------ */
/*  Borrar con confirmación                                           */
/* ------------------------------------------------------------------ */
static void on_confirm_delete(lv_event_t *e)   /* Tocaron "Borrar" en la ventana */
{
    const uint16_t id = (uint16_t)(uintptr_t)lv_event_get_user_data(e); /* Qué nota */
    lv_obj_t *btn = lv_event_get_target_obj(e);
    lv_obj_t *mbox = lv_obj_get_parent(lv_obj_get_parent(btn)); /* botón -> pie -> ventana */
    notes_delete(id);                          /* La borra de la memoria */
    lv_msgbox_close(mbox);                     /* Cierra la ventana */
    if (lv_screen_active() != lv_obj_get_screen(s_list)) { /* Si estábamos en el editor... */
        s_edit_id = 0;                         /* ...ya no hay nota abierta */
        ui_go(UI_SCREEN_NOTES, false);         /* ...y regresamos a la lista */
    }
    list_refresh();                            /* Redibuja la lista */
}

static void on_cancel_delete(lv_event_t *e)    /* Tocaron "Cancelar" */
{
    lv_obj_t *btn = lv_event_get_target_obj(e);
    lv_msgbox_close(lv_obj_get_parent(lv_obj_get_parent(btn))); /* Cierra la ventana */
}

static void ask_delete(uint16_t id)            /* Pregunta antes de borrar */
{
    lv_obj_t *mb = lv_msgbox_create(NULL);     /* Ventana encima de todo */
    lv_obj_set_width(mb, 440);
    lv_obj_set_style_text_font(mb, settings_font_body(), 0);
    lv_msgbox_add_title(mb, "Borrar nota");
    lv_msgbox_add_text(mb, "Esta accion no se puede deshacer.");
    lv_obj_t *no = lv_msgbox_add_footer_button(mb, "Cancelar");
    lv_obj_set_size(no, 170, 54);              /* Botones grandes para el dedo */
    lv_obj_set_style_bg_color(no, lv_color_hex(0x9E9E9E), 0);  /* Gris */
    lv_obj_add_event_cb(no, on_cancel_delete, LV_EVENT_CLICKED, NULL);
    lv_obj_t *si = lv_msgbox_add_footer_button(mb, "Borrar");
    lv_obj_set_size(si, 170, 54);
    lv_obj_set_style_bg_color(si, lv_color_hex(0xC62828), 0);  /* Rojo: acción peligrosa */
    lv_obj_add_event_cb(si, on_confirm_delete, LV_EVENT_CLICKED, (void *)(uintptr_t)id);
}

/* ------------------------------------------------------------------ */
/*  Lista                                                             */
/* ------------------------------------------------------------------ */
static void on_row(lv_event_t *e)              /* Toque en una nota */
{
    open_editor((uint16_t)(uintptr_t)lv_event_get_user_data(e));
}

static void on_row_trash(lv_event_t *e)        /* Toque en el bote de una nota */
{
    ask_delete((uint16_t)(uintptr_t)lv_event_get_user_data(e));
}

static void on_new(lv_event_t *e)              /* Botón "+" */
{
    (void)e;
    if (notes_count() >= NOTES_MAX) {          /* Sin espacio: avisa */
        lv_label_set_text_fmt(s_list_info, "Llegaste al maximo de %d notas. Borra alguna.", NOTES_MAX);
        return;
    }
    open_editor(0);                            /* 0 = nota nueva */
}

static void row_add(const note_info_t *n)      /* Una tarjeta por nota */
{
    const ui_theme_t *th = settings_theme();
    char title[48], preview[64], date[24];
    notes_load(n->id, s_buf, sizeof(s_buf));   /* Lee su texto */
    first_line(s_buf, title, sizeof(title));   /* Título = primera línea */
    second_line(s_buf, preview, sizeof(preview)); /* Vista previa = segunda línea */
    if (n->updated) clock_format_date(n->updated, date, sizeof(date)); /* Fecha */
    else            date[0] = '\0';

    lv_obj_t *row = lv_obj_create(s_list);     /* Tarjeta */
    lv_obj_set_size(row, LV_PCT(100), 80);
    lv_obj_set_style_bg_color(row, lv_color_hex(th->soft), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(th->bg), LV_STATE_PRESSED); /* Al tocar */
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_set_style_pad_hor(row, 18, 0);
    lv_obj_set_style_pad_ver(row, 8, 0);
    lv_obj_set_scrollable(row, false);
    lv_obj_add_event_cb(row, on_row, LV_EVENT_CLICKED, (void *)(uintptr_t)n->id); /* Abre la nota */

    lv_obj_t *t = ui_label_create(row, title[0] ? title : "(sin titulo)", settings_font_body(),
                                  lv_color_hex(th->text)); /* Título */
    lv_obj_set_width(t, BOARD_LCD_H_RES - 220);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS); /* Si no cabe: "..." */
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 0, 2);

    lv_obj_t *p = ui_label_create(row, preview, settings_font_small(), lv_color_hex(th->muted)); /* Vista previa */
    lv_obj_set_width(p, BOARD_LCD_H_RES - 330);
    lv_label_set_long_mode(p, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(p, LV_ALIGN_BOTTOM_LEFT, 0, -2);

    lv_obj_t *d = ui_label_create(row, date, settings_font_small(), lv_color_hex(th->muted)); /* Fecha */
    lv_obj_align(d, LV_ALIGN_BOTTOM_RIGHT, -70, -2);

    lv_obj_t *trash = lv_button_create(row);   /* Bote de basura */
    lv_obj_set_size(trash, 52, 52);
    lv_obj_set_style_bg_opa(trash, LV_OPA_TRANSP, 0); /* Solo el icono */
    lv_obj_set_style_shadow_width(trash, 0, 0);
    lv_obj_align(trash, LV_ALIGN_RIGHT_MID, 6, 0);
    lv_obj_add_event_cb(trash, on_row_trash, LV_EVENT_CLICKED, (void *)(uintptr_t)n->id);
    lv_obj_center(ui_label_create(trash, LV_SYMBOL_TRASH, &lv_font_montserrat_24, lv_color_hex(th->accent)));
}

static void list_refresh(void)                 /* Vuelve a dibujar todas las tarjetas */
{
    if (s_list == NULL) return;
    lv_obj_clean(s_list);                      /* Borra las anteriores */
    const int n = notes_count();
    for (int i = 0; i < n; i++) {
        row_add(notes_at(i));                  /* Una tarjeta por nota */
    }
    if (n == 0) lv_label_set_text(s_list_info, "Aun no tienes notas. Toca + para crear una.");
    else        lv_label_set_text_fmt(s_list_info, "%d de %d notas", n, NOTES_MAX);
}

void ui_notes_open(void)                       /* Desde el icono de la hoja */
{
    list_refresh();
    ui_go(UI_SCREEN_NOTES, true);
}

lv_obj_t *ui_notes_list_create(void)
{
    const ui_theme_t *th = settings_theme();
    lv_obj_t *scr = ui_screen_create();        /* Pantalla con el fondo del tema */
    lv_obj_t *hdr = ui_header_create(scr, "Notas", UI_SCREEN_HOME, NULL); /* Regresa al inicio */

    lv_obj_t *add = ui_icon_button_create(hdr, LV_SYMBOL_PLUS, 48, &lv_font_montserrat_24); /* "+" */
    lv_obj_align(add, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(add, on_new, LV_EVENT_CLICKED, NULL);

    s_list_info = ui_label_create(scr, "", settings_font_small(), lv_color_hex(th->muted)); /* Contador */
    lv_obj_align(s_list_info, LV_ALIGN_TOP_LEFT, 24, UI_HEADER_HEIGHT + 10);

    s_list = lv_obj_create(scr);               /* Lista desplazable */
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, BOARD_LCD_H_RES - 32, BOARD_LCD_V_RES - UI_HEADER_HEIGHT - 46);
    lv_obj_align(s_list, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_set_style_pad_row(s_list, 10, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollable(s_list, true);

    list_refresh();                            /* Primeras tarjetas */
    return scr;
}

/* ------------------------------------------------------------------ */
/*  Editor                                                            */
/* ------------------------------------------------------------------ */
static void save_current(void)                 /* Guarda (o descarta) la nota abierta */
{
    const char *txt = lv_textarea_get_text(s_edit_ta);
    bool empty = true;
    for (const char *c = txt; *c; c++) {       /* ¿Solo espacios y saltos de línea? */
        if (*c != ' ' && *c != '\n') { empty = false; break; }
    }
    if (empty) {
        if (s_edit_id != 0) notes_delete(s_edit_id); /* Nota existente vaciada: se borra */
    } else {
        uint16_t id = notes_save(s_edit_id, txt);    /* Guarda (crea si era nueva) */
        if (id != 0) s_edit_id = id;
    }
}

static void on_edit_back(lv_event_t *e)        /* Flecha de regresar (además de navegar) */
{
    (void)e;
    save_current();                            /* Guarda */
    list_refresh();                            /* La lista muestra el cambio */
}

static void on_kb(lv_event_t *e)               /* Teclas OK o cerrar del teclado */
{
    (void)e;
    save_current();                            /* Guarda */
    list_refresh();
    ui_go(UI_SCREEN_NOTES, false);             /* Regresa a la lista */
}

static void on_edit_trash(lv_event_t *e)       /* Bote de basura del editor */
{
    (void)e;
    if (s_edit_id != 0) ask_delete(s_edit_id); /* Solo si la nota ya existe */
}

static void open_editor(uint16_t id)           /* Abre una nota (o una nueva si id = 0) */
{
    s_edit_id = id;
    if (id != 0) notes_load(id, s_buf, sizeof(s_buf)); /* Texto guardado */
    else         s_buf[0] = '\0';              /* Nota nueva: vacía */
    lv_textarea_set_text(s_edit_ta, s_buf);
    lv_label_set_text(s_edit_title, id ? "Editar nota" : "Nueva nota");
    lv_obj_set_hidden(s_edit_trash, id == 0);  /* Sin bote si aún no existe */
    lv_keyboard_set_mode(s_edit_kb, LV_KEYBOARD_MODE_TEXT_LOWER); /* Minúsculas */
    ui_go(UI_SCREEN_NOTE_EDIT, true);          /* Muestra el editor */
}

lv_obj_t *ui_notes_edit_create(void)
{
    const ui_theme_t *th = settings_theme();
    lv_obj_t *scr = ui_screen_create();
    lv_obj_t *hdr = ui_header_create(scr, "Nota", UI_SCREEN_NOTES, &s_edit_title); /* Regresa a la lista */
    lv_obj_add_event_cb(lv_obj_get_child(hdr, 0), on_edit_back, LV_EVENT_CLICKED, NULL); /* + guardar */

    s_edit_trash = ui_icon_button_create(hdr, LV_SYMBOL_TRASH, 48, &lv_font_montserrat_24); /* Borrar */
    lv_obj_align(s_edit_trash, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(s_edit_trash, on_edit_trash, LV_EVENT_CLICKED, NULL);

    s_edit_ta = lv_textarea_create(scr);       /* Texto de la nota (varias líneas) */
    lv_obj_set_size(s_edit_ta, BOARD_LCD_H_RES - 32, BOARD_LCD_V_RES - UI_HEADER_HEIGHT - 270);
    lv_obj_align(s_edit_ta, LV_ALIGN_TOP_MID, 0, UI_HEADER_HEIGHT + 8);
    lv_textarea_set_placeholder_text(s_edit_ta, "Escribe tu nota. La primera linea sera el titulo.");
    lv_textarea_set_max_length(s_edit_ta, NOTE_TEXT_MAX);
    lv_obj_set_style_text_font(s_edit_ta, settings_font_body(), 0);
    lv_obj_set_style_radius(s_edit_ta, 12, 0);
    lv_obj_set_style_border_color(s_edit_ta, lv_color_hex(th->accent), 0);
    lv_obj_add_state(s_edit_ta, LV_STATE_FOCUSED); /* Muestra el cursor */

    s_edit_kb = lv_keyboard_create(scr);       /* Teclado (siempre visible en el editor) */
    lv_obj_set_size(s_edit_kb, BOARD_LCD_H_RES, 250);
    lv_obj_align(s_edit_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(s_edit_kb, s_edit_ta);
    lv_obj_set_style_text_font(s_edit_kb, &lv_font_montserrat_20, 0); /* Montserrat: tiene los iconos de teclas */
    lv_obj_set_style_bg_color(s_edit_kb, lv_color_hex(th->soft), 0);
    lv_obj_set_style_bg_color(s_edit_kb, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_text_color(s_edit_kb, lv_color_hex(0x333333), LV_PART_ITEMS);
    lv_obj_add_event_cb(s_edit_kb, on_kb, LV_EVENT_READY, NULL);  /* Tecla OK: guardar */
    lv_obj_add_event_cb(s_edit_kb, on_kb, LV_EVENT_CANCEL, NULL); /* Tecla cerrar: guardar */
    return scr;
}
