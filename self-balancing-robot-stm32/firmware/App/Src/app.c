/**
 * @file    app.c
 * @brief   Creation des objets et taches FreeRTOS, ISR du bouton, crochets FreeRTOS.
 *
 * Dans main() : App_Init(); puis vTaskStartScheduler();
 * App_Init construit les reglages a partir de robot_setup.h. Seuls les gains PID
 * (envoyes par MATLAB puis sauvegardes avec S) et le facteur de vitesse appris
 * par les capteurs sont repris de la flash.
 */
#include "app.h"
#include "app_config.h"
#include "main.h"
#include "drivers.h"
#include "config.h"
#include "robot_setup.h"
#include "setup.h"
#include <string.h>

/* ---- Objets FreeRTOS (crees dans App_Init, declares extern dans app.h) ---- */
QueueHandle_t        xStateMailbox;
QueueHandle_t        xSupReqQueue;
StreamBufferHandle_t xUartRxStream;
SemaphoreHandle_t    xUartTxMutex;
SemaphoreHandle_t    xUartTxDone;
TaskHandle_t         hControlTask, hSupervisorTask, hCommandTask, hTelemetryTask;

/* ---- [RTOS-12] Variables partagees : mots de 32 bits (ou moins), un seul ecrivain
 * chacune. Leur lecture et leur ecriture sont atomiques sur Cortex-M4 : pas de mutex. ---- */
volatile robot_mode_t g_mode = MODE_CALIB;
volatile float        g_vbat = VBAT_NOMINAL_V;
volatile uint32_t     g_ctrl_heartbeat = 0;
volatile float        g_imu_raw[6];
volatile uint8_t      g_test_mask = 0u;
volatile uint8_t      g_vbat_state = VBAT_NOT_MEASURED;
spd_chan_t            g_spd[2];          /* capteurs de vitesse, voie A (PA0) et B (PA6) */
volatile float        g_spd_scale = 1.0f;
bool                  g_cfg_from_flash = false;

/**
 * @brief  Construit les reglages (defauts, flash, robot_setup.h), puis cree les 5 objets et
 *         les 4 taches FreeRTOS.
 * Appel : main(), avant le noyau
 */
void App_Init(void)
{
  /* --- 1. Reglages : defauts, puis gains sauvegardes en flash, puis robot_setup.h --- */
  app_cfg_t cfg, saved;
  cfg_defaults(&cfg);                                  /* gains de model_gains.h */
  g_cfg_from_flash = cfg_flash_load(&saved, NULL);
  if (g_cfg_from_flash) {
    if (!SETUP_IGNORE_SAVED_GAINS) {
      memcpy(cfg.k, saved.k, sizeof(cfg.k));
      cfg.gains_id = saved.gains_id;
      (void)cfg_refresh_gains(&cfg);                   /* defauts d'un ancien modele -> nouveaux */
    }
    cfg.spd_scale = saved.spd_scale;
  }
  if (!setup_apply(&cfg)) {                            /* incoherent : reglages par defaut + robot_setup.h */
    cfg_defaults(&cfg);
    (void)setup_apply(&cfg);
  }
  cfg_set(&cfg);

  /* --- 2. Objets de communication --- */
  /* [RTOS-1] Tous les objets sont crees AVANT les taches qui les utilisent. */
  xStateMailbox = xQueueCreate(1, sizeof(robot_state_t));   /* boite aux lettres : 1 seul element  */
  xSupReqQueue  = xQueueCreate(4, sizeof(sup_req_t));       /* file : 4 appuis de bouton au plus   */
  xUartRxStream = xStreamBufferCreate(128, 1);             /* 128 octets, reveil des le 1er octet */
  xUartTxMutex  = xSemaphoreCreateMutex();                 /* mutex : heritage de priorite        */
  xUartTxDone   = xSemaphoreCreateBinary();                /* binaire : cree "vide"               */
  configASSERT(xStateMailbox && xSupReqQueue && xUartRxStream && xUartTxMutex && xUartTxDone);

  /* noms visibles dans le debogueur (vue FreeRTOS de CubeIDE) */
  vQueueAddToRegistry(xStateMailbox, "state");
  vQueueAddToRegistry(xSupReqQueue, "supreq");

  /* --- 3. Taches --- */
  /* [RTOS-2] xTaskCreate(fonction, nom, pile en MOTS de 32 bits, argument, priorite, handle). */
  /* Pile et bloc de controle (TCB) sont pris dans le tas FreeRTOS (heap_4). */
  BaseType_t ok = pdPASS;
  ok &= xTaskCreate(ControlTask,    "control",    STACK_CONTROL,    NULL, PRIO_CONTROL,    &hControlTask);
  ok &= xTaskCreate(SupervisorTask, "supervisor", STACK_SUPERVISOR, NULL, PRIO_SUPERVISOR, &hSupervisorTask);
  ok &= xTaskCreate(CommandTask,    "command",    STACK_COMMAND,    NULL, PRIO_COMMAND,    &hCommandTask);
  ok &= xTaskCreate(TelemetryTask,  "telemetry",  STACK_TELEMETRY,  NULL, PRIO_TELEMETRY,  &hTelemetryTask);
  configASSERT(ok == pdPASS);
}

/**
 * @brief  Interruption des broches : compte un front de capteur de roue, ou envoie la requete
 *         du bouton bleu au superviseur (anti-rebond 300 ms).
 * Appel : interruption EXTI
 *
 * Bouton bleu B2 (PC13, EXTI13) : marche / arret, anti-rebond 300 ms
 */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  static TickType_t last = 0;
  /* capteurs de vitesse : simple comptage horodate, aucun appel FreeRTOS */
  if (pin == SPD_A_Pin) { spd_edge(&g_spd[MOTOR_CH_A], DWT->CYCCNT, SPD_MIN_EDGE_CYCLES); return; }
  if (pin == SPD_B_Pin) { spd_edge(&g_spd[MOTOR_CH_B], DWT->CYCCNT, SPD_MIN_EDGE_CYCLES); return; }
  if (pin != USER_BTN_Pin) return;
  /* un appui avant le demarrage du noyau est ignore */
  if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING) return;
  TickType_t now = xTaskGetTickCountFromISR();
  if (now - last < pdMS_TO_TICKS(300)) return;
  last = now;
  sup_req_t r = REQ_TOGGLE_RUN;
  BaseType_t woken = pdFALSE;
  /* [RTOS-6] Depuis une interruption : seulement les fonctions ...FromISR, jamais bloquantes. */
  xQueueSendFromISR(xSupReqQueue, &r, &woken);
  /* [RTOS-13] Si une tache plus prioritaire vient d'etre reveillee, elle s'execute des la sortie de l'ISR. */
  portYIELD_FROM_ISR(woken);
}

/* ------------------------------------------------------------------ */
/* [RTOS-14] Crochets : en cas de probleme grave, on coupe les moteurs */
/* ------------------------------------------------------------------ */

/**
 * @brief  Arret d'urgence : interruptions masquees, PWM a 0, pont coupe, LED1 allumee, puis
 *         attente du chien de garde.
 * Appel : crochets, fautes
 */
void App_Fatal(void)
{
  taskDISABLE_INTERRUPTS();
  TIM2->CCR1 = 0u;                       /* PWM a 0 sur les deux voies */
  TIM2->CCR3 = 0u;
  HAL_GPIO_WritePin(MOT_STBY_GPIO_Port, MOT_STBY_Pin, GPIO_PIN_RESET);       /* TB6612 */
  HAL_GPIO_WritePin(MOT_L_IN2_GPIO_Port, MOT_L_IN2_Pin, GPIO_PIN_RESET);     /* L298N ENA */
  HAL_GPIO_WritePin(MOT_R_IN2_GPIO_Port, MOT_R_IN2_Pin, GPIO_PIN_RESET);     /* L298N ENB */
  HAL_GPIO_WritePin(MOT_L_IN1_GPIO_Port, MOT_L_IN1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_R_IN1_GPIO_Port, MOT_R_IN1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_SET);
  for (;;) { }   /* le chien de garde redemarre la carte */
}

#if APP_DEFINE_RTOS_HOOKS

/**
 * @brief  Crochet FreeRTOS : debordement de la pile d'une tache, donc arret d'urgence.
 * Appel : noyau
 */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
  (void)task; (void)name;
  App_Fatal();
}

/**
 * @brief  Crochet FreeRTOS : tas epuise pendant une creation, donc arret d'urgence.
 * Appel : noyau
 */
void vApplicationMallocFailedHook(void)
{
  App_Fatal();
}
#endif

/**
 * @brief  Cible de configASSERT : une erreur d'utilisation du noyau provoque l'arret
 *         d'urgence.
 * Appel : noyau, App_Init
 */
void vAssertCalled(const char *file, int line)
{
  (void)file; (void)line;
  App_Fatal();
}
