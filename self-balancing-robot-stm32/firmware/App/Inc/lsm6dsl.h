/**
 * @file    lsm6dsl.h
 * @brief   Driver minimal de l'IMU LSM6DSL (I2C2, adresse 0xD4) de la B-L4S5I-IOT01A.
 */
#ifndef LSM6DSL_H
#define LSM6DSL_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
  float acc[3];   /* m/s^2, axes du capteur */
  float gyro[3];  /* rad/s, axes du capteur */
} imu_sample_t;

/* Configure 416 Hz, +-4 g, +-500 dps. Renvoie false si WHO_AM_I != 0x6A. */
bool lsm6dsl_init(void);

/* Lecture des 12 octets gyro+accel par interruption ; la tache appelante
 * est bloquee (notification) jusqu'a la fin du transfert, timeout 2 ms. */
bool lsm6dsl_read(imu_sample_t *out);

#endif
