/*
 * board_display.h
 * Módulo de la placa: pantalla RGB, touch GT911 y luz de fondo.
 * Es lo único que "conoce" el hardware de la Waveshare ESP32-S3-Touch-LCD-7.
 */

#pragma once                                   /* Evita que este archivo se incluya dos veces */

#include <stdbool.h>                           /* Tipo bool (true/false) */
#include "esp_err.h"                           /* Tipo esp_err_t para regresar códigos de error */
#include "lvgl.h"                              /* Tipos de LVGL: lv_display_t y lv_indev_t */

#define BOARD_LCD_H_RES   800                  /* Ancho de la pantalla en pixeles */
#define BOARD_LCD_V_RES   480                  /* Alto de la pantalla en pixeles */

#define BOARD_BUZZER_GPIO 6                    /* GPIO libre del conector "Sensor AD" para un buzzer pasivo */

/*
 * Inicializa todo lo de la pantalla:
 *  - bus I2C (compartido por el touch y el expansor CH422G)
 *  - panel RGB de 800x480 con 2 framebuffers en PSRAM
 *  - controlador de touch GT911
 *  - LVGL (con esp_lvgl_port) ya listo para dibujar
 * Regresa por parámetro el display de LVGL y el dispositivo de entrada (touch).
 */
esp_err_t board_display_init(lv_display_t **out_disp, lv_indev_t **out_touch);

/* Enciende (true) o apaga (false) la luz de fondo. En esta placa no hay PWM: solo on/off. */
esp_err_t board_backlight_set(bool on);
