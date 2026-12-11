/*
 * eload.c
 * Tarea de control de la carga electrónica: lee V, I y temperatura del ADS1115,
 * calcula la corriente según el modo, revisa protecciones y escribe el MCP4725.
 * Corre 50 veces por segundo en el núcleo 0 (la pantalla usa el núcleo 1).
 */

#include "eload.h"                             /* Interfaz pública */

#include <math.h>                              /* logf */
#include <string.h>                            /* memset */
#include "freertos/FreeRTOS.h"                 /* Tareas */
#include "freertos/task.h"
#include "driver/i2c.h"                        /* Mismo driver I2C que usa board_display.c */
#include "esp_log.h"                           /* Mensajes al monitor */
#include "esp_rom_sys.h"                       /* esp_rom_delay_us */

static const char *TAG = "eload";              /* Etiqueta de los mensajes */

/* ------------------------------------------------------------------ */
/*  Hardware y calibración (ajústalo a tu esquemático)                */
/* ------------------------------------------------------------------ */
#define I2C_PORT        0                      /* El bus que ya inicializó board_display.c */
#define ADS1115_ADDR    0x48                   /* ADDR a GND */
#define MCP4725_ADDR    0x60                   /* A0 a GND (algunos módulos usan 0x62) */
#define I2C_TIMEOUT     pdMS_TO_TICKS(20)

#define ADC_FS_VOLTS    4.096f                 /* Escala del ADS1115 (PGA = ±4.096 V) */
#define V_DIVIDER       11.0f                  /* Divisor de voltaje: 100k / 10k -> 30 V se ven como 2.73 V */
#define I_VOLTS_PER_AMP 1.0f                   /* Sensado de corriente: shunt 0.1 Ω x ganancia 10 = 1 V por A */
#define DAC_VREF        3.3f                   /* El MCP4725 usa su alimentación (3.3 V) como referencia */
#define DAC_VOLTS_PER_A 1.0f                   /* Referencia del op-amp: 1 V en el DAC = 1 A en el MOSFET */
#define NTC_BETA        3950.0f                /* NTC 10k, B = 3950 */

#define LOOP_HZ         50                     /* Veces por segundo que corre el control */

/* ------------------------------------------------------------------ */
/*  Estado                                                            */
/* ------------------------------------------------------------------ */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED; /* Protege s_st y la configuración */
static eload_status_t s_st;                    /* Estado que ve la pantalla */
static eload_mode_t s_mode = ELOAD_MODE_CC;    /* Modo actual */
static float s_value[ELOAD_MODE_COUNT] = { 0.50f, 5.00f, 10.0f, 5.0f }; /* A, V, Ω, W */
static float s_cutoff = 0.0f;                  /* Voltaje de corte (0 = sin corte) */
static bool s_hw = false;                      /* true = ADS1115 y MCP4725 encontrados */
static float s_acc_s = 0;                      /* Fracción de segundo acumulada */

/* ---- Simulación: fuente de 12 V con 0.4 Ω de resistencia interna ---- */
static float s_sim_i = 0, s_sim_t = 25.0f;

/* ------------------------------------------------------------------ */
/*  ADS1115 y MCP4725                                                 */
/* ------------------------------------------------------------------ */
static bool probe(uint8_t addr)                /* ¿Responde algo en esta dirección? */
{
    uint8_t dummy = 0;
    return i2c_master_read_from_device(I2C_PORT, addr, &dummy, 1, I2C_TIMEOUT) == ESP_OK;
}

static bool ads_read(int ch, float *volts)     /* Lee un canal (una sola conversión, 860 muestras/s) */
{
    /* Config: OS=1 (empieza), MUX=1xx (canal contra GND), PGA=001 (±4.096 V), MODE=1 (una vez),
       DR=111 (860 SPS), comparador apagado */
    const uint16_t cfg = 0x8000 | ((4 + ch) << 12) | (1 << 9) | (1 << 8) | (7 << 5) | 0x0003;
    uint8_t w[3] = { 0x01, cfg >> 8, cfg & 0xFF };
    if (i2c_master_write_to_device(I2C_PORT, ADS1115_ADDR, w, 3, I2C_TIMEOUT) != ESP_OK) return false;
    esp_rom_delay_us(1400);                    /* Una conversión tarda ~1.2 ms (espera activa corta) */
    uint8_t reg = 0x00, r[2];
    if (i2c_master_write_read_device(I2C_PORT, ADS1115_ADDR, &reg, 1, r, 2, I2C_TIMEOUT) != ESP_OK) return false;
    const int16_t raw = (int16_t)((r[0] << 8) | r[1]);
    *volts = raw * ADC_FS_VOLTS / 32768.0f;
    return true;
}

static bool dac_write(float volts)             /* Escribe el DAC (modo rápido, 12 bits) */
{
    if (volts < 0) volts = 0;
    if (volts > DAC_VREF) volts = DAC_VREF;
    const uint16_t code = (uint16_t)(volts / DAC_VREF * 4095.0f + 0.5f);
    uint8_t w[2] = { (code >> 8) & 0x0F, code & 0xFF };
    return i2c_master_write_to_device(I2C_PORT, MCP4725_ADDR, w, 2, I2C_TIMEOUT) == ESP_OK;
}

static float ntc_celsius(float v)              /* Voltaje del divisor de la NTC -> °C */
{
    if (v <= 0.01f || v >= 3.29f) return 25.0f; /* Sin NTC conectada: se asume 25 °C */
    const float r = 10000.0f * v / (3.3f - v); /* Resistencia de la NTC */
    return 1.0f / (logf(r / 10000.0f) / NTC_BETA + 1.0f / 298.15f) - 273.15f;
}

/* ------------------------------------------------------------------ */
/*  Lazo de control                                                   */
/* ------------------------------------------------------------------ */
static void trip(eload_fault_t f)              /* Apaga por una falla (se llama con el candado tomado) */
{
    if (!s_st.on) return;                      /* Solo cuenta si estaba encendida */
    s_st.on = false;
    s_st.fault = f;
}

static void control_task(void *arg)
{
    (void)arg;
    const float dt = 1.0f / LOOP_HZ;
    float i_cv = 0;                            /* Integrador del modo CV */
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(1000 / LOOP_HZ));

        /* 1) Medir */
        float v = 0, i = 0, t = 25.0f;
        bool ok = true;
        if (s_hw) {
            float a0, a1, a2;
            ok = ads_read(0, &a0) && ads_read(1, &a1) && ads_read(2, &a2);
            v = a0 * V_DIVIDER;
            i = a1 / I_VOLTS_PER_AMP;
            t = ntc_celsius(a2);
            if (v < 0) v = 0;
            if (i < 0) i = 0;
        } else {                               /* Simulación */
            v = 12.0f - 0.4f * s_sim_i;        /* Fuente de 12 V que "cae" con la corriente */
            i = s_sim_i;
            t = s_sim_t;
        }

        taskENTER_CRITICAL(&s_lock);
        const eload_mode_t mode = s_mode;
        const float set = s_value[mode], cutoff = s_cutoff;
        bool on = s_st.on;
        taskEXIT_CRITICAL(&s_lock);

        /* 2) Calcular la corriente según el modo */
        float target = 0;
        if (on) {
            switch (mode) {
                case ELOAD_MODE_CC: target = set; break;
                case ELOAD_MODE_CR: target = (set > 0.1f) ? v / set : 0; break;
                case ELOAD_MODE_CP: target = (v > 0.5f) ? set / v : 0; break;
                case ELOAD_MODE_CV:            /* Si el voltaje está arriba del valor, jala más corriente */
                    i_cv += (v - set) * 0.8f * dt * 10.0f;
                    if (i_cv < 0) i_cv = 0;
                    target = i_cv;
                    break;
                default: break;
            }
            if (v > 0.5f && target > ELOAD_P_MAX / v) target = ELOAD_P_MAX / v; /* Límite de potencia */
            if (target > ELOAD_I_MAX) target = ELOAD_I_MAX;
            if (mode == ELOAD_MODE_CV && i_cv > target) i_cv = target; /* Evita que el integrador se dispare */
        } else {
            i_cv = 0;
        }

        /* 3) Protecciones */
        taskENTER_CRITICAL(&s_lock);
        const eload_fault_t before = s_st.fault;
        if (!ok)                                 trip(ELOAD_FAULT_HW);
        else if (v > ELOAD_V_MAX)                trip(ELOAD_FAULT_OVERVOLT);
        else if (i > ELOAD_I_MAX * 1.05f)        trip(ELOAD_FAULT_OVERCURRENT);
        else if (v * i > ELOAD_P_MAX * 1.05f)    trip(ELOAD_FAULT_OVERPOWER);
        else if (t > ELOAD_T_MAX)                trip(ELOAD_FAULT_OVERTEMP);
        else if (s_st.on && cutoff > 0 && v < cutoff) trip(ELOAD_FAULT_CUTOFF);
        if (!s_st.on) target = 0;

        /* 4) Acumular y publicar */
        if (s_st.on) {
            s_st.amp_hours += i * dt / 3600.0f;
            s_st.watt_hours += v * i * dt / 3600.0f;
            s_acc_s += dt;
            if (s_acc_s >= 1.0f) { s_acc_s -= 1.0f; s_st.seconds++; }
        }
        s_st.volts = v; s_st.amps = i; s_st.watts = v * i; s_st.temp_c = t;
        s_st.i_target = target;
        s_st.simulated = !s_hw;
        const eload_fault_t after = s_st.fault;
        taskEXIT_CRITICAL(&s_lock);
        if (after != before && after != ELOAD_FAULT_NONE) {   /* El mensaje se escribe fuera del candado */
            ESP_LOGW(TAG, "Apagada: %s", eload_fault_text(after));
        }

        /* 5) Mandar la corriente al hardware */
        if (s_hw) {
            dac_write(target * DAC_VOLTS_PER_A);
        } else {                               /* Simulación: la corriente sigue a la referencia con retardo */
            s_sim_i += (target - s_sim_i) * 0.25f;
            s_sim_t += ((25.0f + (12.0f - 0.4f * s_sim_i) * s_sim_i * 0.9f) - s_sim_t) * 0.01f; /* Se calienta */
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Público                                                           */
/* ------------------------------------------------------------------ */
void eload_init(void)
{
    memset(&s_st, 0, sizeof(s_st));
    s_hw = probe(ADS1115_ADDR) && probe(MCP4725_ADDR);
    if (s_hw) {
        dac_write(0);                          /* Arranca sin jalar corriente */
        ESP_LOGI(TAG, "ADS1115 y MCP4725 encontrados: modo real");
    } else {
        ESP_LOGW(TAG, "Sin ADS1115/MCP4725: modo simulacion");
    }
    s_st.simulated = !s_hw;
    xTaskCreatePinnedToCore(control_task, "eload", 4096, NULL, 5, NULL, 0);
}

void eload_set_mode(eload_mode_t mode)
{
    if (mode >= ELOAD_MODE_COUNT) return;
    taskENTER_CRITICAL(&s_lock);
    s_mode = mode;
    s_st.on = false;                           /* Cambiar de modo con la carga prendida es peligroso */
    taskEXIT_CRITICAL(&s_lock);
}

eload_mode_t eload_get_mode(void) { return s_mode; }

void eload_set_value(eload_mode_t mode, float value)
{
    static const float maxv[ELOAD_MODE_COUNT] = { ELOAD_I_MAX, ELOAD_V_MAX, 1000.0f, ELOAD_P_MAX };
    static const float minv[ELOAD_MODE_COUNT] = { 0.0f, 0.5f, 0.5f, 0.0f };
    if (mode >= ELOAD_MODE_COUNT) return;
    if (value < minv[mode]) value = minv[mode];
    if (value > maxv[mode]) value = maxv[mode];
    taskENTER_CRITICAL(&s_lock);
    s_value[mode] = value;
    taskEXIT_CRITICAL(&s_lock);
}

float eload_get_value(eload_mode_t mode) { return (mode < ELOAD_MODE_COUNT) ? s_value[mode] : 0; }

void eload_set_cutoff(float volts)
{
    if (volts < 0) volts = 0;
    if (volts > ELOAD_V_MAX) volts = ELOAD_V_MAX;
    taskENTER_CRITICAL(&s_lock);
    s_cutoff = volts;
    taskEXIT_CRITICAL(&s_lock);
}

float eload_get_cutoff(void) { return s_cutoff; }

void eload_set_on(bool on)
{
    taskENTER_CRITICAL(&s_lock);
    s_st.on = on;
    if (on) s_st.fault = ELOAD_FAULT_NONE;     /* Encender borra la falla anterior */
    taskEXIT_CRITICAL(&s_lock);
}

void eload_reset_counters(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_st.amp_hours = s_st.watt_hours = 0;
    s_st.seconds = 0;
    s_acc_s = 0;
    taskEXIT_CRITICAL(&s_lock);
}

void eload_get_status(eload_status_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    *out = s_st;
    taskEXIT_CRITICAL(&s_lock);
}

const char *eload_fault_text(eload_fault_t f)
{
    switch (f) {
        case ELOAD_FAULT_OVERVOLT:    return "Sobrevoltaje";
        case ELOAD_FAULT_OVERCURRENT: return "Sobrecorriente";
        case ELOAD_FAULT_OVERPOWER:   return "Exceso de potencia";
        case ELOAD_FAULT_OVERTEMP:    return "Disipador muy caliente";
        case ELOAD_FAULT_CUTOFF:      return "Llego al voltaje de corte";
        case ELOAD_FAULT_HW:          return "Sin comunicacion con el hardware";
        default:                      return "";
    }
}

const char *eload_mode_unit(eload_mode_t m)
{
    static const char *u[ELOAD_MODE_COUNT] = { "A", "V", "ohm", "W" };
    return (m < ELOAD_MODE_COUNT) ? u[m] : "";
}
