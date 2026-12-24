/**
 * @file    setup.h
 * @brief   Reglages de robot_setup.h appliques a la structure de reglages.
 */
#ifndef SETUP_H
#define SETUP_H
#include <stdbool.h>
#include "config.h"

/* Ecrit dans c l'orientation (axes et signes de l'accelerometre et des
 * gyroscopes), le cablage des moteurs, la zone morte, l'angle d'equilibre et la
 * mesure de batterie de robot_setup.h ; les gains et le facteur de vitesse de c
 * ne changent pas. Renvoie false si le resultat n'est pas valide. */
bool setup_apply(app_cfg_t *c);

#endif /* SETUP_H */
