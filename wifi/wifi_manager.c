/*
 * wifi_manager.c
 * Lógica del WiFi: escaneo en una tarea propia y conexión por eventos.
 * Nota: el ESP32-S3 solo funciona en 2.4 GHz.
 */

#include "wifi_manager.h"                      /* Interfaz pública de este módulo */

#include <stdio.h>                             /* snprintf */
#include <stdlib.h>                            /* qsort */
#include <string.h>                            /* strcmp, strncpy, memset */
#include "freertos/FreeRTOS.h"                 /* Tipos de FreeRTOS */
#include "freertos/task.h"                     /* Tareas y notificaciones */
#include "esp_event.h"                         /* Bucle de eventos del sistema */
#include "esp_netif.h"                         /* Pila de red (IP) */
#include "esp_log.h"                           /* Mensajes al monitor */
#include "esp_timer.h"                         /* Reintento automático cada minuto */
#include "esp_heap_caps.h"                     /* Memoria libre */

static const char *TAG = "wifi";               /* Etiqueta de los mensajes */

#define MAX_RETRIES 5                          /* Reintentos ante cortes (no ante contraseña mala) */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static wifi_manager_callbacks_t s_cbs;         /* Callbacks que registró la interfaz */
static TaskHandle_t s_scan_task;               /* Tarea que hace los escaneos */
static volatile bool s_scanning = false;       /* true mientras escanea */
static volatile bool s_connecting = false;     /* true mientras intenta conectarse */
static volatile bool s_connected = false;      /* true cuando ya tiene IP */
static int s_retry = 0;                        /* Cuántos reintentos lleva */
static volatile bool s_auto = false;           /* true si el intento es la reconexión automática */
static esp_timer_handle_t s_auto_timer;         /* Vuelve a probar la red guardada cada minuto */
#define AUTO_RETRY_US (60 * 1000 * 1000)       /* 60 segundos */
static char s_target_ssid[33];                 /* Red a la que se intenta conectar */
static char s_ssid[33];                        /* Red conectada */
static char s_ip[20];                          /* IP obtenida, como texto */

/* ------------------------------------------------------------------ */
/*  Escaneo                                                           */
/* ------------------------------------------------------------------ */
static int cmp_rssi_desc(const void *a, const void *b) /* Ordena de mejor a peor señal */
{
    const wifi_ap_record_t *x = a, *y = b;     /* Convierte los punteros genéricos */
    return (int)y->rssi - (int)x->rssi;        /* Mayor RSSI primero */
}

static uint16_t remove_duplicates(wifi_ap_record_t *aps, uint16_t n) /* Quita redes con el mismo nombre */
{
    uint16_t unique = 0;                       /* Cuántas redes distintas llevamos */
    for (uint16_t i = 0; i < n; i++) {         /* Recorre todas */
        bool dup = false;                      /* ¿Ya la teníamos? */
        if (aps[i].ssid[0]) {                  /* Las ocultas (sin nombre) no se comparan */
            for (uint16_t j = 0; j < unique; j++) {          /* Busca entre las ya guardadas */
                if (strcmp((char *)aps[j].ssid, (char *)aps[i].ssid) == 0) { /* Mismo nombre */
                    dup = true;                /* Es repetida (ya está la de mejor señal) */
                    break;                     /* Deja de buscar */
                }
            }
        }
        if (!dup) {                            /* Si no es repetida... */
            aps[unique++] = aps[i];            /* ...se conserva */
        }
    }
    return unique;                             /* Cuántas quedaron */
}

static void scan_task(void *arg)               /* Tarea que escanea cuando se lo piden */
{
    (void)arg;                                 /* Sin argumento */
    static wifi_ap_record_t aps[WIFI_MANAGER_MAX_APS]; /* Lista de redes (static: no gasta pila) */

    for (;;) {                                 /* Repite para siempre */
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);   /* Duerme hasta que alguien pida escanear */
        ESP_LOGI(TAG, "Escaneando...");        /* Mensaje */

        const wifi_scan_config_t cfg = { .show_hidden = true }; /* Incluye redes ocultas */
        esp_err_t err = esp_wifi_scan_start(&cfg, true);        /* Escanea (bloquea ~3 s esta tarea) */
        if (err == ESP_ERR_WIFI_STATE) {       /* El radio aún estaba soltando una conexión: */
            vTaskDelay(pdMS_TO_TICKS(500));    /* espera medio segundo... */
            err = esp_wifi_scan_start(&cfg, true); /* ...y lo intenta otra vez */
        }

        uint16_t n = WIFI_MANAGER_MAX_APS;     /* Capacidad de la lista */
        if (err == ESP_OK) {                   /* Si el escaneo funcionó */
            err = esp_wifi_scan_get_ap_records(&n, aps); /* Copia los resultados */
        }
        if (err != ESP_OK) {                   /* Si algo falló */
            n = 0;                             /* La lista queda vacía */
            ESP_LOGE(TAG, "Error de escaneo: %s", esp_err_to_name(err)); /* Mensaje */
        }

        qsort(aps, n, sizeof(aps[0]), cmp_rssi_desc); /* Ordena por señal */
        n = remove_duplicates(aps, n);         /* Quita repetidas */
        ESP_LOGI(TAG, "%u redes", n);          /* Mensaje */

        s_scanning = false;                    /* Ya terminó */
        if (s_cbs.on_scan_done) {              /* Si la interfaz registró el callback */
            s_cbs.on_scan_done(aps, n, err);   /* Le entrega los resultados */
        }
    }
}

bool wifi_manager_scan(void)                   /* Pide un escaneo */
{
    if (s_connecting && s_auto) {              /* Solo era la reconexión automática: */
        ESP_LOGI(TAG, "Se cancela la reconexion automatica para escanear");
        s_auto = false;                        /* se cancela para que el usuario pueda */
        s_connecting = false;                  /* ver las redes (el radio no puede escanear */
        esp_wifi_disconnect();                 /* mientras intenta conectarse) */
        esp_timer_start_once(s_auto_timer, AUTO_RETRY_US); /* Se vuelve a probar en un minuto */
    }
    if (s_scanning || s_connecting || s_scan_task == NULL) { /* Ocupado (o sin tarea de escaneo) */
        return false;                          /* Avisa que no se hizo */
    }
    s_scanning = true;                         /* Marca que va a escanear */
    xTaskNotifyGive(s_scan_task);              /* Despierta la tarea de escaneo */
    return true;                               /* Pedido aceptado */
}

/* ------------------------------------------------------------------ */
/*  Conexión (eventos del sistema)                                    */
/* ------------------------------------------------------------------ */
static void event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;                                 /* Sin argumento */

    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) { /* Se perdió o falló la conexión */
        const wifi_event_sta_disconnected_t *d = data; /* Datos del evento (incluye el motivo) */
        ESP_LOGW(TAG, "Desconectado (motivo %d)", d->reason); /* Mensaje */

        if (d->reason == WIFI_REASON_ASSOC_LEAVE && s_connecting) { /* La desconexión la pedimos nosotros */
            return;                            /* al cambiar de red: se ignora */
        }
        const bool bad_pwd = d->reason == WIFI_REASON_AUTH_FAIL ||             /* Fallo de autenticación */
                             d->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || /* o el saludo WPA no terminó: */
                             d->reason == WIFI_REASON_HANDSHAKE_TIMEOUT;        /* casi siempre contraseña mala */

        if (s_connecting && s_auto) {          /* Falló la reconexión automática: */
            s_connecting = false;              /* sin mensajes de error en pantalla; */
            s_auto = false;                    /* se vuelve a probar en un minuto */
            ESP_LOGW(TAG, "La red guardada no responde; reintento en 60 s");
            esp_timer_start_once(s_auto_timer, AUTO_RETRY_US);
            return;
        }
        if (s_connecting) {                    /* Estábamos intentando conectar */
            if (!bad_pwd && s_retry < MAX_RETRIES) { /* Si no es la contraseña, se reintenta */
                s_retry++;                     /* Cuenta el intento */
                ESP_LOGI(TAG, "Reintento %d/%d", s_retry, MAX_RETRIES); /* Mensaje */
                esp_wifi_connect();            /* Vuelve a intentar */
                return;                        /* Esperamos el siguiente evento */
            }
            s_connecting = false;              /* Ya no se intenta más */
            wifi_fail_reason_t r = bad_pwd ? WIFI_FAIL_BAD_PASSWORD :                 /* Traduce el motivo */
                                   d->reason == WIFI_REASON_NO_AP_FOUND ? WIFI_FAIL_NOT_FOUND :
                                   WIFI_FAIL_OTHER;
            if (s_cbs.on_connect_failed) {     /* Avisa a la interfaz */
                s_cbs.on_connect_failed(r);
            }
        } else if (s_connected) {              /* Teníamos conexión y se cayó */
            s_connected = false;               /* Ya no hay conexión */
            s_ip[0] = '\0';                    /* Borra la IP */
            if (s_cbs.on_connection_lost) {    /* Avisa a la interfaz */
                s_cbs.on_connection_lost();
            }
            esp_wifi_connect();                /* Intenta reconectar solo */
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) { /* El módem nos dio una IP: hay internet */
        const ip_event_got_ip_t *e = data;     /* Datos del evento */
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&e->ip_info.ip)); /* Convierte la IP a texto */
        strncpy(s_ssid, s_target_ssid, sizeof(s_ssid) - 1); /* Guarda el nombre de la red */
        s_connecting = false;                  /* Ya no está intentando */
        s_auto = false;                        /* (si era automática, ya terminó) */
        s_connected = true;                    /* Ahora sí está conectado */
        s_retry = 0;                           /* Reinicia el contador */
        ESP_LOGI(TAG, "Conectado a %s, IP %s", s_ssid, s_ip); /* Mensaje */
        if (s_cbs.on_connected) {              /* Avisa a la interfaz */
            s_cbs.on_connected(s_ssid, s_ip);
        }
    }
}

esp_err_t wifi_manager_connect(const char *ssid, const char *password) /* Conectarse a una red */
{
    s_auto = false;                            /* La eligió el usuario: con mensajes y reintentos */
    if (s_auto_timer) esp_timer_stop(s_auto_timer); /* Ya no hace falta el reintento automático */
    s_connecting = true;                       /* Marca que estamos intentando */
    s_connected = false;                       /* Olvida la conexión anterior */
    s_retry = 0;                               /* Sin reintentos aún */
    strncpy(s_target_ssid, ssid, sizeof(s_target_ssid) - 1); /* Recuerda a qué red */
    esp_wifi_disconnect();                     /* Suelta la red anterior (si había) */

    wifi_config_t cfg;                         /* Configuración de la estación */
    memset(&cfg, 0, sizeof(cfg));              /* Todo en cero */
    strncpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid));             /* Nombre de la red */
    strncpy((char *)cfg.sta.password, password, sizeof(cfg.sta.password)); /* Contraseña que escribió el usuario */
    cfg.sta.threshold.authmode = WIFI_AUTH_OPEN; /* Acepta cualquier tipo de seguridad */
    cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;   /* Compatible con WPA3 */
    cfg.sta.pmf_cfg.capable = true;            /* Soporta tramas de gestión protegidas */

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &cfg); /* Aplica la configuración */
    if (err == ESP_OK) {                       /* Si se aplicó... */
        ESP_LOGI(TAG, "Conectando a '%s'", ssid); /* Mensaje */
        err = esp_wifi_connect();              /* ...empieza a conectarse */
    }
    if (err != ESP_OK) {                       /* Si falló de inmediato */
        s_connecting = false;                  /* Ya no está intentando */
        ESP_LOGE(TAG, "No se pudo conectar: %s", esp_err_to_name(err)); /* Mensaje */
    }
    return err;                                /* El resultado final llega por los callbacks */
}

/* ------------------------------------------------------------------ */
/*  Reconexión automática a la última red (por ejemplo, tras un apagón) */
/* ------------------------------------------------------------------ */
static void auto_connect_cb(void *arg)         /* Al arrancar y luego cada minuto si falla */
{
    (void)arg;
    if (s_connected || s_connecting || s_scanning) return; /* Ocupado o ya conectado */
    wifi_config_t saved;                       /* ¿Hay una red guardada? */
    if (esp_wifi_get_config(WIFI_IF_STA, &saved) != ESP_OK || saved.sta.ssid[0] == '\0') return;
    strncpy(s_target_ssid, (const char *)saved.sta.ssid, sizeof(s_target_ssid) - 1); /* Nombre */
    s_auto = true;                             /* Intento silencioso: */
    s_connecting = true;                       /* un solo intento, sin mensajes de error */
    s_retry = 0;
    ESP_LOGI(TAG, "Reconectando a la red guardada '%s'", s_target_ssid);
    if (esp_wifi_connect() != ESP_OK) {        /* La configuración ya está en el radio */
        s_auto = false;
        s_connecting = false;
    }
}

/* ------------------------------------------------------------------ */
/*  Inicio y estado                                                   */
/* ------------------------------------------------------------------ */
esp_err_t wifi_manager_init(const wifi_manager_callbacks_t *cbs)
{
    if (cbs) {                                 /* Guarda los callbacks */
        s_cbs = *cbs;
    }
    /* La tarea de escaneo se crea PRIMERO, antes de que el WiFi ocupe la RAM interna.
       Si no se pudiera crear, no hay forma de buscar redes: se detiene con un mensaje claro. */
    if (xTaskCreatePinnedToCore(scan_task, "wifi_scan", 6 * 1024, NULL, 3, &s_scan_task, 0) != pdPASS) {
        ESP_LOGE(TAG, "No hay memoria para la tarea de escaneo");
        return ESP_ERR_NO_MEM;
    }
    ESP_ERROR_CHECK(esp_netif_init());         /* Inicia la pila TCP/IP */
    ESP_ERROR_CHECK(esp_event_loop_create_default()); /* Crea el bucle de eventos */
    esp_netif_create_default_wifi_sta();       /* Crea la interfaz de red "estación" */

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT(); /* Configuración por defecto del driver */
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));      /* Inicia el driver de WiFi */
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                               event_handler, NULL)); /* Escucha desconexiones */
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               event_handler, NULL)); /* Escucha cuando llega la IP */
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_FLASH)); /* Recuerda la última red aunque se apague */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));       /* Modo estación (cliente) */
    ESP_ERROR_CHECK(esp_wifi_start());         /* Enciende el radio */

    const esp_timer_create_args_t targs = { .callback = auto_connect_cb, .name = "wifi_auto" };
    esp_timer_create(&targs, &s_auto_timer);   /* Temporizador del reintento automático */
    auto_connect_cb(NULL);                     /* Primer intento con la red guardada */

    ESP_LOGI(TAG, "WiFi listo. RAM interna libre: %u bytes",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL)); /* Para vigilar la memoria */
    return ESP_OK;                             /* Listo */
}

bool wifi_manager_is_connected(void)  { return s_connected; }  /* ¿Hay conexión? */
bool wifi_manager_is_connecting(void) { return s_connecting; } /* ¿Está intentando? */
const char *wifi_manager_ssid(void)   { return s_connected ? s_ssid : ""; } /* Nombre de la red */
const char *wifi_manager_ip(void)     { return s_connected ? s_ip : ""; }   /* IP */
