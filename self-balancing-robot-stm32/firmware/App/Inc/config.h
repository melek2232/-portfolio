/**
 * @file    config.h
 * @brief   Structure des reglages du robot ; seuls les gains PID et le facteur de
 *          vitesse sont repris de la flash (version allegee, voir robot_setup.h).
 *
 * Tout ce qui depend de TON robot (orientation de la carte, sens des moteurs,
 * angle d'equilibre, zone morte, gains) est ici, pas dans le code : le meme
 * binaire marche sur tous les robots. Les valeurs par defaut viennent de
 * app_config.h et model_gains.h, puis robot_setup.h (setup.c) ; la commande USB
 * S (MATLAB) enregistre la structure.
 *
 * config.c est du C pur (teste sur PC) ; config_flash.c fait la lecture /
 * ecriture de la derniere page de la flash (HAL).
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>
#include <stdbool.h>

#define CFG_MAGIC    0x424C4231u   /* "1BLB" */
#define CFG_VERSION  5u   /* 5 : commande PID (8 gains) ; 4 = LQR (lu et converti) */
#define CFG_N_GAINS  8
#define CFG_GAINS_CUSTOM 0u        /* gains_id des gains regles par l'utilisateur */

typedef struct {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  float    k[CFG_N_GAINS];   /* PID : KP KI KD (angle), KP_V KI_V (vitesse),
                                KP_PSI KD_PSI (lacet), U_V_MAX (controller.h) */
  float    angle_offset;     /* rad : angle mesure quand le robot est en equilibre */
  float    deadband;         /* V : compensation du frottement sec des moteurs   */
  int8_t   acc_fwd_axis,  acc_fwd_sign;    /* axe LSM6DSL (0 X, 1 Y, 2 Z) et signe */
  int8_t   acc_up_axis,   acc_up_sign;
  int8_t   gyro_pitch_axis, gyro_pitch_sign;
  int8_t   gyro_yaw_axis,   gyro_yaw_sign;
  int8_t   motor_l_sign, motor_r_sign;     /* +1 / -1                              */
  int8_t   motor_swap;       /* 1 : moteur gauche cable sur la voie B (PA2)     */
  int8_t   vbat_mode;        /* 0 : pas de mesure, 1 : mesure sur A0 (auto)     */
  uint32_t gains_id;         /* empreinte des gains par defaut (model_gains.h) au moment
                                de la sauvegarde : si le modele change, k[] est remplace.
                                CFG_GAINS_CUSTOM : gains envoyes par MATLAB (K), jamais remplaces */
  float    spd_scale;        /* vitesse par volt reelle / modele, appris par les capteurs */
  uint32_t crc;              /* CRC-32 de tout ce qui precede                    */
} app_cfg_t;                 /* 72 octets, multiple de 8 (programmation flash 64 bits) */

/* Ancien format (version 4, firmware LQR) : relu une fois pour garder
 * l'orientation, les moteurs, l'angle d'equilibre, la zone morte et le facteur
 * de vitesse ; les gains repartent des valeurs PID par defaut. */
typedef struct {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  float    k[6];
  float    angle_offset;
  float    deadband;
  int8_t   acc_fwd_axis,  acc_fwd_sign;
  int8_t   acc_up_axis,   acc_up_sign;
  int8_t   gyro_pitch_axis, gyro_pitch_sign;
  int8_t   gyro_yaw_axis,   gyro_yaw_sign;
  int8_t   motor_l_sign, motor_r_sign;
  int8_t   motor_swap;
  int8_t   vbat_mode;
  uint32_t gains_id;
  float    spd_scale;
  uint32_t crc;
} app_cfg_v4_t;              /* 64 octets */

/* Si v4 est un enregistrement version 4 valide, le convertit dans c
 * (gains PID par defaut) et renvoie true. */
bool     cfg_from_v4(app_cfg_t *c, const app_cfg_v4_t *v4);

/* Valeurs par defaut (app_config.h + model_gains.h) */
void     cfg_defaults(app_cfg_t *c);

/* Empreinte (CRC-32) des gains PID par defaut compiles (model_gains.h) */
uint32_t cfg_gains_id(void);
/* Si les gains sauvegardes sont les defauts d'un autre modele (gains_id different
 * et pas CFG_GAINS_CUSTOM), les remplace par ceux de model_gains.h et renvoie true.
 * Des gains envoyes par MATLAB (K) ne sont jamais remplaces. */
bool     cfg_refresh_gains(app_cfg_t *c);

/* CRC-32 (polynome 0xEDB88320) */
uint32_t cfg_crc32(const void *data, uint32_t len);

/* Calcule le CRC et remplit magic / version / size */
void     cfg_seal(app_cfg_t *c);

/* Verifie magic, version, taille, CRC et la coherence des valeurs */
bool     cfg_valid(const app_cfg_t *c);

/* Apprentissage de l'orientation de la carte a partir de deux mesures
 * moyennes de l'accelerometre (m/s^2, axes du capteur) :
 *   up[]   : robot tenu droit et immobile
 *   tilt[] : robot penche VERS L'AVANT d'environ 20 a 40 degres, immobile
 * Deduit les axes avant / haut et les axes + signes des gyroscopes de tangage
 * et de lacet (regle de la main droite). Renvoie 0 si OK, sinon un code :
 *   1 : |g| hors 7..12.5 m/s^2 (robot pas immobile)
 *   2 : robot pas assez droit pour la 1re mesure (axe haut < 0,9 g)
 *   3 : pas assez penche pour la 2e mesure (< ~12 degres)
 *   4 : penche sur le cote plutot que vers l'avant                       */
int      cfg_learn_orientation(app_cfg_t *c, const float up[3], const float tilt[3]);

/* Projection d'une mesure IMU sur les axes du robot selon la configuration */
typedef struct { float a_fwd, a_up, gyro_pitch, gyro_yaw; } imu_robot_t;
void     cfg_map_imu(const app_cfg_t *c, const float acc[3], const float gyro[3], imu_robot_t *o);

/* ---- config_store.c (cible uniquement) ---- */
extern volatile int g_cfg_ecc_error;     /* positionne par NMI_Handler           */
extern volatile bool g_cfg_saving;       /* ecriture flash en cours              */
/* false : rien de valide en flash. Un enregistrement version 4 (LQR) est
 * converti ; *migrated passe alors a true (peut etre NULL). */
bool     cfg_flash_load(app_cfg_t *c, bool *migrated);
bool     cfg_flash_save(const app_cfg_t *c);

/* ---- copie partagee (config_store.c) : lue par ControlTask a chaque periode ---- */
void     cfg_get(app_cfg_t *out);        /* copie atomique                       */
void     cfg_set(const app_cfg_t *in);   /* remplace atomiquement                */

#endif /* CONFIG_H */
