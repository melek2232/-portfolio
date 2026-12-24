# Verification du firmware sur PC

Code C teste : controller.c (PID), kalman.c, textutil.c, config.c, speedsens.c, setup.c, usbproto.c (compiles pour le PC avec -Wall -Wextra -Werror).

| Verification | Resultat | Detail |
| --- | --- | --- |
| textutil | OK | 22 cas conformes |
| gains PID C = Python | OK | KP 140.00 KI 10.00 KD 12.000 KP_V 65.0000 KI_V 60.00 KP_PSI 11.000 KD_PSI 1.000 U_V_MAX 50.0, ecart relatif 0.0e+00 |
| ordre des gains (commande USB K) | OK | 0 KP 1 KI 2 KD 3 KP_V 4 KI_V 5 KP_PSI 6 KD_PSI 7 U_V_MAX |
| structure PID = loi optimale (gains equivalents) | OK | ecart max 1.3e-06 V sur 500 etats (KI = 0, hors saturation) |
| integrale d'angle : anti-emballement | OK | rien n'est integre en saturation ; contribution bornee a 2.00 V |
| cap : pas de demi-tour | OK | tourne de 90 deg : correction limitee a 15 deg (2.88 V), la consigne suit le robot ; erreur de 7.5 deg : correction normale, consigne gardee |
| kalman.c = reference | OK | ecart max 4.05e-06 deg sur 4000 pas (float 32 bits vs double), biais estime 0.0142 rad/s (vrai 0.014) |
| observer_step = Ad, Bd | OK | ecart max sur la vitesse 2.8e-06 m/s sur 2000 pas |
| vitesse par volt | OK | 0.1261 m/s pour 1 V (attendu r/K_e = 0.1261) |
| taille app_cfg_t | OK | 72 octets (ancien format LQR : 64), multiples de 8 (flash) |
| gains sauvegardes vs nouveau modele | OK | defauts d'un ancien modele : remplaces, autres reglages gardes ; gains envoyes par MATLAB (K) : jamais remplaces |
| reprise des reglages de l'ancien firmware LQR | OK | orientation, moteurs, equilibre, zone morte, facteur de vitesse gardes ; gains PID par defaut ; CRC faux refuse |
| defauts / CRC / validation | OK | defauts valides ; 1 bit change, flash effacee et axes en double sont rejetes |
| orientation apprise (24 montages x 2 inclinaisons) | OK | angle, tangage et lacet retrouves avec le bon signe dans les 48 cas |
| valeurs par defaut = montage decrit | OK | tangage = gyro -X (l'ancienne valeur +X etait fausse) |
| mesures refusees | OK | codes [3, 4, 2, 1] (attendu [3, 4, 2, 1]) |
| gyroscope inverse detecte | OK | bon signe -> [1, 1, 1, 1, 1], signe inverse -> [-1, -1, -1, -1, -1], robot immobile -> 0 |
| mesure de vitesse | OK | 8.00 rad/s (vrai 8.0), rebond ignore, decroit puis 0 a l'arret |
| recalage vitesse par volt | OK | facteur appris 1.200 (vrai 1.200), sens ignore ; aucun recalage a basse vitesse |
| robot_setup.h par defaut | OK | orientation = montage par defaut (+Z haut, +Y avant) ; gains et facteur de vitesse non touches |
| robot_setup.h : 24 montages de la carte | OK | methode de robot_setup.h suivie -> angle, tangage et lacet justes dans les 24 cas |
| protocole USB des gains (MATLAB) | OK | K de balbot_send_gains accepte, 9 lignes K fausses -> ERR gains, G/S/p reconnus, autres lignes ignorees ; reponse : GAINS +123.45679 +10.00000 +12.00000 +65.00000 +60.00000 +11... |
| scenario nominal (2 N, puis 0,3 m/s) | OK | angle max apres la poussee 14.2 deg, erreur Kalman 0.54 deg, vitesse finale 0.30 m/s pour 0,3 demandes |
| immobile 10 s | OK | oscillation residuelle 2.08 deg crete a crete, derive -0.6 cm |
| poussee maximale rattrapee (batterie 7.4 V) | OK | 2.0 N pendant 50 ms (angle max 14.1 deg) |
| robustesse (16 erreurs de modele) | OK | 14/16 restent debout (pire angle 18.2 deg) ; chute pour [{'sJ': 2}, {'sl': 0.7}] : valeurs a mesurer (inertie du rotor, centre de gravite) |
| PID avec integrale KI = 20, 60, 150 | OK | reste debout (carte inclinee de 1,5 deg, poussee 2 N) ; angle max apres poussee 11.9, 12.5, 12.4 deg |
| pertes du L298N +-40 % | OK | reste debout, oscillation max 5.0 deg (a corriger avec SETUP_DEADBAND_V) |
| batterie 3S 11,1 V | OK | poussee maximale 3.0 N (2S : 2.0 N) |
| capteurs : recalent la vitesse (moteur different du modele) | OK | pire ecart a 0,3 m/s apres 13 s de roulage : 9.2 cm/s sans capteurs, 0.3 cm/s avec |
| retour au point de depart | OK | emmene a 1.02 m : revient a -3.1 cm (sans odometrie : reste a +104 cm) ; apres une poussee de 2 N : -1.1 cm ; immobile 60 s : -1.6 cm |
