/**
 * @file    kalman.h
 * @brief   Filtre de Kalman a 2 etats : angle de tangage et biais du gyroscope.
 *
 *   Etat  : X = [theta, b]
 *   Modele: theta(k+1) = theta(k) + Ts * (gyro(k) - b(k)) ;  b(k+1) = b(k)
 *   Mesure: z = theta_acc = theta + bruit
 */
#ifndef KALMAN_H
#define KALMAN_H

typedef struct {
  float angle;     /* rad   */
  float bias;      /* rad/s */
  float rate;      /* rad/s, gyro - biais */
  float P[2][2];
  float q_angle, q_bias, r_measure;
} kalman_t;

void  kalman_init(kalman_t *kf, float angle0, float bias0, float q_angle, float q_bias, float r);
float kalman_update(kalman_t *kf, float acc_angle, float gyro_rate, float dt);

#endif
