/**
 * @file    speedsens.c
 * @brief   Capteurs de vitesse optiques (voir speedsens.h). C pur.
 */
#include "speedsens.h"

#define TWO_PI_F 6.28318531f

/**
 * @brief  Compte et date un front du capteur, en ignorant les rebonds (moins de 300 us).
 * Appel : interruption EXTI
 */
void spd_edge(spd_chan_t *c, uint32_t now, uint32_t min_cycles)
{
  uint32_t dt = now - c->last;
  if (c->count > 0u && dt < min_cycles) return;     /* rebond */
  if (c->count > 0u) { c->dt2 = c->dt1; c->dt1 = dt; }
  c->last = now;
  c->count++;
}

/**
 * @brief  Calcule la vitesse de la roue a partir du temps entre deux fronts.
 * Appel : ControlTask
 */
float spd_rate(const spd_chan_t *c, uint32_t now, float cycles_per_s, int counts_per_rev, float timeout_s)
{
  uint32_t n = c->count, last = c->last, d1 = c->dt1, d2 = c->dt2;
  if (n < 3u || d1 == 0u || d2 == 0u || counts_per_rev <= 0) return 0.0f;
  float elapsed = (float)(now - last);
  if (elapsed > timeout_s * cycles_per_s) return 0.0f;
  float t = 0.5f * ((float)d1 + (float)d2);          /* moyenne : le disque n'est pas a 50 % */
  if (elapsed > t) t = elapsed;                      /* ralentit : borne superieure de la vitesse */
  return (TWO_PI_F / (float)counts_per_rev) * cycles_per_s / t;
}

/**
 * @brief  Recale lentement la vitesse par volt du modele.
 * Appel : ControlTask
 */
int spd_adapt(float *alpha, float w_meas_abs, float w_est, float theta_dot,
              float w_min, float thd_max, float dt, float tau, float lo, float hi)
{
  float we = (w_est >= 0.0f) ? w_est : -w_est;
  float td = (theta_dot >= 0.0f) ? theta_dot : -theta_dot;
  if (we < w_min || td > thd_max || w_meas_abs <= 0.0f) return 0;
  float a = *alpha * (1.0f + (dt / tau) * (w_meas_abs / we - 1.0f));
  if (a < lo) a = lo;
  if (a > hi) a = hi;
  *alpha = a;
  return 1;
}

/**
 * @brief  Place l'odometrie d'une roue a un angle de depart.
 * Appel : ControlTask
 */
void odo_reset(odo_wheel_t *o, float phi0)
{
  o->phi = phi0;
  o->dir = 0;
}

/**
 * @brief  Ajoute les fronts du cycle a l'angle de la roue, avec le sens donne par la vitesse
 *         estimee.
 * Appel : ControlTask
 */
void odo_add(odo_wheel_t *o, uint32_t edges, float w_est, float w_dir_min, float rad_per_edge)
{
  if (w_est > w_dir_min)       o->dir = 1;
  else if (w_est < -w_dir_min) o->dir = -1;
  else if (o->dir == 0)        o->dir = (w_est >= 0.0f) ? 1 : -1;
  o->phi += (float)o->dir * (float)edges * rad_per_edge;
}
