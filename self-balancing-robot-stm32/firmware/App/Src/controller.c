/**
 * @file    controller.c
 * @brief   Loi de commande : PID d'angle + PI de vitesse (voir controller.h), lacet, limites
 *          de courant et observateur. C pur, teste sur PC (tools/verify_firmware.py).
 */
#include <math.h>
#include <stdbool.h>
#include "controller.h"
#include "app_config.h"

/**
 * @brief  Borne une valeur entre un minimum et un maximum.
 * Appel : partout
 */
float ctrl_clampf(float v, float lo, float hi)
{
  return v < lo ? lo : (v > hi ? hi : v);
}

/**
 * @brief  Remplit les gains par defaut de model_gains.h.
 * Appel : verification sur PC
 */
void ctrl_default_gains(ctrl_gains_t *K)
{
  K->kp = PID_KP;          K->ki = PID_KI;          K->kd = PID_KD;
  K->kp_v = PID_KP_V;      K->ki_v = PID_KI_V;
  K->kp_psi = PID_KP_PSI;  K->kd_psi = PID_KD_PSI;
  K->u_v_max = PID_U_V_MAX;
}

/**
 * @brief  Convertit le tableau de 8 gains en structure.
 * Appel : ControlTask
 */
void ctrl_gains_from_array(ctrl_gains_t *K, const float k[CTRL_N_GAINS])
{
  K->kp = k[0];      K->ki = k[1];      K->kd = k[2];
  K->kp_v = k[3];    K->ki_v = k[4];
  K->kp_psi = k[5];  K->kd_psi = k[6];
  K->u_v_max = k[7];
}

/**
 * @brief  Convertit la structure de gains en tableau.
 * Appel : verification sur PC
 */
void ctrl_gains_to_array(const ctrl_gains_t *K, float k[CTRL_N_GAINS])
{
  k[0] = K->kp;      k[1] = K->ki;      k[2] = K->kd;
  k[3] = K->kp_v;    k[4] = K->ki_v;
  k[5] = K->kp_psi;  k[6] = K->kd_psi;
  k[7] = K->u_v_max;
}

/**
 * @brief  Demarrage sans a-coup : les references prennent l'etat actuel, l'integrale est mise
 *         a zero.
 * Appel : ControlTask, entree en BALANCE
 */
void ctrl_start(ctrl_ref_t *ref, float x, float psi)
{
  ref->x_ref = x;
  ref->psi_ref = psi;
  ref->v_ref = 0.0f;
  ref->i_th = 0.0f;
  ref->u_v = 0.0f;
}

/**
 * @brief  Fait avancer les consignes : rampe de vitesse, puis position et cap de reference.
 * Appel : ControlTask
 */
void ctrl_update_refs(ctrl_ref_t *ref, float dt)
{
  float dv = ctrl_clampf(ref->v_cmd - ref->v_ref, -V_REF_SLEW * dt, V_REF_SLEW * dt);
  ref->v_ref += dv;
  ref->x_ref += ref->v_ref * dt;
  ref->psi_ref += ref->yaw_rate_ref * dt;
}

/**
 * @brief  Calcule les tensions gauche et droite : PID d'angle, PI de vitesse, PD de cap,
 *         limites, anti-saturation.
 * Appel : ControlTask
 */
void ctrl_compute(const ctrl_gains_t *K, ctrl_ref_t *ref, const ctrl_state_t *s,
                  float vmax, float dt, float *uL, float *uR)
{
  /* anti-emballement : apres une grosse poussee, la reference suit le robot */
  float ex = s->x - ref->x_ref;
  if (ex > POS_ERR_MAX_M)  { ref->x_ref = s->x - POS_ERR_MAX_M; ex = POS_ERR_MAX_M; }
  if (ex < -POS_ERR_MAX_M) { ref->x_ref = s->x + POS_ERR_MAX_M; ex = -POS_ERR_MAX_M; }

  /* boucle de vitesse : PI (l'integrale de l'erreur de vitesse est x - x_ref) */
  float uvmax = ctrl_clampf(K->u_v_max, 0.0f, PID_U_V_LIMIT);
  float u_v = ctrl_clampf(K->kp_v * (s->x_dot - ref->v_ref) + K->ki_v * ex, -uvmax, uvmax);
  ref->u_v = u_v;

  /* boucle d'angle : PID, consigne 0 (derivee = vitesse du gyroscope) */
  float e = s->theta;
  float u = K->kp * e + K->ki * ref->i_th + K->kd * s->theta_dot + u_v;

  /* lacet : PD sur le cap, la difference de tension fait tourner. Si le robot a
   * ete tourne de plus de PSI_ERR_MAX_RAD (poussee, glissement, saturation), la
   * consigne suit le robot : il garde son nouveau cap au lieu de faire demi-tour. */
  float epsi = ref->psi_ref - s->psi;
  if (epsi > PSI_ERR_MAX_RAD)  { ref->psi_ref = s->psi + PSI_ERR_MAX_RAD; epsi = PSI_ERR_MAX_RAD; }
  if (epsi < -PSI_ERR_MAX_RAD) { ref->psi_ref = s->psi - PSI_ERR_MAX_RAD; epsi = -PSI_ERR_MAX_RAD; }
  float du = K->kp_psi * epsi + K->kd_psi * (ref->yaw_rate_ref - s->psi_dot);
  float l = u - du, r = u + du;

  /* limite de courant : |V - Ke*w| <= R*Imax */
  const float lim = MOTOR_R_OHM * MOTOR_I_MAX_A;
  l = ctrl_clampf(l, MOTOR_KE * s->wL - lim, MOTOR_KE * s->wL + lim);
  r = ctrl_clampf(r, MOTOR_KE * s->wR - lim, MOTOR_KE * s->wR + lim);

  /* tension disponible */
  if (vmax > MOTOR_V_MAX) vmax = MOTOR_V_MAX;
  if (vmax < 0.0f) vmax = 0.0f;
  *uL = ctrl_clampf(l, -vmax, vmax);
  *uR = ctrl_clampf(r, -vmax, vmax);

  /* integrale d'angle : pas d'integration si la sortie sature dans le meme sens
   * (anti-emballement), et contribution limitee a +-PID_I_MAX_V */
  float u_out = 0.5f * (*uL + *uR);
  bool saturated = fabsf(u_out - u) > 1e-3f && (u - u_out) * e > 0.0f;
  if (!saturated) ref->i_th += e * dt;
  if (fabsf(K->ki) > 1e-6f) {
    float imax = PID_I_MAX_V / fabsf(K->ki);
    ref->i_th = ctrl_clampf(ref->i_th, -imax, imax);
  } else {
    ref->i_th = 0.0f;
  }
}

/**
 * @brief  Remet a zero la position et la vitesse estimees.
 * Appel : ControlTask
 */
void observer_reset(observer_t *o)
{
  o->x = 0.0f;
  o->x_dot = 0.0f;
}

/**
 * @brief  Predit la position et la vitesse avec le modele discret du robot.
 * Appel : ControlTask
 */
void observer_step(observer_t *o, float theta, float theta_dot, float u)
{
  static const float A0[4] = OBS_A0;
  static const float A1[4] = OBS_A1;
  float z0 = o->x, z1 = o->x_dot;
  o->x     = A0[0] * z0 + A0[1] * z1 + A0[2] * theta + A0[3] * theta_dot + OBS_B0 * u;
  o->x_dot = A1[0] * z0 + A1[1] * z1 + A1[2] * theta + A1[3] * theta_dot + OBS_B1 * u;
}

/**
 * @brief  Corrige la prediction avec la position mesuree par les capteurs de roue.
 * Appel : ControlTask
 */
void observer_correct(observer_t *o, float x_meas, float lx, float lv, float dt)
{
  float e = x_meas - o->x;
  o->x     += lx * e * dt;
  o->x_dot += lv * e * dt;
}

/**
 * @brief  Donne la vitesse de retour vers le point de depart, proportionnelle a la distance et
 *         bornee.
 * Appel : ControlTask
 */
float ctrl_home_speed(float x_home, float x, float gain, float vmax)
{
  return ctrl_clampf(gain * (x_home - x), -vmax, vmax);
}

/* ------------------------------------------------------------------ */
/* Coherence gyroscope / accelerometre                                */
/* ------------------------------------------------------------------ */
#define IMUCHK_MIN_ROT   0.35f    /* rad (20 deg) de rotation pour conclure   */
#define IMUCHK_MAX_T     3.0f     /* s : au-dela on recommence (derive, bruit) */
#define IMUCHK_ALPHA     0.1f     /* filtre de l'angle accelerometre (~3 Hz)   */

/**
 * @brief  Remet a zero le controle de coherence gyroscope / accelerometre.
 * Appel : ControlTask
 */
void imucheck_reset(imucheck_t *c)
{
  c->th_f = 0.0f; c->th_start = 0.0f; c->gyro_int = 0.0f; c->t = 0.0f;
  c->primed = 0; c->bad_count = 0; c->status = 0;
}

/**
 * @brief  Compare la rotation du gyroscope a celle de l'accelerometre et detecte une
 *         orientation inversee.
 * Appel : ControlTask, moteurs coupes
 */
int imucheck_step(imucheck_t *c, float gyro, float theta_acc, float dt)
{
  if (!c->primed) {
    c->th_f = theta_acc; c->th_start = theta_acc; c->gyro_int = 0.0f; c->t = 0.0f;
    c->primed = 1;
    return c->status;
  }
  c->th_f += IMUCHK_ALPHA * (theta_acc - c->th_f);
  c->gyro_int += gyro * dt;
  c->t += dt;
  if (fabsf(c->gyro_int) >= IMUCHK_MIN_ROT) {
    float d_acc = c->th_f - c->th_start;
    if (fabsf(d_acc) > 0.5f * fabsf(c->gyro_int)) {     /* l'accelerometre a vu le mouvement */
      if ((d_acc > 0.0f) == (c->gyro_int > 0.0f)) { c->status = 1; c->bad_count = 0; }
      else if (++c->bad_count >= 2) c->status = -1;       /* deux mouvements contradictoires */
    }
    c->th_start = c->th_f; c->gyro_int = 0.0f; c->t = 0.0f;
  } else if (c->t > IMUCHK_MAX_T) {
    c->th_start = c->th_f; c->gyro_int = 0.0f; c->t = 0.0f;
  }
  return c->status;
}
