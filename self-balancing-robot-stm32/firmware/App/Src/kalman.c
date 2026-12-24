/**
 * @file    kalman.c
 * @brief   Kalman angle + biais gyro (meme algorithme que tools/model.py).
 *
 *   prediction : angle += dt.(gyro - biais)          P = F.P.F' + Q.dt
 *   correction : y = angle_accel - angle             K = P.H'/(P00 + R)
 *                angle += K0.y ; biais += K1.y       P = (I - K.H).P
 * R grand : on croit surtout le gyroscope ; R petit : on suit l'accelerometre bruite.
 */
#include "kalman.h"

/**
 * @brief  Initialise l'angle, le biais, la covariance et les bruits du filtre.
 * Appel : ControlTask, calibration
 */
void kalman_init(kalman_t *kf, float angle0, float bias0, float q_angle, float q_bias, float r)
{
  kf->angle = angle0;
  kf->bias = bias0;
  kf->rate = 0.0f;
  kf->P[0][0] = 1e-3f; kf->P[0][1] = 0.0f;
  kf->P[1][0] = 0.0f;  kf->P[1][1] = 1e-3f;
  kf->q_angle = q_angle;
  kf->q_bias = q_bias;
  kf->r_measure = r;
}

/**
 * @brief  Une etape du filtre : prediction par le gyroscope, correction par l'accelerometre.
 * Appel : ControlTask
 */
float kalman_update(kalman_t *kf, float acc_angle, float gyro_rate, float dt)
{
  /* 1. Prediction : integration du gyro corrige du biais */
  kf->rate = gyro_rate - kf->bias;
  kf->angle += dt * kf->rate;

  /* P = F P F' + Q dt,  F = [1 -dt; 0 1] */
  kf->P[0][0] += dt * (dt * kf->P[1][1] - kf->P[0][1] - kf->P[1][0] + kf->q_angle);
  kf->P[0][1] -= dt * kf->P[1][1];
  kf->P[1][0] -= dt * kf->P[1][1];
  kf->P[1][1] += kf->q_bias * dt;

  /* 2. Correction par l'angle accelerometre, H = [1 0] */
  float S  = kf->P[0][0] + kf->r_measure;
  float K0 = kf->P[0][0] / S;
  float K1 = kf->P[1][0] / S;
  float y  = acc_angle - kf->angle;
  kf->angle += K0 * y;
  kf->bias  += K1 * y;

  float P00 = kf->P[0][0], P01 = kf->P[0][1];
  kf->P[0][0] -= K0 * P00;
  kf->P[0][1] -= K0 * P01;
  kf->P[1][0] -= K1 * P00;
  kf->P[1][1] -= K1 * P01;

  kf->rate = gyro_rate - kf->bias;
  return kf->angle;
}
