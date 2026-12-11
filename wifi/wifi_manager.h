/*
 * wifi_manager.h
 * Módulo de WiFi: buscar redes y conectarse. No sabe nada de la pantalla:
 * avisa lo que pasa mediante funciones "callback" que registra la interfaz.
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include <stdint.h>                            /* uint16_t */
#include "esp_err.h"                           /* esp_err_t */
#include "esp_wifi.h"                          /* wifi_ap_record_t */

#define WIFI_MANAGER_MAX_APS 30                /* Máximo de redes que regresa un escaneo */

/* Motivos por los que puede fallar una conexión */
typedef enum {
    WIFI_FAIL_BAD_PASSWORD,                    /* Contraseña incorrecta */
    WIFI_FAIL_NOT_FOUND,                       /* La red ya no está o está muy lejos */
    WIFI_FAIL_OTHER,                           /* Cualquier otro error */
} wifi_fail_reason_t;

/* Funciones que el módulo llama cuando pasa algo.
   OJO: se llaman desde tareas del WiFi, NO desde la tarea de LVGL. */
typedef struct {
    void (*on_scan_done)(const wifi_ap_record_t *aps, uint16_t count, esp_err_t err); /* Terminó un escaneo */
    void (*on_connected)(const char *ssid, const char *ip);                           /* Ya hay internet */
    void (*on_connect_failed)(wifi_fail_reason_t reason);                             /* No se pudo conectar */
    void (*on_connection_lost)(void);                                                 /* Se cayó la conexión */
} wifi_manager_callbacks_t;

/* Arranca el WiFi en modo estación. Requiere que la NVS ya esté inicializada. */
esp_err_t wifi_manager_init(const wifi_manager_callbacks_t *cbs);

/* Pide un escaneo en segundo plano. Regresa false si ya hay uno o si se está conectando. */
bool wifi_manager_scan(void);

/* Empieza a conectarse a una red. El resultado llega por on_connected / on_connect_failed. */
esp_err_t wifi_manager_connect(const char *ssid, const char *password);

/* Estado actual */
bool wifi_manager_is_connected(void);          /* true si hay conexión con IP */
bool wifi_manager_is_connecting(void);         /* true mientras intenta conectarse */
const char *wifi_manager_ssid(void);           /* Nombre de la red conectada ("" si ninguna) */
const char *wifi_manager_ip(void);             /* IP obtenida ("" si ninguna) */
