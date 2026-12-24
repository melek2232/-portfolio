/**
 * @file    app.h
 * @brief   Types partages et objets FreeRTOS de l'application.
 *
 * Architecture (version allegee : aucun dialogue terminal, reglages dans robot_setup.h) :
 *   ControlTask    (prio 6, 200 Hz) : IMU -> Kalman -> observateur (x, x_dot) -> PID -> PWM
 *   SupervisorTask (prio 4,  50 Hz) : machine d'etats, bouton, batterie, chien de garde
 *   CommandTask    (prio 3, evenementielle) : protocole USB des gains PID (K, G, S, p)
 *   TelemetryTask  (prio 2,  50 Hz) : CSV sur l'USB, seulement apres la commande p
 */
#ifndef APP_H
#define APP_H

#include <stdint.h>
#include <stdbool.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "stream_buffer.h"
#include "speedsens.h"

/* Modes geres par le superviseur, lus par la boucle de commande */
typedef enum {
  MODE_CALIB = 0,      /* immobile : mesure du biais gyro            */
  MODE_WAIT_UPRIGHT,   /* moteurs coupes, attend que le robot soit droit */
  MODE_BALANCE,        /* equilibre actif                            */
  MODE_FALLEN,         /* chute detectee, moteurs coupes             */
  MODE_STOPPED,        /* arrete par l'utilisateur                   */
  MODE_MOTOR_TEST,     /* essai des moteurs au demarrage (robot souleve) */
  MODE_FAULT           /* defaut IMU / batterie / chien de garde     */
} robot_mode_t;

/* Etat publie par la boucle de commande (boite aux lettres, 1 element) */
typedef struct {
  uint32_t t_ms;
  robot_mode_t mode;
  float theta;         /* rad, angle estime (offset retire)  */
  float theta_acc;     /* rad, angle accelerometre seul      */
  float theta_dot;     /* rad/s                              */
  float u_v;           /* V, tension de la boucle de vitesse (PI)            */
  float gyro_bias;     /* rad/s, biais estime par Kalman     */
  float x, x_dot;      /* m, m/s                             */
  float psi, psi_dot;  /* rad, rad/s (lacet)                 */
  float wL, wR;        /* rad/s, vitesse roue / chassis      */
  float uL, uR;        /* V appliques                        */
  float vbat;          /* V                                  */
  uint32_t exec_us;    /* duree du dernier calcul            */
  uint32_t exec_max_us;
  uint32_t imu_errors;
  bool calib_done;
  int8_t imu_check;    /* 0 inconnu, +1 gyro/accel coherents, -1 signe inverse */
} robot_state_t;

/* Requetes vers le superviseur (bouton bleu) */
typedef enum {
  REQ_TOGGLE_RUN
} sup_req_t;

/* Objets FreeRTOS (crees dans App_Init) */
extern QueueHandle_t        xStateMailbox;   /* robot_state_t, longueur 1 */
extern QueueHandle_t        xSupReqQueue;    /* sup_req_t                 */
extern StreamBufferHandle_t xUartRxStream;   /* octets recus (ISR)        */
extern SemaphoreHandle_t    xUartTxMutex;    /* acces exclusif a l'UART   */
extern SemaphoreHandle_t    xUartTxDone;     /* fin d'emission (ISR)      */
extern TaskHandle_t         hControlTask, hSupervisorTask, hCommandTask, hTelemetryTask;

/* Variables partagees (ecriture 32 bits atomique, un seul ecrivain chacune) */
extern volatile robot_mode_t g_mode;           /* ecrit par SupervisorTask */
extern volatile float        g_vbat;           /* ecrit par SupervisorTask */
extern volatile uint32_t     g_ctrl_heartbeat; /* ecrit par ControlTask    */
extern volatile float        g_imu_raw[6];     /* acc XYZ, gyro XYZ bruts (debogueur) */
extern volatile uint8_t      g_test_mask;      /* essai moteur : 1 gauche, 2 droite (ecrit par SupervisorTask) */
extern volatile uint8_t      g_vbat_state;     /* 0 non mesuree, 1 OK, 2 faible           */

extern spd_chan_t            g_spd[2];         /* capteurs de vitesse par voie du pont H */
extern volatile float        g_spd_scale;      /* facteur de vitesse appris (ControlTask)  */

#define VBAT_NOT_MEASURED  0u
#define VBAT_OK            1u
#define VBAT_LOW           2u

void App_Init(void);                 /* a appeler avant le lancement du noyau */
void App_Fatal(void);                /* coupe les moteurs et attend le reset  */
void uart_write(const char *s);      /* emission protegee par mutex          */
extern bool g_cfg_from_flash;           /* gains / facteur de vitesse lus en flash au demarrage */

void ControlTask(void *arg);
void SupervisorTask(void *arg);
void CommandTask(void *arg);
void TelemetryTask(void *arg);


#endif /* APP_H */
