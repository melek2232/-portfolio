/**
 * @file    task_supervisor.c
 * @brief   Machine d'etats, securite (chute, batterie, chien de garde), LEDs, bouton.
 *          Version allegee : aucun message sur l'USB, tout se lit sur les LEDs.
 *
 *   CALIB --biais mesure--> WAIT_UPRIGHT --|theta|<3 deg pendant 0,5 s--> BALANCE
 *     (CALIB --> STOPPED a la place si SETUP_AUTOSTART = 0)
 *     (CALIB --> MOTOR_TEST gauche puis droite --> STOPPED si SETUP_MOTOR_TEST_AT_BOOT = 1)
 *     (refuse si le controle gyro/accelerometre a detecte une orientation fausse)
 *   BALANCE --|theta|>45 deg--> FALLEN --robot redresse (<20 deg)--> WAIT_UPRIGHT
 *   bouton B2 : marche <-> STOPPED ; en FAULT : recalibration (robot immobile 2 s)
 *   batterie faible, IMU muette ou boucle de commande bloquee : FAULT
 */
#include <math.h>
#include "app.h"
#include "app_config.h"
#include "main.h"
#include "drivers.h"
#include "config.h"
#include "robot_setup.h"

extern ADC_HandleTypeDef hadc1;

/**
 * @brief  Change le mode du robot (ecriture atomique de g_mode, un seul ecrivain).
 * Appel : SupervisorTask
 */
static void set_mode(robot_mode_t m)
{
  if (m == g_mode) return;
  g_mode = m;                         /* ecriture 32 bits atomique */
}

/**
 * @brief  Mesure la tension de la batterie sur A0 a travers le pont diviseur.
 * Appel : SupervisorTask, 10 Hz
 *
 * Tension lue sur A0 (pont 20k/10k). Renvoie une valeur negative en cas d'echec.
 */
static float read_vbat_adc(void)
{
  HAL_ADC_Start(&hadc1);
  if (HAL_ADC_PollForConversion(&hadc1, 2) != HAL_OK) return -1.0f;
  uint32_t raw = HAL_ADC_GetValue(&hadc1);
  return (float)raw * (3.3f / 4095.0f) * VBAT_DIVIDER;
}

/**
 * @brief  Affiche le mode sur LED2 et les defauts sur LED1.
 * Appel : SupervisorTask
 */
static void leds(robot_mode_t m, uint32_t tick, bool imu_bad)
{
  GPIO_PinState ld2;
  switch (m) {
    case MODE_CALIB:        ld2 = ((tick / 100) & 1) ? GPIO_PIN_SET : GPIO_PIN_RESET; break; /* 5 Hz */
    case MODE_WAIT_UPRIGHT: ld2 = ((tick / 500) & 1) ? GPIO_PIN_SET : GPIO_PIN_RESET; break; /* 1 Hz */
    case MODE_BALANCE:      ld2 = GPIO_PIN_SET; break;
    case MODE_MOTOR_TEST:   ld2 = ((tick / 50) & 1) ? GPIO_PIN_SET : GPIO_PIN_RESET; break;
    default:                ld2 = GPIO_PIN_RESET; break;
  }
  HAL_GPIO_WritePin(LED2_GPIO_Port, LED2_Pin, ld2);
  GPIO_PinState ld1 = (m == MODE_FAULT || m == MODE_FALLEN) ? GPIO_PIN_SET : GPIO_PIN_RESET;
  if (imu_bad) ld1 = ((tick / 100) & 1) ? GPIO_PIN_SET : GPIO_PIN_RESET;  /* orientation fausse */
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, ld1);
}

/**
 * @brief  Surveille la boucle de commande, la batterie, l'IMU et le bouton, gere les
 *         transitions et rafraichit le chien de garde.
 * Appel : tache, priorite 4
 */
void SupervisorTask(void *arg)
{
  (void)arg;
#if USE_IWDG
  IWDG_HandleTypeDef hiwdg = {0};
  __HAL_DBGMCU_FREEZE_IWDG();               /* le chien de garde s'arrete au point d'arret */
  hiwdg.Instance = IWDG;
  hiwdg.Init.Prescaler = IWDG_PRESCALER_32; /* LSI 32 kHz / 32 = 1 kHz        */
  hiwdg.Init.Reload = 250;                  /* 250 ms                          */
  hiwdg.Init.Window = IWDG_WINDOW_DISABLE;
  HAL_IWDG_Init(&hiwdg);
#endif
  HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED);

  robot_state_t st = {0};
  app_cfg_t cfg;
  uint32_t upright_ms = 0, low_bat_ms = 0, test_ms = 0;
  int test_step = 0;                         /* essai au demarrage : 1 gauche, 2 droite */
  uint32_t last_hb = g_ctrl_heartbeat, last_imu_err = 0, imu_err_ms = 0;
  float vbat_f = VBAT_NOMINAL_V;
  uint32_t n = 0;
  bool calib_then_stop = !SETUP_AUTOSTART;
  bool boot_test = (SETUP_MOTOR_TEST_AT_BOOT != 0);
  uint8_t last_vbat_state = 0xFF;

  g_vbat = VBAT_NOMINAL_V;
  set_mode(MODE_CALIB);

  /* [RTOS-4] Periode exacte de 20 ms. */
  TickType_t last_wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SUP_PERIOD_MS));
    n++;

    /* -- 1. la boucle de commande tourne-t-elle ? -- */
    /* [RTOS-15] Le compteur doit avancer d'environ 4 entre deux passages (20 ms / 5 ms). */
    uint32_t hb = g_ctrl_heartbeat;
    bool ctrl_alive = (hb != last_hb) || g_cfg_saving;   /* pause tolere pendant l'ecriture flash */
    last_hb = hb;
    if (!ctrl_alive) {
      motors_enable(0);                       /* coupe le TB6612 sans passer par la tache bloquee */
      set_mode(MODE_FAULT);
    }
#if USE_IWDG
    if (ctrl_alive) HAL_IWDG_Refresh(&hiwdg); /* sinon reset materiel dans 250 ms */
#endif

    /* -- 2. batterie (10 Hz), filtre passe-bas --
     * Sous VBAT_ABSENT_V : pas de pont diviseur sur A0 (ou pas de batterie) ;
     * on utilise alors la tension nominale, sans jamais declencher de defaut. */
    if (n % 5 == 0) {
      cfg_get(&cfg);
      float v = cfg.vbat_mode ? read_vbat_adc() : -1.0f;
      uint8_t vs;
      if (v < VBAT_ABSENT_V) {
        vs = VBAT_NOT_MEASURED;
        vbat_f = VBAT_NOMINAL_V;
        low_bat_ms = 0;
      } else {
        if (last_vbat_state == VBAT_NOT_MEASURED || last_vbat_state == 0xFF) vbat_f = v;  /* 1re mesure */
        vbat_f += 0.2f * (v - vbat_f);
        low_bat_ms = (vbat_f < VBAT_LOW_V) ? low_bat_ms + 100 : 0;
        vs = (vbat_f < VBAT_LOW_V) ? VBAT_LOW : VBAT_OK;
      }
      g_vbat = vbat_f;
      g_vbat_state = vs;
      last_vbat_state = vs;
      if (low_bat_ms >= 2000 && g_mode != MODE_FAULT) set_mode(MODE_FAULT);
    }

    /* [RTOS-5] Peek lit sans retirer : la telemesure peut lire le meme etat. */
    xQueuePeek(xStateMailbox, &st, 0);

    /* -- 3. IMU muette ? -- */
    imu_err_ms = (st.imu_errors != last_imu_err) ? imu_err_ms + SUP_PERIOD_MS : 0;
    last_imu_err = st.imu_errors;
    if (imu_err_ms >= 200 && g_mode != MODE_FAULT) set_mode(MODE_FAULT);

    /* -- 4. bouton bleu -- */
    sup_req_t req;
    /* [RTOS-6] Delai 0 : on vide la file sans attendre, le superviseur garde sa periode. */
    while (xQueueReceive(xSupReqQueue, &req, 0) == pdPASS) {
      robot_mode_t m = g_mode;
      if (req != REQ_TOGGLE_RUN) continue;
      if (m == MODE_STOPPED) set_mode(MODE_WAIT_UPRIGHT);
      else if (m == MODE_BALANCE || m == MODE_WAIT_UPRIGHT || m == MODE_FALLEN) set_mode(MODE_STOPPED);
      else if (m == MODE_CALIB) calib_then_stop = true;          /* reste arrete apres la calibration */
      else if (m == MODE_MOTOR_TEST) { boot_test = false; set_mode(MODE_STOPPED); }
      else if (m == MODE_FAULT) {                                /* repart par une recalibration */
        motors_enable(1); low_bat_ms = 0; imu_err_ms = 0; calib_then_stop = true; set_mode(MODE_CALIB);
      }
    }

    /* -- 5. transitions automatiques -- */
    float ath = fabsf(st.theta);
    switch (g_mode) {
      case MODE_CALIB:
        /* st doit venir d'une periode faite en CALIB (sinon calib_done est l'ancien) */
        if (st.mode == MODE_CALIB && st.calib_done) {
          if (boot_test) {                    /* roue gauche 1 s, pause 1 s, roue droite 1 s */
            boot_test = false;
            test_step = 1; test_ms = 0; g_test_mask = 1u;
            set_mode(MODE_MOTOR_TEST);
          } else {
            set_mode(calib_then_stop ? MODE_STOPPED : MODE_WAIT_UPRIGHT);
          }
          calib_then_stop = false;
        }
        break;
      case MODE_WAIT_UPRIGHT:
        upright_ms = (ath < UPRIGHT_ANGLE_RAD) ? upright_ms + SUP_PERIOD_MS : 0;
        if (upright_ms >= UPRIGHT_HOLD_MS) {
          upright_ms = 0;
          if (st.imu_check >= 0) set_mode(MODE_BALANCE);   /* < 0 : LED1 clignote vite */
        }
        break;
      case MODE_BALANCE:
        if (ath > FALL_ANGLE_RAD) set_mode(MODE_FALLEN);
        break;
      case MODE_FALLEN:
        if (ath < 0.35f) set_mode(MODE_WAIT_UPRIGHT);
        break;
      case MODE_MOTOR_TEST:
        test_ms += SUP_PERIOD_MS;
        if (test_ms >= 2 * MOTOR_TEST_MS) {   /* 1 s de rotation + 1 s d'arret */
          if (test_step == 1) {
            test_step = 2; test_ms = 0; g_test_mask = 2u;   /* ControlTask repart de zero */
          } else {
            test_step = 0; g_test_mask = 0u;
            set_mode(MODE_STOPPED);
          }
        }
        break;
      default:
        break;
    }

    leds(g_mode, xTaskGetTickCount(), st.imu_check < 0);
  }
}
