/**
 * @file    controller.h
 * @brief   Loi de commande : deux boucles PID dont les tensions s'additionnent
 *          (angle + vitesse), lacet, limites, et observateur sans encodeurs.
 *
 *   boucle d'angle (PID, consigne 0) : u_a = KP*theta + KI*integrale(theta) + KD*theta_dot
 *   boucle de vitesse (PI)           : u_v = KP_V*(xd - v_ref) + KI_V*(x - x_ref)
 *                                      limitee a +-U_V_MAX
 *   lacet (PD)                       : dV  = KP_PSI*(psi_ref - psi) + KD_PSI*(psid_ref - psid)
 *   moteur gauche = u_a + u_v - dV, moteur droit = u_a + u_v + dV
 *
 * (x - x_ref) est l'integrale de l'erreur de vitesse : le terme KI_V tient la
 * position. Les deux boucles agissent sur la meme tension, donc chacune se regle
 * dans MATLAB (pidTuner) sur le robot dont l'autre boucle est fermee : c'est
 * exactement la meme boucle que dans le firmware (matlab/balbot_plant.m).
 *
 * Code C pur : aucune dependance a HAL ni a FreeRTOS, pour pouvoir le tester
 * sur PC (tools/verify_firmware.py le relie a la simulation non lineaire).
 */
#ifndef CONTROLLER_H
#define CONTROLLER_H

/* Gains PID, dans l'ordre de la commande USB K (0..7) */
typedef struct {
  float kp;          /* 0 : V/rad          angle, proportionnel            */
  float ki;          /* 1 : V/(rad.s)      angle, integral                 */
  float kd;          /* 2 : V/(rad/s)      angle, derive (gyroscope)       */
  float kp_v;        /* 3 : V/(m/s)        vitesse, proportionnel          */
  float ki_v;        /* 4 : V/m            vitesse, integral (= position)  */
  float kp_psi;      /* 5 : V/rad          lacet, proportionnel            */
  float kd_psi;      /* 6 : V/(rad/s)      lacet, derive                   */
  float u_v_max;     /* 7 : V              tension max de la boucle de vitesse (50 = pas de limite) */
} ctrl_gains_t;
#define CTRL_N_GAINS 8

typedef struct {
  float x_ref;         /* m     : position de reference (integree)     */
  float v_ref;         /* m/s   : vitesse de reference (rampe)         */
  float v_cmd;         /* m/s   : vitesse demandee par l'utilisateur   */
  float psi_ref;       /* rad   : cap de reference (integre)           */
  float yaw_rate_ref;  /* rad/s : vitesse de rotation demandee         */
  float i_th;          /* rad.s : integrale de l'angle (PID)           */
  float u_v;           /* V     : sortie de la boucle de vitesse (telemetrie) */
} ctrl_ref_t;

typedef struct {
  float x, x_dot;          /* m, m/s : position et vitesse du robot           */
  float theta, theta_dot;  /* rad, rad/s : inclinaison (offset retire)        */
  float psi, psi_dot;      /* rad, rad/s : lacet                              */
  float wL, wR;            /* rad/s : vitesse roue / chassis (fcem)           */
} ctrl_state_t;

typedef struct {
  float x, x_dot;          /* estimations sans encodeurs */
} observer_t;

float ctrl_clampf(float v, float lo, float hi);
void  ctrl_default_gains(ctrl_gains_t *K);

/* Gains <-> tableau (meme ordre que la commande USB K et que app_cfg_t.k[]) */
void  ctrl_gains_from_array(ctrl_gains_t *K, const float k[CTRL_N_GAINS]);
void  ctrl_gains_to_array(const ctrl_gains_t *K, float k[CTRL_N_GAINS]);

/* A l'entree en mode BALANCE : references = etat actuel, integrale a zero
 * (demarrage sans a-coup). */
void  ctrl_start(ctrl_ref_t *ref, float x, float psi);

/* Une periode dt : rampe de vitesse puis integration de x_ref et psi_ref. */
void  ctrl_update_refs(ctrl_ref_t *ref, float dt);

/* Une periode dt : calcule les tensions gauche/droite (V). vmax = tension
 * disponible aux bornes. Met a jour l'integrale d'angle (anti-emballement de
 * l'integrale) et peut deplacer ref->x_ref (anti-emballement apres une grosse poussee). */
void  ctrl_compute(const ctrl_gains_t *K, ctrl_ref_t *ref, const ctrl_state_t *s,
                   float vmax, float dt, float *uL, float *uR);

/* Observateur : modele moteur discret (coefficients OBS_* de model_gains.h),
 * entraine par la tension moyenne appliquee u et l'angle mesure. */
void  observer_reset(observer_t *o);
void  observer_step(observer_t *o, float theta, float theta_dot, float u);
/* Correction par une position mesuree (odometrie) : e = x_meas - x ;
 * x += lx.e.dt ; x_dot += lv.e.dt (observateur de Luenberger sur la position). */
void  observer_correct(observer_t *o, float x_meas, float lx, float lv, float dt);
/* Retour au point de depart : consigne de vitesse gain.(x_home - x), bornee a +-vmax. */
float ctrl_home_speed(float x_home, float x, float gain, float vmax);

/* Controle de coherence gyroscope / accelerometre (robot manipule a la main,
 * moteurs coupes) : compare la rotation integree par le gyroscope de tangage
 * a la variation de l'angle de l'accelerometre sur chaque mouvement d'au
 * moins ~20 degres. Detecte un signe de gyroscope inverse AVANT de laisser
 * le robot s'equilibrer (il partirait en courant sinon). */
typedef struct {
  float th_f;          /* angle accelerometre filtre (rad)        */
  float th_start;      /* angle au debut du mouvement             */
  float gyro_int;      /* rotation integree par le gyroscope      */
  float t;             /* duree du mouvement (s)                  */
  int   primed;
  int   bad_count;
  int   status;        /* 0 inconnu, +1 coherent, -1 signe inverse */
} imucheck_t;

void imucheck_reset(imucheck_t *c);
/* gyro : vitesse de tangage sans biais (rad/s) ; theta_acc : angle de
 * l'accelerometre (rad). Renvoie le statut courant (0, +1 ou -1). */
int  imucheck_step(imucheck_t *c, float gyro, float theta_acc, float dt);

#endif /* CONTROLLER_H */
