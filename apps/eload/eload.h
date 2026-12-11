/*
 * eload.h
 * Control de la carga electrónica (30 V, 3 A) desde el ESP32-S3.
 *
 * Hardware (por el bus I2C de la pantalla: SDA = GPIO8, SCL = GPIO9):
 *   ADS1115 (dirección 0x48): ADC de 16 bits
 *       A0 = voltaje de la entrada (con divisor)
 *       A1 = corriente (voltaje del shunt amplificado)
 *       A2 = temperatura del disipador (NTC 10k a GND, 10k a 3.3 V)
 *   MCP4725 (dirección 0x60): DAC de 12 bits -> referencia de corriente del op-amp que maneja el MOSFET
 *
 * Si no encuentra el ADS1115 y el MCP4725, trabaja en MODO SIMULACIÓN
 * (una fuente virtual de 12 V) para probar la interfaz sin hardware.
 *
 * Todos los modos se resuelven calculando la corriente que debe jalar la carga:
 *   CC: I = valor        CR: I = V / R        CP: I = P / V
 *   CV: ajusta I poco a poco hasta que el voltaje baje al valor pedido
 * El hardware solo necesita el lazo de corriente (op-amp + MOSFET + shunt).
 */

#pragma once                                   /* Evita inclusiones dobles */

#include <stdbool.h>                           /* bool */
#include <stdint.h>                            /* uint32_t */

/* ---- Límites de la carga (ajústalos a tu diseño) ---- */
#define ELOAD_V_MAX      30.0f                 /* Voltaje máximo de entrada (V) */
#define ELOAD_I_MAX      3.0f                  /* Corriente máxima (A) */
#define ELOAD_P_MAX      60.0f                 /* Potencia máxima que aguanta el disipador (W) */
#define ELOAD_T_MAX      75.0f                 /* Temperatura máxima del disipador (°C) */

typedef enum {
    ELOAD_MODE_CC = 0,                         /* Corriente constante (A) */
    ELOAD_MODE_CV,                             /* Voltaje constante (V) */
    ELOAD_MODE_CR,                             /* Resistencia constante (Ω) */
    ELOAD_MODE_CP,                             /* Potencia constante (W) */
    ELOAD_MODE_COUNT
} eload_mode_t;

typedef enum {
    ELOAD_FAULT_NONE = 0,                      /* Todo bien */
    ELOAD_FAULT_OVERVOLT,                      /* Más de ELOAD_V_MAX */
    ELOAD_FAULT_OVERCURRENT,                   /* Más de ELOAD_I_MAX (+5 %) */
    ELOAD_FAULT_OVERPOWER,                     /* Más de ELOAD_P_MAX */
    ELOAD_FAULT_OVERTEMP,                      /* Disipador muy caliente */
    ELOAD_FAULT_CUTOFF,                        /* Llegó al voltaje de corte (prueba de baterías) */
    ELOAD_FAULT_HW,                            /* Se perdió la comunicación con el hardware */
} eload_fault_t;

typedef struct {                               /* Lo que la pantalla muestra */
    float volts, amps, watts, temp_c;          /* Medidas actuales */
    float amp_hours, watt_hours;               /* Acumulados mientras está encendida */
    uint32_t seconds;                          /* Tiempo encendida */
    float i_target;                            /* Corriente que se le pide al hardware */
    bool on;                                   /* ¿Está jalando corriente? */
    bool simulated;                            /* true = sin hardware (simulación) */
    eload_fault_t fault;                       /* Última falla (apaga la carga) */
} eload_status_t;

void eload_init(void);                         /* Busca el hardware y arranca la tarea de control */

void eload_set_mode(eload_mode_t mode);        /* Cambia el modo (apaga la carga por seguridad) */
eload_mode_t eload_get_mode(void);
void eload_set_value(eload_mode_t mode, float value); /* Valor de cada modo (A, V, Ω o W) */
float eload_get_value(eload_mode_t mode);
void eload_set_cutoff(float volts);            /* Voltaje de corte (0 = sin corte) */
float eload_get_cutoff(void);

void eload_set_on(bool on);                    /* Enciende / apaga (al encender borra la falla) */
void eload_reset_counters(void);               /* Pone en cero Ah, Wh y tiempo */
void eload_get_status(eload_status_t *out);    /* Copia del estado (seguro desde cualquier tarea) */

const char *eload_fault_text(eload_fault_t f); /* "Sobrevoltaje", ... */
const char *eload_mode_unit(eload_mode_t m);   /* "A", "V", "Ω", "W" */
