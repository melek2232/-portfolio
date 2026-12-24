/**
 * @file    setup.c
 * @brief   Traduit robot_setup.h en reglages (config.h). C pur, teste sur PC.
 */
#include <math.h>
#include "setup.h"
#include "robot_setup.h"

/* Controles a la compilation des valeurs de robot_setup.h */
#if (SETUP_UP_AXIS < 0) || (SETUP_UP_AXIS > 2) || (SETUP_FWD_AXIS < 0) || (SETUP_FWD_AXIS > 2)
#error "robot_setup.h : SETUP_UP_AXIS et SETUP_FWD_AXIS valent 0 (X), 1 (Y) ou 2 (Z)"
#endif
#if SETUP_UP_AXIS == SETUP_FWD_AXIS
#error "robot_setup.h : l'axe haut et l'axe avant doivent etre differents"
#endif
#if ((SETUP_UP_SIGN) != 1 && (SETUP_UP_SIGN) != -1) || ((SETUP_FWD_SIGN) != 1 && (SETUP_FWD_SIGN) != -1)
#error "robot_setup.h : les signes valent +1 ou -1"
#endif
#if ((SETUP_MOTOR_L_SIGN) != 1 && (SETUP_MOTOR_L_SIGN) != -1) || ((SETUP_MOTOR_R_SIGN) != 1 && (SETUP_MOTOR_R_SIGN) != -1)
#error "robot_setup.h : SETUP_MOTOR_L_SIGN et SETUP_MOTOR_R_SIGN valent +1 ou -1"
#endif

_Static_assert((SETUP_START_ANGLE_DEG) >= 1.0f && (SETUP_START_ANGLE_DEG) <= 10.0f,
               "robot_setup.h : SETUP_START_ANGLE_DEG entre 1 et 10 degres");
_Static_assert((SETUP_RETURN_SPEED_MS) > 0.0f && (SETUP_RETURN_SPEED_MS) <= 0.3f,
               "robot_setup.h : SETUP_RETURN_SPEED_MS entre 0 et 0.3 m/s");
_Static_assert((SETUP_HEADING_HOLD_DEG) >= 5.0f && (SETUP_HEADING_HOLD_DEG) <= 90.0f,
               "robot_setup.h : SETUP_HEADING_HOLD_DEG entre 5 et 90 degres");
_Static_assert((SETUP_MAX_MOTOR_V) >= 3.0f && (SETUP_MAX_MOTOR_V) <= 12.0f,
               "robot_setup.h : SETUP_MAX_MOTOR_V entre 3 et 12 V");

/**
 * @brief  Applique les reglages de robot_setup.h : orientation, moteurs, zone morte, angle
 *         d'equilibre.
 * Appel : App_Init
 *
 * Reglages de robot_setup.h -> structure de reglages (config.h).
 * L'orientation passe par cfg_learn_orientation() avec deux mesures
 * synthetiques (robot droit, puis penche de 30 deg vers l'avant) : les axes et
 * signes des gyroscopes sont deduits par la regle de la main droite.
 * Renvoie false si l'orientation est incoherente.
 */
bool setup_apply(app_cfg_t *c)
{
  float up[3] = {0.0f, 0.0f, 0.0f}, tilt[3] = {0.0f, 0.0f, 0.0f};
  const float g = 9.81f, a = 0.5236f;                 /* 30 degres */
  up[SETUP_UP_AXIS]    = (float)(SETUP_UP_SIGN) * g;
  tilt[SETUP_UP_AXIS]  = (float)(SETUP_UP_SIGN) * g * cosf(a);
  tilt[SETUP_FWD_AXIS] = -(float)(SETUP_FWD_SIGN) * g * sinf(a);   /* penche en avant : -g.sin */
  bool ok = (cfg_learn_orientation(c, up, tilt) == 0);
  c->motor_swap   = (int8_t)(SETUP_MOTOR_SWAP ? 1 : 0);
  c->motor_l_sign = (int8_t)(SETUP_MOTOR_L_SIGN);
  c->motor_r_sign = (int8_t)(SETUP_MOTOR_R_SIGN);
  c->deadband     = SETUP_DEADBAND_V;
  c->angle_offset = SETUP_BALANCE_ANGLE_DEG * 0.01745329f;
  c->vbat_mode    = (int8_t)(SETUP_VBAT_MEASURE ? 1 : 0);
  cfg_seal(c);
  return ok && cfg_valid(c);
}

