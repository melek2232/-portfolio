/**
 * @file    hwtest.h
 * @brief   Programme de test du materiel du robot auto-equilibre.
 *
 * Flashe ce programme a la place du robot : il teste la carte, l'IMU, la
 * batterie, les reglages sauvegardes, les LED, le bouton, les deux moteurs
 * (L298N) et les deux capteurs de vitesse, et envoie tout au PC par le cable
 * USB du ST-LINK (port serie, 115200 bauds 8N1). Ensuite il affiche les
 * mesures en direct. Le robot doit etre pose sur une boite, roues dans le vide.
 */
#ifndef HWTEST_H
#define HWTEST_H

void HwTest_Run(void);     /* ne revient jamais                         */
void HwTest_Fatal(void);   /* plantage : moteurs coupes, LED1 allumee   */

#endif /* HWTEST_H */
