/**
 * @file    config.c
 * @brief   Reglages modifiables (defauts, CRC, validation, apprentissage de
 *          l'orientation de la carte). C pur, teste sur PC.
 */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "config.h"
#include "app_config.h"

typedef char cfg_size_must_be_64[(sizeof(app_cfg_t) == 64u) ? 1 : -1];

static void default_gains(float k[6])
{
  k[0] = LQR_K_X;   k[1] = LQR_K_XD;
  k[2] = LQR_K_TH;  k[3] = LQR_K_THD;
  k[4] = YAW_K_PSI; k[5] = YAW_K_PSID;
}

uint32_t cfg_gains_id(void)
{
  float k[6];
  default_gains(k);
  return cfg_crc32(k, (uint32_t)sizeof(k));
}

bool cfg_refresh_gains(app_cfg_t *c)
{
  uint32_t id = cfg_gains_id();
  if (c->gains_id == id) return false;
  default_gains(c->k);
  c->gains_id = id;
  cfg_seal(c);
  return true;
}

void cfg_defaults(app_cfg_t *c)
{
  memset(c, 0, sizeof(*c));
  default_gains(c->k);
  c->gains_id = cfg_gains_id();
  c->angle_offset    = ANGLE_OFFSET_RAD;
  c->deadband        = MOTOR_DEADBAND_V;
  c->acc_fwd_axis    = IMU_ACC_FWD_AXIS;    c->acc_fwd_sign    = (int8_t)IMU_ACC_FWD_SIGN;
  c->acc_up_axis     = IMU_ACC_UP_AXIS;     c->acc_up_sign     = (int8_t)IMU_ACC_UP_SIGN;
  c->gyro_pitch_axis = IMU_GYRO_PITCH_AXIS; c->gyro_pitch_sign = (int8_t)IMU_GYRO_PITCH_SIGN;
  c->gyro_yaw_axis   = IMU_GYRO_YAW_AXIS;   c->gyro_yaw_sign   = (int8_t)IMU_GYRO_YAW_SIGN;
  c->motor_l_sign    = MOTOR_L_SIGN;
  c->motor_r_sign    = MOTOR_R_SIGN;
  c->motor_swap      = 0;
  c->vbat_mode       = USE_VBAT_ADC;
  c->spd_scale       = 1.0f;
  cfg_seal(c);
}

uint32_t cfg_crc32(const void *data, uint32_t len)
{
  const uint8_t *p = (const uint8_t *)data;
  uint32_t crc = 0xFFFFFFFFu;
  while (len--) {
    crc ^= *p++;
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

void cfg_seal(app_cfg_t *c)
{
  c->magic = CFG_MAGIC;
  c->version = CFG_VERSION;
  c->size = (uint16_t)sizeof(app_cfg_t);
  c->crc = cfg_crc32(c, (uint32_t)offsetof(app_cfg_t, crc));
}

static bool axis_ok(int8_t a)  { return a >= 0 && a <= 2; }
static bool sign_ok(int8_t s)  { return s == 1 || s == -1; }
static bool finite_ok(float v) { return isfinite(v) && fabsf(v) < 1000.0f; }

bool cfg_valid(const app_cfg_t *c)
{
  if (c->magic != CFG_MAGIC || c->version != CFG_VERSION || c->size != sizeof(app_cfg_t)) return false;
  if (c->crc != cfg_crc32(c, (uint32_t)offsetof(app_cfg_t, crc))) return false;
  for (int i = 0; i < 6; i++) if (!finite_ok(c->k[i])) return false;
  if (!finite_ok(c->angle_offset) || fabsf(c->angle_offset) > 0.5f) return false;
  if (!finite_ok(c->deadband) || c->deadband < 0.0f || c->deadband > MOTOR_DEADBAND_MAX_V) return false;
  if (!axis_ok(c->acc_fwd_axis) || !axis_ok(c->acc_up_axis) || !axis_ok(c->gyro_pitch_axis) ||
      !axis_ok(c->gyro_yaw_axis)) return false;
  if (c->acc_fwd_axis == c->acc_up_axis) return false;
  if (c->gyro_pitch_axis == c->acc_fwd_axis || c->gyro_pitch_axis == c->acc_up_axis) return false;
  if (!sign_ok(c->acc_fwd_sign) || !sign_ok(c->acc_up_sign) || !sign_ok(c->gyro_pitch_sign) ||
      !sign_ok(c->gyro_yaw_sign) || !sign_ok(c->motor_l_sign) || !sign_ok(c->motor_r_sign)) return false;
  if (c->motor_swap != 0 && c->motor_swap != 1) return false;
  if (c->vbat_mode != 0 && c->vbat_mode != 1) return false;
  if (!finite_ok(c->spd_scale) || c->spd_scale < SPD_SCALE_MIN || c->spd_scale > SPD_SCALE_MAX) return false;
  return true;
}

int cfg_learn_orientation(app_cfg_t *c, const float up[3], const float tilt[3])
{
  float g1 = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
  float g2 = sqrtf(tilt[0] * tilt[0] + tilt[1] * tilt[1] + tilt[2] * tilt[2]);
  if (g1 < 7.0f || g1 > 12.5f || g2 < 7.0f || g2 > 12.5f) return 1;

  /* axe "haut" : celui qui porte la gravite quand le robot est droit */
  int u = 0;
  for (int i = 1; i < 3; i++) if (fabsf(up[i]) > fabsf(up[u])) u = i;
  if (fabsf(up[u]) < 0.9f * g1) return 2;

  /* angle entre les deux mesures : au moins ~12 degres */
  float cosang = (up[0] * tilt[0] + up[1] * tilt[1] + up[2] * tilt[2]) / (g1 * g2);
  if (cosang > 0.978f) return 3;

  /* axe "avant" : celui (hors axe haut) qui a le plus change */
  const float d[3] = { tilt[0] - up[0], tilt[1] - up[1], tilt[2] - up[2] };
  int f = (u == 0) ? 1 : 0;
  for (int i = 0; i < 3; i++) if (i != u && fabsf(d[i]) > fabsf(d[f])) f = i;
  int p = 3 - u - f;                               /* axe des roues (tangage) */
  if (fabsf(d[p]) > 0.5f * fabsf(d[f])) return 4;  /* penche sur le cote */

  /* penche vers l'avant de theta : l'accelerometre lit -g.sin(theta) sur
   * l'axe avant, donc la composante avant diminue                          */
  int8_t us = (up[u] > 0.0f) ? 1 : -1;
  int8_t fs = (d[f] < 0.0f) ? 1 : -1;
  /* tangage positif = le haut part vers l'avant : axe de rotation = haut x avant.
   * e_u x e_f = +e_p si (u, f, p) est une permutation circulaire de (0, 1, 2) */
  int8_t eps = (((f - u + 3) % 3) == 1) ? 1 : -1;

  c->acc_up_axis = (int8_t)u;      c->acc_up_sign = us;
  c->acc_fwd_axis = (int8_t)f;     c->acc_fwd_sign = fs;
  c->gyro_pitch_axis = (int8_t)p;  c->gyro_pitch_sign = (int8_t)(us * fs * eps);
  c->gyro_yaw_axis = (int8_t)u;    c->gyro_yaw_sign = us;   /* lacet + = vers la gauche */
  cfg_seal(c);
  return 0;
}

void cfg_map_imu(const app_cfg_t *c, const float acc[3], const float gyro[3], imu_robot_t *o)
{
  o->a_fwd      = (float)c->acc_fwd_sign    * acc[c->acc_fwd_axis];
  o->a_up       = (float)c->acc_up_sign     * acc[c->acc_up_axis];
  o->gyro_pitch = (float)c->gyro_pitch_sign * gyro[c->gyro_pitch_axis];
  o->gyro_yaw   = (float)c->gyro_yaw_sign   * gyro[c->gyro_yaw_axis];
}
