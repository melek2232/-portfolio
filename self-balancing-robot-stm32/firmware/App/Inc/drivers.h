/**
 * @file    drivers.h
 * @brief   Encodeurs (TIM5 / TIM3 en mode encodeur) et pont H (TIM2 PWM + GPIO).
 */
#ifndef DRIVERS_H
#define DRIVERS_H

#include <stdint.h>

typedef enum { WHEEL_L = 0, WHEEL_R = 1 } wheel_t;

/* ---- Encodeurs ---- */
void    encoders_init(void);
/* Nouveaux fronts depuis l'appel precedent (signe corrige par ENC_x_SIGN). */
int32_t encoder_delta(wheel_t w);

/* ---- Pont H ---- */
void  motors_init(void);
/* Voie du pont H : A = TIM2 CH1 (PA15) + PD14/PA3, B = TIM2 CH3 (PA2) + PA4/PB2 */
typedef enum { MOTOR_CH_A = 0, MOTOR_CH_B = 1 } motor_ch_t;
/* Applique une tension moyenne (V) sur une voie, compte tenu de la tension batterie,
 * en ajoutant la compensation de zone morte deadband (V). */
void  motor_set_voltage(motor_ch_t ch, float volts, float vbat, float deadband);
void  motors_coast(void);     /* roues libres                            */
void  motors_enable(int on);  /* broche STBY du TB6612                   */

#endif
