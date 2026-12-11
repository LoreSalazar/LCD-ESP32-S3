/*
 * board_display.c
 * Controlador de la pantalla y del touch de la Waveshare ESP32-S3-Touch-LCD-7.
 * Basado en el driver oficial de Waveshare (waveshare_rgb_lcd_port.c).
 *
 * Hardware:
 *  - LCD RGB paralela de 16 bits (RGB565), 800x480
 *  - Touch capacitivo GT911 por I2C (SDA = GPIO8, SCL = GPIO9)
 *  - Expansor de IO CH422G en el mismo I2C:
 *      EXIO1 = reset del touch, EXIO2 = luz de fondo, EXIO3 = reset del LCD
 */

#include "board_display.h"                     /* Nuestra propia interfaz pública */

#include "driver/gpio.h"                       /* Configurar GPIOs (GPIO4 se usa en el reset del touch) */
#include "driver/i2c.h"                        /* Driver I2C de ESP-IDF */
#include "esp_check.h"                         /* Macro ESP_RETURN_ON_ERROR para regresar errores */
#include "esp_log.h"                           /* ESP_LOGI / ESP_LOGE para mensajes en el monitor */
#include "esp_rom_sys.h"                       /* esp_rom_delay_us(): espera activa en microsegundos */
#include "esp_lcd_panel_ops.h"                 /* Funciones genéricas de paneles (init, reset...) */
#include "esp_lcd_panel_rgb.h"                 /* Driver del panel RGB del ESP32-S3 */
#include "esp_lcd_panel_io.h"                  /* IO de paneles por I2C (lo usa el touch) */
#include "esp_lcd_touch_gt911.h"               /* Driver del controlador táctil GT911 */
#include "esp_lvgl_port.h"                     /* Puente entre LVGL y los drivers de ESP-IDF */

static const char *TAG = "board";              /* Etiqueta que aparece en los mensajes de este módulo */

/* ------------------------------------------------------------------ */
/*  Pines y parámetros                                                */
/* ------------------------------------------------------------------ */
#define I2C_PORT            0                  /* Usamos el controlador I2C número 0 */
#define I2C_SDA_GPIO        8                  /* Pin de datos I2C */
#define I2C_SCL_GPIO        9                  /* Pin de reloj I2C */
#define I2C_FREQ_HZ         400000             /* Velocidad del I2C: 400 kHz */
#define I2C_TIMEOUT_TICKS   pdMS_TO_TICKS(1000) /* Tiempo máximo de espera de una transacción I2C */

#define CH422G_ADDR_MODE    0x24               /* Dirección I2C del registro de modo del CH422G */
#define CH422G_ADDR_OUTPUT  0x38               /* Dirección I2C del registro de salidas EXIO del CH422G */
#define CH422G_MODE_OUTPUT  0x01               /* Valor que pone los EXIO como salidas */
#define CH422G_OUT_BL_ON    0x1E               /* EXIO1..EXIO4 en alto: luz de fondo encendida */
#define CH422G_OUT_BL_OFF   0x1A               /* Igual pero EXIO2 en bajo: luz de fondo apagada */

#define TOUCH_INT_GPIO      4                  /* Pin de interrupción del touch (se usa al resetearlo) */

#define LCD_PCLK_HZ         (16 * 1000 * 1000) /* Reloj de pixel del panel: 16 MHz */
#define LCD_BOUNCE_LINES    10                 /* Líneas del "bounce buffer" en RAM interna */

/* Pines del bus RGB (de la hoja de datos de Waveshare) */
#define LCD_GPIO_VSYNC      3                  /* Sincronía vertical */
#define LCD_GPIO_HSYNC      46                 /* Sincronía horizontal */
#define LCD_GPIO_DE         5                  /* Data Enable */
#define LCD_GPIO_PCLK       7                  /* Reloj de pixel */

/* ------------------------------------------------------------------ */
/*  Bus I2C y expansor CH422G                                         */
/* ------------------------------------------------------------------ */
static bool s_i2c_ready = false;               /* Recuerda si el I2C ya se inicializó */

static esp_err_t i2c_bus_init(void)            /* Inicializa el bus I2C una sola vez */
{
    if (s_i2c_ready) {                         /* Si ya estaba listo... */
        return ESP_OK;                         /* ...no hacemos nada */
    }
    const i2c_config_t conf = {                /* Configuración del I2C */
        .mode = I2C_MODE_MASTER,               /* El ESP32 es el maestro del bus */
        .sda_io_num = I2C_SDA_GPIO,            /* Pin SDA */
        .scl_io_num = I2C_SCL_GPIO,            /* Pin SCL */
        .sda_pullup_en = GPIO_PULLUP_ENABLE,   /* Resistencia pull-up interna en SDA */
        .scl_pullup_en = GPIO_PULLUP_ENABLE,   /* Resistencia pull-up interna en SCL */
        .master.clk_speed = I2C_FREQ_HZ,       /* Velocidad del bus */
    };
    ESP_RETURN_ON_ERROR(i2c_param_config(I2C_PORT, &conf), TAG, "i2c_param_config"); /* Aplica la configuración */
    esp_err_t err = i2c_driver_install(I2C_PORT, conf.mode, 0, 0, 0); /* Instala el driver (sin buffers: modo maestro) */
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) { /* INVALID_STATE = ya estaba instalado: también sirve */
        s_i2c_ready = true;                    /* Marcamos el bus como listo */
        return ESP_OK;                         /* Todo bien */
    }
    return err;                                /* Cualquier otro error se regresa */
}

static esp_err_t ch422g_write(uint8_t addr, uint8_t value) /* Escribe un byte en un registro del CH422G */
{
    return i2c_master_write_to_device(I2C_PORT, addr, &value, 1, I2C_TIMEOUT_TICKS); /* Transacción I2C de 1 byte */
}

esp_err_t board_backlight_set(bool on)         /* Enciende o apaga la luz de fondo */
{
    ESP_RETURN_ON_ERROR(i2c_bus_init(), TAG, "i2c");                       /* Asegura que el I2C esté listo */
    ESP_RETURN_ON_ERROR(ch422g_write(CH422G_ADDR_MODE, CH422G_MODE_OUTPUT), TAG, "modo"); /* EXIO como salidas */
    return ch422g_write(CH422G_ADDR_OUTPUT, on ? CH422G_OUT_BL_ON : CH422G_OUT_BL_OFF);  /* Cambia EXIO2 */
}

static esp_err_t touch_reset(void)             /* Secuencia de reset del GT911 (de Waveshare) */
{
    const gpio_config_t io = {                 /* GPIO4 como salida para fijar la dirección I2C del GT911 */
        .pin_bit_mask = 1ULL << TOUCH_INT_GPIO,/* Máscara con el pin 4 */
        .mode = GPIO_MODE_OUTPUT,              /* Modo salida */
    };
    ESP_RETURN_ON_ERROR(ch422g_write(CH422G_ADDR_MODE, CH422G_MODE_OUTPUT), TAG, "modo"); /* EXIO como salidas */
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "gpio4");                   /* Aplica la configuración del GPIO4 */
    ESP_RETURN_ON_ERROR(ch422g_write(CH422G_ADDR_OUTPUT, 0x2C), TAG, "rst1"); /* Pone el touch en reset */
    esp_rom_delay_us(100 * 1000);              /* Espera 100 ms */
    gpio_set_level(TOUCH_INT_GPIO, 0);         /* INT en bajo: el GT911 usará la dirección 0x5D */
    esp_rom_delay_us(100 * 1000);              /* Espera 100 ms */
    ESP_RETURN_ON_ERROR(ch422g_write(CH422G_ADDR_OUTPUT, 0x2E), TAG, "rst2"); /* Saca el touch de reset */
    esp_rom_delay_us(200 * 1000);              /* Espera 200 ms a que el GT911 arranque */
    return ESP_OK;                             /* Listo */
}

/* ------------------------------------------------------------------ */
/*  Panel RGB                                                         */
/* ------------------------------------------------------------------ */
static esp_err_t rgb_panel_init(esp_lcd_panel_handle_t *out_panel) /* Crea el panel RGB */
{
    const esp_lcd_rgb_panel_config_t cfg = {   /* Configuración completa del panel */
        .clk_src = LCD_CLK_SRC_DEFAULT,        /* Fuente de reloj por defecto */
        .timings = {                           /* Tiempos de la señal de video */
            .pclk_hz = LCD_PCLK_HZ,            /* Reloj de pixel */
            .h_res = BOARD_LCD_H_RES,          /* Resolución horizontal */
            .v_res = BOARD_LCD_V_RES,          /* Resolución vertical */
            .hsync_pulse_width = 4,            /* Ancho del pulso HSYNC */
            .hsync_back_porch = 8,             /* Pórtico trasero horizontal */
            .hsync_front_porch = 8,            /* Pórtico delantero horizontal */
            .vsync_pulse_width = 4,            /* Ancho del pulso VSYNC */
            .vsync_back_porch = 8,             /* Pórtico trasero vertical */
            .vsync_front_porch = 8,            /* Pórtico delantero vertical */
            .flags.pclk_active_neg = 1,        /* Los datos se leen en el flanco de bajada */
        },
        .data_width = 16,                      /* Bus de datos de 16 bits */
        .bits_per_pixel = 16,                  /* RGB565: 16 bits por pixel */
        .num_fbs = 2,                          /* 2 framebuffers (evita el "tearing") */
        .bounce_buffer_size_px = BOARD_LCD_H_RES * LCD_BOUNCE_LINES, /* Bounce buffer: 10 líneas */
        .sram_trans_align = 4,                 /* Alineación de memoria interna */
        .psram_trans_align = 64,               /* Alineación de PSRAM */
        .hsync_gpio_num = LCD_GPIO_HSYNC,      /* Pin HSYNC */
        .vsync_gpio_num = LCD_GPIO_VSYNC,      /* Pin VSYNC */
        .de_gpio_num = LCD_GPIO_DE,            /* Pin DE */
        .pclk_gpio_num = LCD_GPIO_PCLK,        /* Pin PCLK */
        .disp_gpio_num = -1,                   /* Sin pin de "display on" (lo maneja el CH422G) */
        .data_gpio_nums = {                    /* Pines de datos D0..D15 (B3-B7, G2-G7, R3-R7) */
            14, 38, 18, 17, 10,                /* Azul */
            39, 0, 45, 48, 47, 21,             /* Verde */
            1, 2, 42, 41, 40,                  /* Rojo */
        },
        .flags.fb_in_psram = 1,                /* Los framebuffers van en PSRAM (no caben en RAM interna) */
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_rgb_panel(&cfg, out_panel), TAG, "panel RGB"); /* Crea el panel */
    return esp_lcd_panel_init(*out_panel);     /* Lo inicializa */
}

/* ------------------------------------------------------------------ */
/*  Touch GT911                                                       */
/* ------------------------------------------------------------------ */
static esp_err_t touch_init(esp_lcd_touch_handle_t *out_touch) /* Crea el controlador táctil */
{
    ESP_RETURN_ON_ERROR(touch_reset(), TAG, "reset touch");               /* Secuencia de reset */

    esp_lcd_panel_io_handle_t io = NULL;                                   /* Canal de comunicación con el GT911 */
    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG(); /* Config I2C por defecto del GT911 */
    io_cfg.scl_speed_hz = 0;                   /* 0 = usa la velocidad del bus ya configurado */
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)I2C_PORT, &io_cfg, &io),
                        TAG, "io touch");      /* Crea el canal I2C hacia el touch */

    const esp_lcd_touch_config_t tp_cfg = {    /* Configuración del touch */
        .x_max = BOARD_LCD_H_RES,              /* Coordenada X máxima */
        .y_max = BOARD_LCD_V_RES,              /* Coordenada Y máxima */
        .rst_gpio_num = -1,                    /* El reset lo hicimos por el CH422G */
        .int_gpio_num = -1,                    /* Sin interrupción: LVGL lo consulta periódicamente */
    };
    return esp_lcd_touch_new_i2c_gt911(io, &tp_cfg, out_touch); /* Crea el driver del GT911 */
}

/* ------------------------------------------------------------------ */
/*  Función pública: pantalla + touch + LVGL                          */
/* ------------------------------------------------------------------ */
esp_err_t board_display_init(lv_display_t **out_disp, lv_indev_t **out_touch)
{
    esp_lcd_panel_handle_t panel = NULL;       /* Manejador del panel RGB */
    esp_lcd_touch_handle_t touch = NULL;       /* Manejador del touch */

    ESP_LOGI(TAG, "Iniciando panel RGB");      /* Mensaje en el monitor */
    ESP_RETURN_ON_ERROR(rgb_panel_init(&panel), TAG, "panel");           /* Panel RGB */
    ESP_RETURN_ON_ERROR(i2c_bus_init(), TAG, "i2c");                     /* Bus I2C */
    ESP_RETURN_ON_ERROR(touch_init(&touch), TAG, "touch");               /* Touch GT911 */
    ESP_RETURN_ON_ERROR(board_backlight_set(true), TAG, "backlight");    /* Enciende la luz de fondo */

    lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG(); /* Configuración por defecto de la tarea de LVGL */
    port_cfg.task_priority = 4;                /* Prioridad de la tarea de LVGL */
    port_cfg.task_stack = 12 * 1024;           /* Memoria de pila de la tarea: 12 KB */
    port_cfg.task_affinity = 1;                /* LVGL corre en el núcleo 1 (el WiFi usa el 0) */
    ESP_RETURN_ON_ERROR(lvgl_port_init(&port_cfg), TAG, "lvgl");         /* Arranca LVGL */

    const lvgl_port_display_cfg_t disp_cfg = { /* Cómo se conecta LVGL con el panel */
        .panel_handle = panel,                 /* El panel RGB que creamos */
        .buffer_size = BOARD_LCD_H_RES * BOARD_LCD_V_RES, /* Buffer de pantalla completa */
        .double_buffer = true,                 /* Dos buffers */
        .hres = BOARD_LCD_H_RES,               /* Ancho */
        .vres = BOARD_LCD_V_RES,               /* Alto */
        .monochrome = false,                   /* Pantalla a color */
        .color_format = LV_COLOR_FORMAT_RGB565,/* Formato de color de 16 bits */
        .flags = {
            .buff_spiram = true,               /* Buffers en PSRAM */
            .direct_mode = true,               /* LVGL dibuja directo en los framebuffers del panel */
        },
    };
    const lvgl_port_display_rgb_cfg_t rgb_cfg = { /* Opciones propias de paneles RGB */
        .flags = {
            .bb_mode = true,                   /* El panel usa bounce buffers */
            .avoid_tearing = true,             /* Alterna entre los 2 framebuffers: sin parpadeo */
        },
    };
    lv_display_t *disp = lvgl_port_add_disp_rgb(&disp_cfg, &rgb_cfg); /* Registra la pantalla en LVGL */
    ESP_RETURN_ON_FALSE(disp != NULL, ESP_FAIL, TAG, "display LVGL"); /* Verifica que se creó */

    const lvgl_port_touch_cfg_t touch_cfg = {  /* Cómo se conecta LVGL con el touch */
        .disp = disp,                          /* Pantalla a la que pertenece */
        .handle = touch,                       /* Driver del GT911 */
    };
    lv_indev_t *indev = lvgl_port_add_touch(&touch_cfg); /* Registra el touch como dispositivo de entrada */
    ESP_RETURN_ON_FALSE(indev != NULL, ESP_FAIL, TAG, "touch LVGL"); /* Verifica que se creó */

    *out_disp = disp;                          /* Regresa el display */
    *out_touch = indev;                        /* Regresa el touch */
    ESP_LOGI(TAG, "Pantalla y touch listos");  /* Mensaje en el monitor */
    return ESP_OK;                             /* Todo bien */
}
