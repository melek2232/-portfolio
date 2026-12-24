/**
 * @file    config.h
 * @brief   Reglages du robot modifiables depuis le terminal et sauvegardes en flash.
 *
 * Tout ce qui depend de TON robot (orientation de la carte, sens des moteurs,
 * angle d'equilibre, zone morte, gains) est ici, pas dans le code : le meme
 * binaire marche sur tous les robots. Les valeurs par defaut viennent de
 * app_config.h et lqr_gains.h ; 'S' les enregistre, 'F' revient aux defauts.
 *
 * config.c est du C pur (teste sur PC) ; config_flash.c fait la lecture /
 * ecriture de la derniere page de la flash (HAL).
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>
#include <stdbool.h>

#define CFG_MAGIC    0x424C4231u   /* "1BLB" */
#define CFG_VERSION  4u   /* 4 : moteurs TT + facteur de vitesse des capteurs */

typedef struct {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  float    k[6];             /* K_X, K_XD, K_TH, K_THD, K_PSI, K_PSID           */
  float    angle_offset;     /* rad : angle mesure quand le robot est en equilibre */
  float    deadband;         /* V : compensation du frottement sec des moteurs   */
  int8_t   acc_fwd_axis,  acc_fwd_sign;    /* axe LSM6DSL (0 X, 1 Y, 2 Z) et signe */
  int8_t   acc_up_axis,   acc_up_sign;
  int8_t   gyro_pitch_axis, gyro_pitch_sign;
  int8_t   gyro_yaw_axis,   gyro_yaw_sign;
  int8_t   motor_l_sign, motor_r_sign;     /* +1 / -1                              */
  int8_t   motor_swap;       /* 1 : moteur gauche cable sur la voie B (PA2)     */
  int8_t   vbat_mode;        /* 0 : pas de mesure, 1 : mesure sur A0 (auto)     */
  uint32_t gains_id;         /* empreinte des gains du modele (lqr_gains.h) au moment
                                de la sauvegarde : si le modele change, k[] est remplace */
  float    spd_scale;        /* vitesse par volt reelle / modele, appris par les capteurs */
  uint32_t crc;              /* CRC-32 de tout ce qui precede                    */
} app_cfg_t;                 /* taille multiple de 8 (programmation flash 64 bits) */

/* Valeurs par defaut (app_config.h + lqr_gains.h) */
void     cfg_defaults(app_cfg_t *c);

/* Empreinte (CRC-32) des gains par defaut compiles (lqr_gains.h) */
uint32_t cfg_gains_id(void);
/* Si les gains sauvegardes viennent d'un autre modele (gains_id different),
 * les remplace par ceux de lqr_gains.h et renvoie true. */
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

/* ---- config_flash.c (cible uniquement) ---- */
extern volatile int g_cfg_ecc_error;     /* positionne par NMI_Handler           */
extern volatile bool g_cfg_saving;       /* ecriture flash en cours              */
bool     cfg_flash_load(app_cfg_t *c);   /* false : rien de valide en flash      */
bool     cfg_flash_save(const app_cfg_t *c);

/* ---- copie partagee (app.c) : lue par ControlTask a chaque periode ---- */
void     cfg_get(app_cfg_t *out);        /* copie atomique                       */
void     cfg_set(const app_cfg_t *in);   /* remplace atomiquement                */

#endif /* CONFIG_H */
