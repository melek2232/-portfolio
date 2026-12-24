/**
 * @file    speedsens.h
 * @brief   Capteurs de vitesse optiques (disque a fentes + module LM393, broches
 *          VCC GND A0 D0) sur les moteurs TT. Une seule sortie : ils donnent la
 *          vitesse de la roue mais PAS son sens. Le sens vient de l'estimation du
 *          modele (ou de la tension appliquee) ; la mesure corrige lentement la
 *          vitesse estimee par l'observateur (elimine la derive due au modele).
 *
 * D0 du capteur du moteur branche sur OUT1/OUT2 (voie A) -> PA0 (D1)
 * D0 du capteur du moteur branche sur OUT3/OUT4 (voie B) -> PA6 (D12)
 * Les deux fronts sont comptes : 2 x fentes impulsions par tour de roue.
 * C pur, teste sur PC (tools/verify_firmware.py).
 */
#ifndef SPEEDSENS_H
#define SPEEDSENS_H

#include <stdint.h>

typedef struct {
  volatile uint32_t count;    /* fronts valides                          */
  volatile uint32_t last;     /* horodatage du dernier front (cycles CPU) */
  volatile uint32_t dt1;      /* intervalle entre les deux derniers fronts */
  volatile uint32_t dt2;      /* intervalle precedent                      */
} spd_chan_t;

/* Interruption : un front sur la sortie D0. Les fronts plus rapproches que
 * min_cycles sont des rebonds du comparateur et sont ignores. */
void  spd_edge(spd_chan_t *c, uint32_t now, uint32_t min_cycles);

/* Vitesse de rotation de la roue (rad/s, valeur absolue). Moyenne des deux
 * derniers intervalles ; decroit vers 0 si aucun front n'arrive ; 0 apres
 * timeout_s sans front. counts_per_rev = 2 x nombre de fentes. */
float spd_rate(const spd_chan_t *c, uint32_t now, float cycles_per_s, int counts_per_rev, float timeout_s);

/* Calibration lente de la vitesse par volt du modele (facteur *alpha applique
 * a la tension vue par l'observateur). Compare seulement des valeurs absolues
 * (les capteurs ne donnent pas le sens), et seulement en roulage franc :
 * |w_est| > w_min et |theta_dot| < thd_max. tau : constante de temps (s).
 * alpha reste dans [lo, hi]. Renvoie 1 si une correction a ete faite. */
int   spd_adapt(float *alpha, float w_meas_abs, float w_est, float theta_dot,
                float w_min, float thd_max, float dt, float tau, float lo, float hi);

/* Odometrie : angle parcouru par une roue (par rapport au chassis), a partir
 * des fronts du capteur. Le capteur ne donne pas le sens : chaque front prend le
 * signe de la vitesse de roue estimee (w_est, rad/s). Sous w_dir_min, le
 * dernier sens connu est garde (pas de basculement dans le bruit pres de 0). */
typedef struct {
  float  phi;     /* rad, angle parcouru depuis la remise a zero */
  int8_t dir;     /* dernier sens : +1, -1, 0 = inconnu          */
} odo_wheel_t;

void  odo_reset(odo_wheel_t *o, float phi0);
void  odo_add(odo_wheel_t *o, uint32_t edges, float w_est, float w_dir_min, float rad_per_edge);

#endif /* SPEEDSENS_H */
