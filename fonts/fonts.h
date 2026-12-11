/*
 * fonts.h
 * Fuentes convertidas con lv_font_conv (rango ASCII + acentos y ñ: 0x20-0x7E, 0xA1-0xFF, 4 bpp).
 *   arial_XX -> Liberation Sans  (mismas medidas que Arial, licencia libre SIL OFL)
 *   times_XX -> Liberation Serif (mismas medidas que Times New Roman, licencia libre SIL OFL)
 * No incluyen los iconos LV_SYMBOL_...: los iconos siguen usando Montserrat.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include "lvgl.h"                              /* LV_FONT_DECLARE y lv_font_t */

LV_FONT_DECLARE(arial_16);                     /* Arial 16 px: texto chico */
LV_FONT_DECLARE(arial_20);                     /* Arial 20 px: texto normal */
LV_FONT_DECLARE(arial_24);                     /* Arial 24 px: títulos */
LV_FONT_DECLARE(arial_48);                     /* Arial 48 px: saludo grande */

LV_FONT_DECLARE(times_16);                     /* Times New Roman 16 px */
LV_FONT_DECLARE(times_20);                     /* Times New Roman 20 px */
LV_FONT_DECLARE(times_24);                     /* Times New Roman 24 px */
LV_FONT_DECLARE(times_48);                     /* Times New Roman 48 px */

LV_FONT_DECLARE(icono_nota_32);                /* Fuente de iconos: hoja y calendario */
#define MI_SYMBOL_NOTA  "\xEF\x89\x89"         /* U+F249: hoja con esquina doblada */
LV_FONT_DECLARE(reloj_128);                    /* Inter Display ExtraLight 128 px: solo 0-9 y ":" */
LV_FONT_DECLARE(reloj_48);                     /* Inter Display Light 48 px: solo 0-9 y ":" */
LV_FONT_DECLARE(reloj_ico_24);                 /* Iconos del reloj 24 px: corazón, huella, hueso, gato, perro */
LV_FONT_DECLARE(reloj_ico_40);
LV_FONT_DECLARE(eload_56);                     /* Inter Display Light 56 px: solo "-./0-9" */
LV_FONT_DECLARE(eload_40);                     /* Inter Display Medium 40 px: solo "-./0-9" */                 /* Los mismos iconos en 40 px */
LV_FONT_DECLARE(reloj_txt_14);                 /* Inter Medium 14 px (con acentos) */
LV_FONT_DECLARE(reloj_txt_30);                 /* Inter Display Light 30 px (con acentos) */
#define MI_SYMBOL_CALENDARIO "\xEF\x81\xB3"    /* U+F073: calendario */
#define MI_SYMBOL_APPS  "\xEF\x80\x89"         /* U+F009: cuadrícula de aplicaciones */
