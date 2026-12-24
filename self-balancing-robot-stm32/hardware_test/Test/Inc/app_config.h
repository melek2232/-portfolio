/**
 * @file    app_config.h
 * @brief   Tous les reglages du robot auto-equilibre (a adapter a TON robot).
 *
 * Carte : B-L4S5I-IOT01A (STM32L4S5VIT6 @ 120 MHz, IMU LSM6DSL sur I2C2)
 * Brochage (connecteur Arduino de la carte) :
 *   Moteur gauche : PWM D9  = PA15 (TIM2_CH1)  IN1 D2 = PD14  IN2 D4 = PA3
 *   Moteur droit  : PWM D10 = PA2  (TIM2_CH3)  IN3 D7 = PA4   IN4 D8 = PB2
 *   STBY TB6612   : D3 = PB0  (laisser non connecte avec un L298N)
 *   Encodeurs     : optionnels (USE_ENCODERS). Si presents :
 *                   G : A = D1 = PA0, B = D0 = PA1 (TIM5) ; D : A = D12 = PA6, B = D11 = PA7 (TIM3)
 *   Batterie      : A0 = PC5 (ADC1_IN14) via pont 20k/10k
 *   Sonde timing  : D5 = PB4 (niveau haut pendant le calcul de la boucle)
 *   LED verte LD2 : PB14   LED LD1 : PA5   Bouton B2 : PC13
 *   UART debug    : USART1 PB6/PB7 -> port COM virtuel du ST-LINK, 115200 8N1
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "lqr_gains.h"   /* genere par tools/model_lqr.py */

/* ------------------------------------------------------------------ */
/* Temps                                                              */
/* ------------------------------------------------------------------ */
#define CTRL_PERIOD_MS          5U        /* boucle de commande 200 Hz      */
#define CTRL_TS                 (0.005f)  /* s                              */
#define SUP_PERIOD_MS           20U       /* superviseur 50 Hz              */
#define TELEM_PERIOD_MS         20U       /* telemetrie CSV 50 Hz           */
#define STATUS_PERIOD_MS        1000U     /* ligne d'etat lisible, 1 Hz     */
#define CALIB_SAMPLES           400U      /* 2 s d'immobilite pour le biais */
#define CALIB_MOTION_RAD_S      (0.20f)   /* au-dela (11 deg/s) le robot bouge : calibration reprise */

/* ------------------------------------------------------------------ */
/* Priorites et piles FreeRTOS (piles en mots de 32 bits)             */
/* ------------------------------------------------------------------ */
/* Relatives au maximum : 6/4/3/2 avec configMAX_PRIORITIES = 7 (Makefile),
 * 55/53/52/51 avec les 56 niveaux imposes par CMSIS-RTOS v2 dans CubeMX.  */
#define PRIO_CONTROL            (configMAX_PRIORITIES - 1)
#define PRIO_SUPERVISOR         (configMAX_PRIORITIES - 3)
#define PRIO_COMMAND            (configMAX_PRIORITIES - 4)
#define PRIO_TELEMETRY          (configMAX_PRIORITIES - 5)
/* 1 : app.c definit les crochets FreeRTOS. Mets 0 si freertos.c (CubeMX) les
 * definit deja, et appelle App_Fatal() depuis ces crochets.               */
#define APP_DEFINE_RTOS_HOOKS   1
#define STACK_CONTROL           768
#define STACK_SUPERVISOR        384
#define STACK_COMMAND           512
#define STACK_TELEMETRY         512

/* ------------------------------------------------------------------ */
/* Capteurs de roue                                                   */
/* 0 : moteurs SANS encodeurs. Vitesse et position des roues estimees */
/*     par le modele moteur (observateur), lacet par le gyroscope Z.  */
/* 1 : moteurs avec encodeurs Hall sur TIM5 / TIM3 (meilleur maintien */
/*     de position). Configurer alors TIM3 et TIM5 dans CubeMX.       */
/* ------------------------------------------------------------------ */
#define USE_ENCODERS            0

/* ------------------------------------------------------------------ */
/* Mecanique                                                          */
/* ------------------------------------------------------------------ */
/* Geometrie : vient de tools/robot_params.py via lqr_gains.h (ne pas modifier ici) */
#define WHEEL_RADIUS_M          ROBOT_WHEEL_RADIUS_M
#define WHEEL_TRACK_M           ROBOT_WHEEL_TRACK_M   /* distance entre les roues   */
#define GEAR_RATIO              ROBOT_GEAR_RATIO
#define IMU_HEIGHT_M            ROBOT_IMU_HEIGHT_M    /* hauteur IMU au-dessus de l'axe */
/* Capteurs de vitesse optiques (disque a fentes, LM393, sortie D0) : PA0 pour la
 * voie A (OUT1/OUT2), PA6 pour la voie B (OUT3/OUT4). Detectes automatiquement :
 * sans capteur branche, le robot marche comme avant (observateur seul). */
#define USE_SPEED_SENSORS       (ROBOT_SPEED_SLOTS > 0)
#define SPD_COUNTS_PER_REV      (2 * ROBOT_SPEED_SLOTS)   /* deux fronts par fente      */
#define SPD_MIN_EDGE_CYCLES     (120000000UL / 1000000UL * 300UL)  /* 300 us : anti-rebond */
#define SPD_TIMEOUT_S           (0.25f)   /* plus de front depuis 0,25 s : roue arretee */
#define SPD_ADAPT_TAU_S         (3.0f)    /* constante de temps du recalage de vitesse  */
#define SPD_ADAPT_W_MIN         (2.0f)    /* rad/s de roue : recalage seulement en roulage franc */
#define SPD_ADAPT_THD_MAX       (0.5f)    /* rad/s : pas pendant que le robot bascule   */
#define SPD_ADAPT_VREF_MIN      (0.05f)   /* m/s : seulement quand une vitesse est demandee (v) */
#define SPD_SCALE_MIN           (0.6f)    /* bornes du facteur appris                   */
#define SPD_SCALE_MAX           (1.6f)
#define SPD_PRESENT_COUNT       8U        /* fronts vus avant de faire confiance au capteur */
#define ENC_PPR                 11.0f     /* impulsions / tour moteur (encodeurs optionnels) */
#define ENC_CPR_WHEEL           (4.0f * ENC_PPR * GEAR_RATIO) /* fronts/tour roue */

/* Sens par defaut des moteurs ; corrigeable sans recompiler : m l / m r / m x puis S */
#define MOTOR_L_SIGN            (+1)
#define MOTOR_R_SIGN            (-1)
#define ENC_L_SIGN              (+1)
#define ENC_R_SIGN              (-1)

/* ------------------------------------------------------------------ */
/* Orientation de l'IMU sur le robot : valeurs PAR DEFAUT seulement.  */
/* Le robot les apprend lui-meme (commandes 'a' puis 'f', puis 'S'   */
/* pour sauvegarder) : pas besoin de recompiler si ta carte est       */
/* montee autrement.                                                  */
/* Axes LSM6DSL : 0 = X, 1 = Y, 2 = Z. Defaut : carte a plat,         */
/* composants vers le haut (+Z), +Y vers l'avant, roues selon X.      */
/* Tangage positif = le haut du robot part vers l'avant. Regle de la  */
/* main droite : axe de rotation = Z x Y = -X, d'ou le signe -1.      */
/* ------------------------------------------------------------------ */
#define IMU_ACC_FWD_AXIS        1
#define IMU_ACC_FWD_SIGN        (+1.0f)
#define IMU_ACC_UP_AXIS         2
#define IMU_ACC_UP_SIGN         (+1.0f)
#define IMU_GYRO_PITCH_AXIS     0
#define IMU_GYRO_PITCH_SIGN     (-1.0f)   /* corrige : etait +1 (incoherent avec +Y avant, +Z haut) */
#define IMU_GYRO_YAW_AXIS       2         /* axe vertical : rotation sur place */
#define IMU_GYRO_YAW_SIGN       (+1.0f)   /* positif = rotation vers la gauche */

/* ------------------------------------------------------------------ */
/* Puissance                                                          */
/* ------------------------------------------------------------------ */
#define USE_VBAT_ADC            1         /* defaut ; commande b 0 / b 1 puis S     */
#define VBAT_ABSENT_V           (4.0f)    /* en dessous : pas de pont diviseur ou pas de batterie */
#define VBAT_NOMINAL_V          (7.4f)
#define VBAT_DIVIDER            (3.0f)    /* (20k + 10k) / 10k                */
#define VBAT_LOW_V              (7.0f)    /* LiPo 2S : on arrete a 3,5 V/cell */
/* ---- Pont H ---------------------------------------------------------
 * L298N (defaut) : commande en "decroissance lente" : PWM sur IN1/IN3, sens sur
 *   IN2/IN4, ENA/ENB en sortie logique (cavaliers ENA/ENB RETIRES). Pendant
 *   le temps bas du PWM le moteur est freine (pas en roue libre) : la vitesse
 *   reste proportionnelle a la tension, ce que l'observateur sans encodeur
 *   exige. Chute interne ~2 V (transistors bipolaires).
 * TB6612FNG : PWM sur PWMA/PWMB, sens sur AIN1/AIN2/BIN1/BIN2, STBY sur PB0.
 * ------------------------------------------------------------------- */
#define DRIVER_TB6612           0
#define DRIVER_L298N            1
#define MOTOR_DRIVER            DRIVER_L298N

#define L298N_DROP_V            (1.8f)    /* chute dans le pont pendant t_on   */
#define L298N_DEADBAND_V        (1.1f)    /* zone morte : frottement + freinage par diode, regler 0,8..1,6 avec d */
#define L298N_PWM_HZ            10000U    /* L298N lent : 10 kHz               */
#define TB6612_DROP_V           (0.3f)
#define TB6612_DEADBAND_V       (0.25f)
#define TB6612_PWM_HZ           20000U

#if MOTOR_DRIVER == DRIVER_L298N
#define DRIVER_DROP_V           L298N_DROP_V
#define MOTOR_DEADBAND_V        L298N_DEADBAND_V   /* reglable avec 'd' */
#define PWM_FREQ_HZ             L298N_PWM_HZ
#else
#define DRIVER_DROP_V           TB6612_DROP_V
#define MOTOR_DEADBAND_V        TB6612_DEADBAND_V
#define PWM_FREQ_HZ             TB6612_PWM_HZ
#endif
#define MOTOR_DEADBAND_MAX_V    (2.5f)    /* limite de la commande 'd'         */
#define MOTOR_V_MAX             (7.0f)    /* tension max aux bornes moteur    */
#define MOTOR_I_MAX_A           (2.0f)    /* limite logicielle de courant     */

/* ------------------------------------------------------------------ */
/* Securite et consignes                                              */
/* ------------------------------------------------------------------ */
#define FALL_ANGLE_RAD          (0.785f)  /* 45 deg : coupure moteurs        */
#define UPRIGHT_ANGLE_RAD       (0.052f)  /* 3 deg : demarrage auto          */
#define UPRIGHT_HOLD_MS         500U
#define ANGLE_OFFSET_RAD        (0.0f)    /* angle d'equilibre (reglable 'o') */
#define POS_ERR_MAX_M           (0.30f)   /* anti-emballement apres poussee  */
#define V_REF_MAX               (0.40f)   /* m/s                             */
#define V_REF_SLEW              (0.50f)   /* m/s^2                           */
#define YAW_RATE_MAX            (3.0f)    /* rad/s                           */
#define XDD_LPF_ALPHA           (0.15f)   /* filtre accel. lineaire (~5 Hz)  */
#define USE_IWDG                1         /* chien de garde materiel 250 ms  */

/* Essai d'identification moteur (commande 't', robot souleve !) */
#define MOTOR_TEST_V            (3.0f)
#define MOTOR_TEST_MS           1000U

#endif /* APP_CONFIG_H */
