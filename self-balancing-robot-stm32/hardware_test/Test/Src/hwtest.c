/**
 * @file    hwtest.c
 * @brief   Programme de test du materiel (voir hwtest.h). Sans FreeRTOS :
 *          tout est fait en sequence, les mesures en attente active.
 *
 * Messages au PC (une ligne chacun) :
 *   [ OK ] nom : detail      test reussi
 *   [FAIL] nom : detail      test rate, avec ce qu'il faut verifier
 *   [INFO] nom : detail      information ou action a faire / a regarder
 *   RESULT ok=.. fail=.. info=..   fin du test (lu par tools/hw_test_monitor.py)
 *   LIVE ...                 mesures en direct, 5 fois par seconde
 *
 * Touches (dans le terminal ou le script) :
 *   r  refaire tout le test        m  refaire le test des moteurs
 *   a  voie A en avant 2 s         b  voie B en avant 2 s
 *   l  mesures en direct on/off    h  aide
 *   p  broches fixes 8 s par voie, pour mesurer au multimetre
 */
#include <math.h>
#include <string.h>
#include "main.h"
#include "hwtest.h"
#include "textutil.h"
#include "config.h"
#include "app_config.h"

extern I2C_HandleTypeDef  hi2c2;
extern TIM_HandleTypeDef  htim2;
extern UART_HandleTypeDef huart1;
extern ADC_HandleTypeDef  hadc1;

volatile int g_cfg_ecc_error = 0;          /* positionne par NMI_Handler */

#define RAD2DEG       57.2957795f
#define IMU_ADDR      0xD4                 /* LSM6DSL : 0x6A << 1 */
#define GYRO_SENS     (0.0175f / RAD2DEG)  /* rad/s par LSB a +-500 dps */
#define ACC_SENS      (0.000122f * 9.80665f)
#define TEST_V        3.0f                 /* tension moteur pendant le test */

/* ------------------------------------------------------------------ */
/* Sortie texte vers le PC                                            */
/* ------------------------------------------------------------------ */
static char line[200];
static size_t pos;

static void pr_flush(void)
{
  if (pos) HAL_UART_Transmit(&huart1, (uint8_t *)line, (uint16_t)pos, 200);
  pos = 0;
}
static void pr_s(const char *s)
{
  while (*s) { if (pos >= sizeof(line) - 2) pr_flush(); line[pos++] = *s++; }
}
static void pr_f(float v, int d) { char t[24]; fmt_float(t, v, d); pr_s(t); }
static void pr_u(uint32_t v)     { char t[12]; fmt_u32(t, v); pr_s(t); }
static void pr_hex8(uint8_t v)
{
  const char *h = "0123456789ABCDEF";
  const char t[5] = { '0', 'x', h[v >> 4], h[v & 15], 0 };
  pr_s(t);
}
static void pr_nl(void) { pr_s("\r\n"); pr_flush(); }

static int n_ok, n_fail, n_info;

/* Debut d'une ligne de resultat : 1 = OK, 0 = FAIL, -1 = INFO */
static void res(int ok, const char *name)
{
  pr_s(ok > 0 ? "[ OK ] " : ok == 0 ? "[FAIL] " : "[INFO] ");
  pr_s(name);
  pr_s(" : ");
  if (ok > 0) n_ok++; else if (ok == 0) n_fail++; else n_info++;
}

/* ------------------------------------------------------------------ */
/* Clavier (reception sous interruption) et bouton, capteurs (EXTI)    */
/* ------------------------------------------------------------------ */
static uint8_t rx_byte;
static volatile int rx_key = 0;
static volatile int btn_count = 0;
static volatile uint32_t spd_cnt[2], spd_last[2];

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
  if (h->Instance == USART1) { rx_key = rx_byte; HAL_UART_Receive_IT(&huart1, &rx_byte, 1); }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
  if (h->Instance == USART1) HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  uint32_t now = DWT->CYCCNT;
  int ch = (pin == SPD_A_Pin) ? 0 : (pin == SPD_B_Pin) ? 1 : -1;
  if (ch >= 0) {
    if (now - spd_last[ch] >= SPD_MIN_EDGE_CYCLES) { spd_last[ch] = now; spd_cnt[ch]++; }
    return;
  }
  if (pin == USER_BTN_Pin) btn_count++;
}

static int take_key(void) { int k = rx_key; rx_key = 0; return k; }

/* ------------------------------------------------------------------ */
/* IMU LSM6DSL en mode bloquant                                        */
/* ------------------------------------------------------------------ */
static uint32_t imu_errors;

static int imu_write(uint8_t reg, uint8_t v)
{
  return HAL_I2C_Mem_Write(&hi2c2, IMU_ADDR, reg, I2C_MEMADD_SIZE_8BIT, &v, 1, 10) == HAL_OK;
}

static int imu_init(uint8_t *who)
{
  *who = 0;
  if (HAL_I2C_Mem_Read(&hi2c2, IMU_ADDR, 0x0F, I2C_MEMADD_SIZE_8BIT, who, 1, 10) != HAL_OK) return 0;
  if (*who != 0x6A) return 0;
  return imu_write(0x12, 0x44) && imu_write(0x10, 0x68) && imu_write(0x11, 0x64);
}

static int imu_read(float acc[3], float gyro[3])
{
  uint8_t b[12];
  if (HAL_I2C_Mem_Read(&hi2c2, IMU_ADDR, 0x22, I2C_MEMADD_SIZE_8BIT, b, 12, 5) != HAL_OK) {
    imu_errors++;
    return 0;
  }
  for (int i = 0; i < 3; i++) {
    gyro[i] = (float)(int16_t)(b[2 * i] | (b[2 * i + 1] << 8)) * GYRO_SENS;
    acc[i]  = (float)(int16_t)(b[6 + 2 * i] | (b[7 + 2 * i] << 8)) * ACC_SENS;
  }
  return 1;
}

/* Statistiques sur une duree : moyenne et ecart type par axe */
typedef struct { float am[3], gm[3], gsd[3], asd[3]; int n; } imu_stats_t;

static void imu_measure(imu_stats_t *st, uint32_t ms)
{
  float sa[3] = {0}, sa2[3] = {0}, sg[3] = {0}, sg2[3] = {0}, a[3], g[3];
  int n = 0;
  uint32_t t0 = HAL_GetTick();
  while (HAL_GetTick() - t0 < ms) {
    if (imu_read(a, g)) {
      for (int i = 0; i < 3; i++) { sa[i] += a[i]; sa2[i] += a[i] * a[i]; sg[i] += g[i]; sg2[i] += g[i] * g[i]; }
      n++;
    }
    HAL_Delay(4);
  }
  st->n = n;
  for (int i = 0; i < 3; i++) {
    float m = n ? sa[i] / (float)n : 0.0f, v = n ? sa2[i] / (float)n - m * m : 0.0f;
    st->am[i] = m; st->asd[i] = sqrtf(v > 0.0f ? v : 0.0f);
    m = n ? sg[i] / (float)n : 0.0f; v = n ? sg2[i] / (float)n - m * m : 0.0f;
    st->gm[i] = m; st->gsd[i] = sqrtf(v > 0.0f ? v : 0.0f);
  }
}

static float max3(const float v[3])
{
  float m = fabsf(v[0]);
  if (fabsf(v[1]) > m) m = fabsf(v[1]);
  if (fabsf(v[2]) > m) m = fabsf(v[2]);
  return m;
}

/* ------------------------------------------------------------------ */
/* Batterie (A0 = PC5, pont 20k/10k)                                   */
/* ------------------------------------------------------------------ */
static float vbat_read(void)
{
  float s = 0.0f;
  for (int i = 0; i < 8; i++) {
    HAL_ADC_Start(&hadc1);
    if (HAL_ADC_PollForConversion(&hadc1, 5) != HAL_OK) return -1.0f;
    s += (float)HAL_ADC_GetValue(&hadc1);
  }
  return s / 8.0f * (3.3f / 4095.0f) * VBAT_DIVIDER;
}

/* ------------------------------------------------------------------ */
/* Moteurs (meme logique que le robot, drivers.c)                       */
/* ------------------------------------------------------------------ */
static float vbat_used = VBAT_NOMINAL_V;

static void motors_off(void)
{
  __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 0);
  __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, 0);
  HAL_GPIO_WritePin(MOT_L_IN1_GPIO_Port, MOT_L_IN1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_L_IN2_GPIO_Port, MOT_L_IN2_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_R_IN1_GPIO_Port, MOT_R_IN1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_R_IN2_GPIO_Port, MOT_R_IN2_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_STBY_GPIO_Port, MOT_STBY_Pin, GPIO_PIN_RESET);
}

/* ch : 0 = voie A (PA15 PWM, PD14, PA3), 1 = voie B (PA2 PWM, PA4, PB2) */
static void motor_set(int ch, float volts)
{
  float vs = vbat_used - DRIVER_DROP_V;
  if (vs < 1.0f) vs = 1.0f;
  float duty = fabsf(volts) / vs;
  if (duty > 1.0f) duty = 1.0f;
  uint32_t top = __HAL_TIM_GET_AUTORELOAD(&htim2) + 1U;
  uint32_t on = (uint32_t)(duty * (float)top);
  int fwd = volts >= 0.0f;
  uint32_t chan = ch ? TIM_CHANNEL_3 : TIM_CHANNEL_1;
  GPIO_TypeDef *p1 = ch ? MOT_R_IN1_GPIO_Port : MOT_L_IN1_GPIO_Port;
  uint16_t b1 = ch ? MOT_R_IN1_Pin : MOT_L_IN1_Pin;
  GPIO_TypeDef *p2 = ch ? MOT_R_IN2_GPIO_Port : MOT_L_IN2_GPIO_Port;
  uint16_t b2 = ch ? MOT_R_IN2_Pin : MOT_L_IN2_Pin;
#if MOTOR_DRIVER == DRIVER_L298N
  /* PWM sur IN1/IN3, sens sur IN2/IN4 (PD14 / PA4), ENA/ENB (PA3 / PB2) a 1 */
  HAL_GPIO_WritePin(p1, b1, fwd ? GPIO_PIN_RESET : GPIO_PIN_SET);
  __HAL_TIM_SET_COMPARE(&htim2, chan, fwd ? on : top - on);
  HAL_GPIO_WritePin(p2, b2, GPIO_PIN_SET);
#else
  HAL_GPIO_WritePin(MOT_STBY_GPIO_Port, MOT_STBY_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(p1, b1, fwd ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(p2, b2, fwd ? GPIO_PIN_RESET : GPIO_PIN_SET);
  __HAL_TIM_SET_COMPARE(&htim2, chan, on);
#endif
}

/* Fait tourner une voie pendant ms et mesure impulsions, vibrations, erreurs I2C */
typedef struct { uint32_t pulses[2]; uint32_t i2c_err; float vib; float secs; } run_t;

/* impulsions comptees seulement en regime etabli (apres 200 ms de demarrage) */
static void motor_run(int ch, float volts, uint32_t ms, run_t *r)
{
  uint32_t e0 = imu_errors;
  imu_stats_t st;
  motor_set(ch, volts);
  HAL_Delay(200);                         /* demarrage */
  uint32_t c0 = spd_cnt[0], c1 = spd_cnt[1], t0 = HAL_GetTick();
  imu_measure(&st, ms - 200);
  r->pulses[0] = spd_cnt[0] - c0;
  r->pulses[1] = spd_cnt[1] - c1;
  r->secs = (float)(HAL_GetTick() - t0) / 1000.0f;
  motors_off();
  HAL_Delay(400);                         /* arret complet avant la suite */
  r->i2c_err = imu_errors - e0;
  r->vib = max3(st.gsd);
}

static float rpm_of(uint32_t pulses, float secs)
{
  return secs > 0.0f ? (float)pulses / (float)SPD_COUNTS_PER_REV / secs * 60.0f : 0.0f;
}

/* ------------------------------------------------------------------ */
/* Tests                                                               */
/* ------------------------------------------------------------------ */
static float rest_vib = 0.0f;
static int have_sensor[2];

static void test_motor_channel(int ch)
{
  const char *vname = ch ? "voie B (OUT3/OUT4)" : "voie A (OUT1/OUT2)";
  const char *pin_me = ch ? "PA6" : "PA0", *pin_other = ch ? "PA0" : "PA6";
  for (int dir = 0; dir < 2; dir++) {
    run_t r;
    pr_s("[INFO] moteur "); pr_s(vname); pr_s(dir ? " EN ARRIERE" : " EN AVANT");
    pr_s(" 1,5 s a 3 V : regarde la roue"); pr_nl(); n_info++;
    motor_run(ch, dir ? -TEST_V : TEST_V, 1500, &r);

    res(r.i2c_err == 0, "IMU pendant le moteur");
    if (r.i2c_err == 0) pr_s("aucune erreur I2C");
    else { pr_u(r.i2c_err); pr_s(" erreurs I2C : parasites du moteur, eloigne ses fils de la carte, 100 nF sur le moteur"); }
    pr_nl();

    res(-1, "vibrations");
    pr_f(r.vib * RAD2DEG, 2); pr_s(" deg/s (au repos "); pr_f(rest_vib * RAD2DEG, 2); pr_s(")");
    if (r.vib > 2.0f * rest_vib + 0.002f) pr_s(" -> le moteur semble tourner");
    else pr_s(" -> peu de vibration : le moteur tourne-t-il ? (fils OUT, cavalier ENA/ENB retire, batterie)");
    pr_nl();

    uint32_t me = r.pulses[ch], other = r.pulses[1 - ch];
    if (me >= 8u && other < 4u) {
      res(1, ch ? "capteur de vitesse PA6" : "capteur de vitesse PA0");
      pr_u(me); pr_s(" fronts sur "); pr_s(pin_me); pr_s(" (");
      pr_f(rpm_of(me, r.secs), 0); pr_s(" tr/min de roue), ");
      pr_u(other); pr_s(" sur "); pr_s(pin_other);
      have_sensor[ch] = 1;
    } else if (me < 4u && other >= 8u) {
      res(0, ch ? "capteur de vitesse PA6" : "capteur de vitesse PA0");
      pr_u(other); pr_s(" fronts sur "); pr_s(pin_other); pr_s(" au lieu de "); pr_s(pin_me);
      pr_s(" : echange les fils D0 des deux capteurs (ou des deux moteurs)");
    } else if (me < 4u && other < 4u) {
      res(-1, ch ? "capteur de vitesse PA6" : "capteur de vitesse PA0");
      pr_s("aucun front : pas de capteur, ou VCC/GND/D0, disque dans la fente, reglage du potentiometre");
    } else {
      res(0, ch ? "capteur de vitesse PA6" : "capteur de vitesse PA0");
      pr_u(me); pr_s(" sur "); pr_s(pin_me); pr_s(", "); pr_u(other); pr_s(" sur "); pr_s(pin_other);
      pr_s(" : les deux comptent, fils D0 croises ou parasites");
    }
    pr_nl();
  }
}

static void run_motor_tests(void)
{
  pr_s("[INFO] moteurs : robot pose sur une boite, roues dans le vide !"); pr_nl(); n_info++;
  HAL_Delay(1500);
  test_motor_channel(0);
  test_motor_channel(1);
  pr_s("[INFO] a noter pour le robot : la voie dont la roue est a GAUCHE (vu de derriere) est le moteur gauche ;"); pr_nl();
  pr_s("[INFO] si c'est la voie B, le robot le corrigera avec la commande m x"); pr_nl();
}

static void full_test(void)
{
  n_ok = n_fail = n_info = 0;
  imu_errors = 0;
  pr_nl();
  pr_s("==================================================="); pr_nl();
  pr_s("  TEST MATERIEL - robot auto-equilibre STM32L4S5"); pr_nl();
  pr_s("  robot pose sur une boite, roues libres, ne pas toucher"); pr_nl();
  pr_s("==================================================="); pr_nl();

  res(1, "liaison USB / port serie"); pr_s("tu lis ce message : 115200 bauds OK"); pr_nl();
  res(SystemCoreClock == 120000000u, "horloge");
  pr_u(SystemCoreClock / 1000000u); pr_s(" MHz (attendu 120)"); pr_nl();

  uint8_t who;
  int imu_ok = imu_init(&who);
  res(imu_ok, "IMU LSM6DSL (I2C2 PB10/PB11)");
  pr_s("WHO_AM_I = "); pr_hex8(who); pr_s(imu_ok ? " (attendu 0x6A)" : " attendu 0x6A : mauvaise carte ou bus I2C en panne");
  pr_nl();

  if (imu_ok) {
    HAL_Delay(100);
    imu_stats_t st;
    imu_errors = 0;
    imu_measure(&st, 1000);
    float g = sqrtf(st.am[0] * st.am[0] + st.am[1] * st.am[1] + st.am[2] * st.am[2]);
    res(imu_errors == 0 && st.n > 150, "lecture IMU");
    pr_u((uint32_t)st.n); pr_s(" mesures en 1 s, "); pr_u(imu_errors); pr_s(" erreurs"); pr_nl();
    res(g > 9.0f && g < 10.6f, "accelerometre");
    pr_s("X "); pr_f(st.am[0], 2); pr_s("  Y "); pr_f(st.am[1], 2); pr_s("  Z "); pr_f(st.am[2], 2);
    pr_s(" m/s2, |g| = "); pr_f(g, 2); pr_s(" (attendu 9,81)"); pr_nl();
    int up = 0;
    for (int i = 1; i < 3; i++) if (fabsf(st.am[i]) > fabsf(st.am[up])) up = i;
    res(-1, "axe vers le haut");
    pr_s(st.am[up] > 0 ? "+" : "-"); pr_s(up == 0 ? "X" : up == 1 ? "Y" : "Z");
    pr_s(" (le robot l'apprendra avec a / f)"); pr_nl();
    float bias = max3(st.gm), noise = max3(st.gsd);
    rest_vib = noise;
    res(bias < 0.15f && noise < 0.05f, "gyroscope");
    pr_s("derive max "); pr_f(bias * RAD2DEG, 2); pr_s(" deg/s, bruit "); pr_f(noise * RAD2DEG, 2);
    pr_s(" deg/s"); if (!(bias < 0.15f && noise < 0.05f)) pr_s(" : le robot bougeait ?");
    pr_nl();
  }

  float vb = vbat_read();
  if (vb < VBAT_ABSENT_V) {
    res(-1, "batterie (A0 = PC5)"); pr_s("non mesuree : rien sur A0 (le robot supposera 7,4 V)");
    vbat_used = VBAT_NOMINAL_V;
  } else {
    res(vb >= VBAT_LOW_V, "batterie (A0 = PC5)");
    pr_f(vb, 2); pr_s(" V"); if (vb < VBAT_LOW_V) pr_s(" : faible, recharge");
    vbat_used = vb;
  }
  pr_nl();

  app_cfg_t c;
  uint32_t addr = (FLASH->OPTR & FLASH_OPTR_DBANK) ? 0x081FF000u : 0x081FE000u;
  g_cfg_ecc_error = 0;
  memcpy(&c, (const void *)addr, sizeof(c));
  int valid = !g_cfg_ecc_error && cfg_valid(&c);
  res(-1, "reglages du robot en flash");
  if (valid) {
    pr_s("valides : avant "); pr_s(c.acc_fwd_sign > 0 ? "+" : "-"); pr_s(c.acc_fwd_axis == 0 ? "X" : c.acc_fwd_axis == 1 ? "Y" : "Z");
    pr_s(", zone morte "); pr_f(c.deadband, 2); pr_s(" V, moteurs ");
    pr_s(c.motor_swap ? "echanges" : "normaux");
    pr_s(" (le programme de test ne les modifie pas)");
  } else {
    pr_s("aucun (normal avant la premiere sauvegarde S du robot)");
  }
  pr_nl();

  res(-1, "LED"); pr_s("LED1 et LED2 clignotent 3 fois : regarde la carte"); pr_nl();
  for (int i = 0; i < 6; i++) {
    HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);
    HAL_GPIO_TogglePin(LED2_GPIO_Port, LED2_Pin);
    HAL_Delay(250);
  }

  pr_s("[INFO] bouton : appuie sur le bouton BLEU (B2) dans les 10 s..."); pr_nl();
  int b0 = btn_count;
  uint32_t t0 = HAL_GetTick();
  while (btn_count == b0 && HAL_GetTick() - t0 < 10000u) { }
  res(btn_count != b0 ? 1 : -1, "bouton bleu (PC13)");
  pr_s(btn_count != b0 ? "appui detecte" : "pas d'appui en 10 s (test saute)"); pr_nl();
  HAL_Delay(300);

  if (imu_ok) run_motor_tests();
  else { res(0, "moteurs"); pr_s("test saute : l'IMU ne repond pas"); pr_nl(); }

  pr_s("==================================================="); pr_nl();
  pr_s("RESULT ok="); pr_u((uint32_t)n_ok); pr_s(" fail="); pr_u((uint32_t)n_fail);
  pr_s(" info="); pr_u((uint32_t)n_info); pr_nl();
  pr_s(n_fail ? "=> corrige chaque [FAIL] ci-dessus, puis touche r pour refaire le test"
              : "=> materiel OK. Verifie les lignes [INFO] (sens des roues), puis flashe le robot (balbot_lite.bin)");
  pr_nl();
  pr_s("touches : r test complet, m moteurs, a / b voie A / B 2 s, p broches (multimetre), l direct on/off, h aide"); pr_nl();
}

static void live_line(void)
{
  static uint32_t lc[2], lt;
  float a[3] = {0}, g[3] = {0};
  int ok = imu_read(a, g);
  uint32_t now = HAL_GetTick(), dt = now - lt;
  uint32_t c0 = spd_cnt[0], c1 = spd_cnt[1];
  pr_s("LIVE roues A ");
  float k = (dt > 0u) ? 60000.0f / (float)dt / (float)SPD_COUNTS_PER_REV : 0.0f;
  pr_f((float)(c0 - lc[0]) * k, 0); pr_s(" B "); pr_f((float)(c1 - lc[1]) * k, 0);
  pr_s(" tr/min | fronts A "); pr_u(c0); pr_s(" B "); pr_u(c1);
  pr_s(" | D0 A="); pr_s(HAL_GPIO_ReadPin(SPD_A_GPIO_Port, SPD_A_Pin) == GPIO_PIN_SET ? "1" : "0");
  pr_s(" B="); pr_s(HAL_GPIO_ReadPin(SPD_B_GPIO_Port, SPD_B_Pin) == GPIO_PIN_SET ? "1" : "0");
  pr_s(" | acc "); pr_f(a[0], 1); pr_s(" "); pr_f(a[1], 1); pr_s(" "); pr_f(a[2], 1);
  pr_s(" | gyro "); pr_f(g[0] * RAD2DEG, 1); pr_s(" "); pr_f(g[1] * RAD2DEG, 1); pr_s(" "); pr_f(g[2] * RAD2DEG, 1);
  float vb = vbat_read();
  pr_s(" | batt "); if (vb < VBAT_ABSENT_V) pr_s("-"); else { pr_f(vb, 2); pr_s(" V"); }
  pr_s(" | bouton "); pr_s(HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_RESET ? "APPUYE" : "-");
  if (!ok) pr_s(" | IMU ERREUR");
  pr_nl();
  lc[0] = c0; lc[1] = c1; lt = now;
}

/* Broches fixes (pas de PWM) pour mesurer au multimetre */
static void pin_hold(void)
{
  for (int ch = 0; ch < 2; ch++) {
    pr_s(ch ? "VOIE B a fond 8 s. Mesure par rapport a GND :" : "VOIE A a fond 8 s. Mesure par rapport a GND :"); pr_nl();
    if (ch == 0) {
      pr_s("  PA15 (D9)  -> L298N IN1 : 3,3 V"); pr_nl();
      pr_s("  PD14 (D2)  -> L298N IN2 : 0 V"); pr_nl();
      pr_s("  PA3  (D4)  -> L298N ENA : 3,3 V"); pr_nl();
      pr_s("  entre OUT1 et OUT2      : batterie moins 2 V environ"); pr_nl();
    } else {
      pr_s("  PA2  (D10) -> L298N IN3 : 3,3 V"); pr_nl();
      pr_s("  PA4  (D7)  -> L298N IN4 : 0 V"); pr_nl();
      pr_s("  PB2  (D8)  -> L298N ENB : 3,3 V"); pr_nl();
      pr_s("  entre OUT3 et OUT4      : batterie moins 2 V environ"); pr_nl();
    }
    pr_s("  bornier 12V du L298N : tension batterie ; bornier 5V : 5 V"); pr_nl();
    motor_set(ch, 100.0f);                /* 100 % : sorties fixes, plus de PWM */
    HAL_Delay(8000);
    motors_off();
    HAL_Delay(500);
  }
  pr_s("fin du test des broches"); pr_nl();
}

static void help(void)
{
  pr_s("touches : r test complet | m test des moteurs | a voie A en avant 2 s | b voie B en avant 2 s"); pr_nl();
  pr_s("          l mesures en direct on/off | p broches fixes 8 s par voie (multimetre) | h cette aide"); pr_nl();
}

void HwTest_Fatal(void)
{
  __disable_irq();
  TIM2->CCR1 = 0u; TIM2->CCR3 = 0u;
  HAL_GPIO_WritePin(MOT_L_IN2_GPIO_Port, MOT_L_IN2_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_R_IN2_GPIO_Port, MOT_R_IN2_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MOT_STBY_GPIO_Port, MOT_STBY_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_SET);
  for (;;) { }
}

void HwTest_Run(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;     /* compteur de cycles (anti-rebond capteurs) */
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED);
  __HAL_TIM_SET_AUTORELOAD(&htim2, (SystemCoreClock / PWM_FREQ_HZ) - 1U);
  motors_off();
  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_3);
  HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
  HAL_Delay(1500);                                    /* le temps d'ouvrir le terminal */

  full_test();
  int live = 1;
  uint32_t last = HAL_GetTick();
  for (;;) {
    int k = take_key();
    if (k == 'r' || k == 'R') full_test();
    else if (k == 'm' || k == 'M') { n_ok = n_fail = n_info = 0; run_motor_tests(); }
    else if (k == 'a' || k == 'A' || k == 'b' || k == 'B') {
      int ch = (k == 'b' || k == 'B');
      run_t r;
      pr_s(ch ? "voie B en avant 2 s a 3 V..." : "voie A en avant 2 s a 3 V..."); pr_nl();
      motor_run(ch, TEST_V, 2000, &r);
      uint32_t me = r.pulses[ch], other = r.pulses[1 - ch];
      float rpm = rpm_of(me, r.secs);
      pr_s("========================================"); pr_nl();
      pr_s(ch ? "VITESSE ROUE voie B : " : "VITESSE ROUE voie A : ");
      if (me >= 8u) {
        pr_f(rpm, 0); pr_s(" tr/min a 3 V");
        if (rpm >= 90.0f)      pr_s("  -> OK (modele : environ 111 tr/min)");
        else if (rpm >= 75.0f) pr_s("  -> un peu faible (modele : environ 111 tr/min)");
        else                   pr_s("  -> TROP FAIBLE (< 75) : moteur plus faible que le modele");
      } else if (other >= 8u) {
        pr_s("le capteur de l'autre voie compte ("); pr_f(rpm_of(other, r.secs), 0);
        pr_s(" tr/min) : fils D0 des capteurs echanges");
      } else {
        pr_s("pas de mesure : aucun front ("); pr_u(me);
        pr_s(") -> le capteur ne compte pas (VCC 3V3, GND, D0, disque dans la fente, potentiometre)");
      }
      pr_nl();
      pr_s("  fronts A "); pr_u(r.pulses[0]); pr_s(", B "); pr_u(r.pulses[1]);
      pr_s(" en "); pr_f(r.secs, 1); pr_s(" s ; erreurs I2C "); pr_u(r.i2c_err); pr_nl();
      pr_s("========================================"); pr_nl();
    }
    else if (k == 'p' || k == 'P') pin_hold();
    else if (k == 'l' || k == 'L') live = !live;
    else if (k == 'h' || k == 'H' || k == '?') help();
    if (live && HAL_GetTick() - last >= 200u) { last = HAL_GetTick(); live_line(); }
  }
}
