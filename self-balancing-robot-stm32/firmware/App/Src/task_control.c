/**
 * @file    task_control.c
 * @brief   Boucle de commande a 200 Hz : IMU -> Kalman -> etat (observateur ou
 *          encodeurs) -> PID d'angle + PI de vitesse -> PWM.
 *
 * Periode garantie par vTaskDelayUntil (tick 1 ms). Tache de plus haute priorite :
 * aucune autre tache ne peut la retarder, seules les interruptions la preemptent.
 * Les calculs (loi de commande, observateur, Kalman, orientation de l'IMU) sont
 * dans controller.c, kalman.c et config.c, en C pur, testes sur PC par
 * tools/verify_firmware.py.
 *
 * Chaque periode de 5 ms, dans l'ordre :
 *   1 consignes, 2 lecture IMU, 3 encodeurs (option), 4 angle (Kalman),
 *   5 position et vitesse (observateur + capteurs de roue), 6 commande, 7 publication.
 *
 * Les reglages (orientation, sens des moteurs, offset, zone morte : robot_setup.h ;
 * gains : model_gains.h ou MATLAB) sont relus a chaque periode depuis la copie
 * partagee (config.h) : des gains envoyes par MATLAB prennent effet a la periode
 * suivante, sans redemarrer.
 */
#include <math.h>
#include <string.h>
#include "app.h"
#include "app_config.h"
#include "main.h"
#include "lsm6dsl.h"
#include "kalman.h"
#include "controller.h"
#include "drivers.h"
#include "config.h"
#include "robot_setup.h"
#include "speedsens.h"

#define TWO_PI       6.28318531f
#define VEL_WIN      4          /* moyenne glissante de la vitesse roue (20 ms, avec encodeurs) */

/**
 * @brief  Lit le compteur de cycles DWT du processeur (1 cycle = 8,33 ns a 120 MHz).
 * Appel : ControlTask
 */
static inline uint32_t cycles_now(void) { return DWT->CYCCNT; }

/**
 * @brief  Active le compteur de cycles DWT, utilise pour les durees et pour dater les fronts
 *         des capteurs.
 * Appel : ControlTask, une fois
 */
static void dwt_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
 * @brief  Aiguille les tensions gauche et droite vers les voies A et B du pont, avec le signe
 *         de chaque moteur.
 * Appel : ControlTask
 *
 * Tensions gauche / droite -> voies du pont H selon le cablage enregistre
 */
static void apply_motors(const app_cfg_t *c, float uL, float uR, float vbat)
{
  motor_ch_t chL = c->motor_swap ? MOTOR_CH_B : MOTOR_CH_A;
  motor_ch_t chR = c->motor_swap ? MOTOR_CH_A : MOTOR_CH_B;
  motor_set_voltage(chL, uL * (float)c->motor_l_sign, vbat, c->deadband);
  motor_set_voltage(chR, uR * (float)c->motor_r_sign, vbat, c->deadband);
}

/**
 * @brief  Copie les 8 gains des reglages vers la structure du regulateur.
 * Appel : ControlTask
 */
static void gains_from_cfg(const app_cfg_t *c, ctrl_gains_t *K)
{
  ctrl_gains_from_array(K, c->k);
}

/**
 * @brief  Boucle de commande : IMU, Kalman, observateur, odometrie, PID, PWM, publication de
 *         l'etat.
 * Appel : tache, priorite 6
 */
void ControlTask(void *arg)
{
  (void)arg;
  app_cfg_t cfg;
  ctrl_gains_t K;
  ctrl_ref_t ref;
  memset(&ref, 0, sizeof(ref));

  kalman_t kf;
  imu_sample_t imu;
  robot_state_t st;
  memset(&st, 0, sizeof(st));
  memset(&imu, 0, sizeof(imu));
  kalman_init(&kf, 0.0f, 0.0f, KF_Q_ANGLE, KF_Q_BIAS, KF_R_MEASURE);

  imucheck_t chk;
  imucheck_reset(&chk);

  /* calibration */
  uint32_t calib_n = 0;
  float gyro_sum = 0.0f, accang_sum = 0.0f;

  /* cinematique roues */
#if USE_ENCODERS
  int32_t cnt_L = 0, cnt_R = 0;
  float dL_hist[VEL_WIN] = {0}, dR_hist[VEL_WIN] = {0};
  int vel_idx = 0;
#else
  observer_t obs;                       /* vitesse et position estimees par le modele moteur */
  observer_reset(&obs);
  float u_prev = 0.0f;
  float spd_scale = 1.0f;               /* vitesse par volt reelle / modele (capteurs) */
  int spd_scale_loaded = 0;
  float psi_int = 0.0f, yaw_sum = 0.0f, yaw_bias = 0.0f;
#if USE_SPEED_SENSORS
  /* odometrie par les capteurs de vitesse (voie A = PA0, voie B = PA6) */
  odo_wheel_t odo[2];
  odo_reset(&odo[0], 0.0f); odo_reset(&odo[1], 0.0f);
  uint32_t odo_cnt_prev[2] = { g_spd[0].count, g_spd[1].count };
  bool odo_active = false;
#endif
#endif
  float x_dot_prev = 0.0f, xdd_f = 0.0f;
  float x_home = 0.0f;                  /* point de depart (retour au point de depart) */

  /* essai moteur */
  uint32_t test_t0 = 0;
  uint8_t test_mask_prev = 0u;
  robot_mode_t prev_mode = MODE_CALIB;

  bool imu_ok = lsm6dsl_init();
#if USE_ENCODERS
  encoders_init();
#endif
  motors_init();
  dwt_init();
  const float us_per_cycle = 1e6f / (float)SystemCoreClock;

  /* [RTOS-4] Periode exacte : last_wake avance de 5 ms a chaque tour, quelle que soit la duree du calcul. */
  /* Avec vTaskDelay(5), la duree du calcul s'ajouterait a la periode et la boucle deriverait. */
  TickType_t last_wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(CTRL_PERIOD_MS));
    uint32_t c0 = cycles_now();
    HAL_GPIO_WritePin(DBG_LOOP_GPIO_Port, DBG_LOOP_Pin, GPIO_PIN_SET);   /* creneau visible a l'oscilloscope */

    robot_mode_t mode = g_mode;         /* [RTOS-12] une seule lecture : le mode ne change pas en cours de cycle */
    cfg_get(&cfg);                      /* [RTOS-11] reglages en service, copies en section critique */
    if (!spd_scale_loaded) {            /* facteur de vitesse sauvegarde (S) */
      spd_scale = cfg.spd_scale; g_spd_scale = spd_scale; spd_scale_loaded = 1;
    }
    gains_from_cfg(&cfg, &K);

    /* ---- 1. consignes de mouvement (robot_setup.h) ---- */
    ref.v_cmd = ctrl_clampf(SETUP_SPEED_MS, -V_REF_MAX, V_REF_MAX);
    ref.yaw_rate_ref = ctrl_clampf(SETUP_TURN_RADS, -YAW_RATE_MAX, YAW_RATE_MAX);

    /* ---- 2. IMU ---- */
    if (!imu_ok) imu_ok = lsm6dsl_init();
    bool fresh = imu_ok && lsm6dsl_read(&imu);   /* [RTOS-10] la tache dort pendant le transfert I2C */
    if (!fresh) st.imu_errors++;
    for (int i = 0; i < 3; i++) { g_imu_raw[i] = imu.acc[i]; g_imu_raw[3 + i] = imu.gyro[i]; }
    imu_robot_t m;
    cfg_map_imu(&cfg, imu.acc, imu.gyro, &m);
    const float a_fwd = m.a_fwd, a_up = m.a_up, gyro = m.gyro_pitch, gyro_yaw = m.gyro_yaw;

#if USE_ENCODERS
    /* ---- 3. encodeurs : rotation roue / chassis ---- */
    int32_t dL = encoder_delta(WHEEL_L), dR = encoder_delta(WHEEL_R);
    cnt_L += dL; cnt_R += dR;
    dL_hist[vel_idx] = (float)dL; dR_hist[vel_idx] = (float)dR;
    vel_idx = (vel_idx + 1) % VEL_WIN;
    float sL = 0.0f, sR = 0.0f;
    for (int i = 0; i < VEL_WIN; i++) { sL += dL_hist[i]; sR += dR_hist[i]; }
    const float rad_per_cnt = TWO_PI / ENC_CPR_WHEEL;
    float wL = sL / VEL_WIN * rad_per_cnt / CTRL_TS;     /* rad/s, roue par rapport au chassis */
    float wR = sR / VEL_WIN * rad_per_cnt / CTRL_TS;
    float phiL = (float)cnt_L * rad_per_cnt, phiR = (float)cnt_R * rad_per_cnt;
#endif

    /* ---- 4. estimation de l'angle (Kalman) ---- */
    if (mode == MODE_CALIB && prev_mode != MODE_CALIB) {   /* recalibration demandee */
      calib_n = 0; gyro_sum = 0.0f; accang_sum = 0.0f; st.calib_done = false;
      imucheck_reset(&chk);
#if !USE_ENCODERS
      yaw_sum = 0.0f; psi_int = 0.0f;
#endif
    }
    float theta_acc;
    if (mode == MODE_CALIB) {
      theta_acc = atan2f(-a_fwd, a_up);
      if (fresh && !st.calib_done) {
        if (fabsf(gyro) > CALIB_MOTION_RAD_S || fabsf(gyro_yaw) > CALIB_MOTION_RAD_S) {
          calib_n = 0; gyro_sum = 0.0f; accang_sum = 0.0f;   /* robot bouge : on recommence */
#if !USE_ENCODERS
          yaw_sum = 0.0f;
#endif
        } else {
          gyro_sum += gyro; accang_sum += theta_acc; calib_n++;
#if !USE_ENCODERS
          yaw_sum += gyro_yaw;
#endif
        }
      }
      if (calib_n >= CALIB_SAMPLES && !st.calib_done) {
        kalman_init(&kf, accang_sum / (float)calib_n, gyro_sum / (float)calib_n,
                    KF_Q_ANGLE, KF_Q_BIAS, KF_R_MEASURE);
#if !USE_ENCODERS
        yaw_bias = yaw_sum / (float)calib_n;
#endif
        st.calib_done = true;
      }
    } else {
      /* compensation de l'acceleration lineaire de la carte (base + centripete) */
      float th = kf.angle, thd = kf.rate;
      float af = a_fwd - xdd_f * cosf(th);
      float au = a_up - xdd_f * sinf(th) + IMU_HEIGHT_M * thd * thd;
      theta_acc = atan2f(-af, au);
      if (fresh && st.calib_done) kalman_update(&kf, theta_acc, gyro, CTRL_TS);
    }

    float theta = st.calib_done ? kf.angle - cfg.angle_offset : theta_acc;
    float theta_dot = st.calib_done ? kf.rate : gyro;

    /* coherence gyro / accelerometre pendant qu'on manipule le robot (moteurs coupes) */
    if (st.calib_done && fresh && mode != MODE_BALANCE && mode != MODE_MOTOR_TEST)
      st.imu_check = (int8_t)imucheck_step(&chk, gyro - kf.bias, atan2f(-a_fwd, a_up), CTRL_TS);

    /* ---- 5. etat du robot ---- */
    ctrl_state_t s;
    s.theta = theta;
    s.theta_dot = theta_dot;
#if USE_ENCODERS
    float phi = 0.5f * (phiL + phiR);
    s.x = WHEEL_RADIUS_M * (phi + theta);
    s.x_dot = WHEEL_RADIUS_M * (0.5f * (wL + wR) + theta_dot);
    s.psi = WHEEL_RADIUS_M * (phiR - phiL) / WHEEL_TRACK_M;
    s.psi_dot = WHEEL_RADIUS_M * (wR - wL) / WHEEL_TRACK_M;
    s.wL = wL; s.wR = wR;
#else
    observer_step(&obs, theta, theta_dot, spd_scale * u_prev);  /* tension du cycle precedent */
    s.psi_dot = st.calib_done ? gyro_yaw - yaw_bias : 0.0f;   /* lacet par le gyroscope vertical */
#if USE_SPEED_SENSORS
    {
      /* fronts du cycle, par voie du pont H */
      uint32_t d[2];
      for (int ch = 0; ch < 2; ch++) {
        uint32_t c = g_spd[ch].count;
        d[ch] = c - odo_cnt_prev[ch];
        odo_cnt_prev[ch] = c;
      }
      if (SETUP_WHEEL_ODOMETRY && mode == MODE_BALANCE) {
        const int chL = cfg.motor_swap ? MOTOR_CH_B : MOTOR_CH_A;
        const int chR = cfg.motor_swap ? MOTOR_CH_A : MOTOR_CH_B;
        const bool okL = g_spd[chL].count >= SPD_PRESENT_COUNT, okR = g_spd[chR].count >= SPD_PRESENT_COUNT;
        if (prev_mode != MODE_BALANCE) odo_active = false;
        if (!odo_active && (okL || okR)) {
          /* capteurs vus : l'odometrie demarre a la position estimee actuelle */
          float phi0 = obs.x / WHEEL_RADIUS_M - theta;
          odo_reset(&odo[0], phi0); odo_reset(&odo[1], phi0);
          odo_active = true;
        } else if (odo_active) {
          const float w = obs.x_dot / WHEEL_RADIUS_M - theta_dot;            /* roue / chassis */
          const float dw = 0.5f * WHEEL_TRACK_M * s.psi_dot / WHEEL_RADIUS_M;
          const float rad_per_edge = TWO_PI / (float)SPD_COUNTS_PER_REV;
          odo_add(&odo[chL], d[chL], w - dw, ODO_W_DIR_MIN, rad_per_edge);
          odo_add(&odo[chR], d[chR], w + dw, ODO_W_DIR_MIN, rad_per_edge);
          float phi = (okL && okR) ? 0.5f * (odo[chL].phi + odo[chR].phi) : (okL ? odo[chL].phi : odo[chR].phi);
          observer_correct(&obs, WHEEL_RADIUS_M * (phi + theta), ODO_LX, ODO_LV, CTRL_TS);
        }
      }
    }
#endif
    s.x = obs.x;
    s.x_dot = obs.x_dot;
    psi_int += s.psi_dot * CTRL_TS;
    s.psi = psi_int;
    s.wL = (s.x_dot - 0.5f * WHEEL_TRACK_M * s.psi_dot) / WHEEL_RADIUS_M - theta_dot;
    s.wR = (s.x_dot + 0.5f * WHEEL_TRACK_M * s.psi_dot) / WHEEL_RADIUS_M - theta_dot;
#if USE_SPEED_SENSORS
    if (mode == MODE_BALANCE && fabsf(ref.v_ref) > SPD_ADAPT_VREF_MIN && fabsf(s.psi_dot) < 0.5f) {
      /* capteurs optiques (vitesse sans le sens) : recalage lent de la vitesse par volt */
      const uint32_t nowc = DWT->CYCCNT;
      const float cps = (float)SystemCoreClock;
      float sum = 0.0f;
      int n_ok = 0;
      for (int ch = 0; ch < 2; ch++) {
        if (g_spd[ch].count >= SPD_PRESENT_COUNT) {
          sum += spd_rate(&g_spd[ch], nowc, cps, SPD_COUNTS_PER_REV, SPD_TIMEOUT_S);
          n_ok++;
        }
      }
      if (n_ok > 0 && spd_adapt(&spd_scale, sum / (float)n_ok, 0.5f * (s.wL + s.wR), theta_dot,
                                SPD_ADAPT_W_MIN, SPD_ADAPT_THD_MAX, CTRL_TS, SPD_ADAPT_TAU_S,
                                SPD_SCALE_MIN, SPD_SCALE_MAX))
        g_spd_scale = spd_scale;
    }
#endif
#endif
    xdd_f += XDD_LPF_ALPHA * ((s.x_dot - x_dot_prev) / CTRL_TS - xdd_f);
    x_dot_prev = s.x_dot;

    /* ---- 6. commande ---- */
    float uL = 0.0f, uR = 0.0f;
    float vbat = g_vbat;
    if (mode == MODE_BALANCE) {
      if (prev_mode != MODE_BALANCE) { ctrl_start(&ref, s.x, s.psi); x_home = s.x; }   /* demarrage sans a-coup */
#if USE_SPEED_SENSORS
      if (SETUP_RETURN_HOME && SETUP_WHEEL_ODOMETRY && SETUP_SPEED_MS == 0.0f && odo_active)
        ref.v_cmd = ctrl_home_speed(x_home, s.x, HOME_GAIN, SETUP_RETURN_SPEED_MS);
#endif
      ctrl_update_refs(&ref, CTRL_TS);
      ctrl_compute(&K, &ref, &s, vbat - DRIVER_DROP_V, CTRL_TS, &uL, &uR);
      apply_motors(&cfg, uL, uR, vbat);
    } else if (mode == MODE_MOTOR_TEST) {
      uint32_t now = xTaskGetTickCount();
      uint8_t mask = g_test_mask;
      if (prev_mode != MODE_MOTOR_TEST || mask != test_mask_prev) test_t0 = now;   /* nouvelle roue */
      test_mask_prev = mask;
      uint32_t el = now - test_t0;
      float v = (el < pdMS_TO_TICKS(MOTOR_TEST_MS)) ? MOTOR_TEST_V : 0.0f;
      uL = (mask & 1u) ? v : 0.0f;
      uR = (mask & 2u) ? v : 0.0f;
      apply_motors(&cfg, uL, uR, vbat);
    } else {
      motors_coast();
      ref.v_ref = 0.0f;                 /* la rampe repart de 0 au prochain demarrage */
      ref.i_th = 0.0f;
      ref.u_v = 0.0f;
#if !USE_ENCODERS
      observer_reset(&obs);            /* moteurs libres : rien a estimer */
#endif
    }
#if !USE_ENCODERS
    u_prev = (mode == MODE_BALANCE) ? 0.5f * (uL + uR) : 0.0f;  /* tension moyenne demandee */
#endif
    prev_mode = mode;

    /* ---- 7. publication de l'etat ---- */
    st.t_ms = xTaskGetTickCount();
    st.mode = mode;
    st.theta = theta;  st.theta_acc = theta_acc;  st.theta_dot = theta_dot;
    st.u_v = ref.u_v;
    st.gyro_bias = st.calib_done ? kf.bias : 0.0f;
    st.x = s.x; st.x_dot = s.x_dot; st.psi = s.psi; st.psi_dot = s.psi_dot;
    st.wL = s.wL; st.wR = s.wR; st.uL = uL; st.uR = uR; st.vbat = vbat;
    uint32_t us = (uint32_t)((float)(cycles_now() - c0) * us_per_cycle);
    st.exec_us = us;
    if (us > st.exec_max_us) st.exec_max_us = us;
    xQueueOverwrite(xStateMailbox, &st);   /* [RTOS-5] remplace l'ancien etat, ne bloque jamais */
    g_ctrl_heartbeat++;                    /* [RTOS-15] preuve de vie, lue par le superviseur   */

    HAL_GPIO_WritePin(DBG_LOOP_GPIO_Port, DBG_LOOP_Pin, GPIO_PIN_RESET);
  }
}
