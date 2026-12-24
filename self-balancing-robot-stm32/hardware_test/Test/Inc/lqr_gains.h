/* Fichier genere par tools/model_lqr.py - ne pas editer a la main. */
#ifndef LQR_GAINS_H
#define LQR_GAINS_H
/* u[V] = -(K_X*(x-xref) + K_XD*(xd-vref) + K_TH*theta + K_THD*thetadot) */
#define LQR_K_X      (-57.5472f)   /* V/m     */
#define LQR_K_XD     (-67.0206f)   /* V/(m/s) */
#define LQR_K_TH     (-143.6885f)   /* V/rad   */
#define LQR_K_THD    (-12.2040f)   /* V/(rad/s) */
/* dV = -(K_PSI*(psi-psiref) + K_PSID*(psid-psidref)) */
#define YAW_K_PSI    (11.0451f)   /* V/rad   */
#define YAW_K_PSID   (1.0299f)   /* V/(rad/s) */
/* Observateur sans encodeurs : modele discret (Ts) de x et xdot,
 * entraine par la tension appliquee u et l'angle mesure.
 * x(k+1)  = A0 . [x, xd, th, thd] + B0 u ;  xd(k+1) = A1 . [...] + B1 u */
#define OBS_A0 { 1.000000f, 0.004904f, -0.000015f, 0.000003f }
#define OBS_B0 (1.209624e-05f)
#define OBS_A1 { 0.000000f, 0.961962f, -0.005882f, 0.001221f }
#define OBS_B1 (4.794732e-03f)
/* Filtre de Kalman (angle + biais gyro), unites rad et rad/s */
#define KF_Q_ANGLE   (1.000e-04f)
#define KF_Q_BIAS    (1.000e-05f)
#define KF_R_MEASURE (3.000e-02f)
/* Geometrie du robot (tools/robot_params.py) */
#define ROBOT_WHEEL_RADIUS_M (0.03250f)
#define ROBOT_WHEEL_TRACK_M  (0.1800f)
#define ROBOT_IMU_HEIGHT_M   (0.0767f)
#define ROBOT_GEAR_RATIO     (48.0f)
#define ROBOT_SPEED_SLOTS    20      /* fentes du disc des capteurs de vitesse (0 = aucun) */
/* Modele moteur (ramene a la roue) pour la limite de courant */
#define MOTOR_R_OHM  (4.0000f)
#define MOTOR_KE     (0.2578f)   /* V.s/rad */
#endif
