/**
 * @file    drivers.c
 * @brief   Encodeurs a quadrature (option) et pont H (L298N ou TB6612FNG, voir app_config.h).
 *          Voie A = TIM2 CH1, voie B = TIM2 CH3 ; quel moteur est sur quelle voie,
 *          et dans quel sens, est un reglage (config.h), pas du code.
 *
 * TB6612FNG : IN1/IN2 = sens, PWM = vitesse. Pendant l'etat bas du PWM le pont
 * court-circuite le moteur (freinage) : la tension moyenne vaut duty * Vbat,
 * ce qui rend le moteur tres lineaire. Le L298N (ENA = PWM) se cable pareil.
 */
#include <stdbool.h>
#include "drivers.h"
#include "app_config.h"
#include "main.h"

extern TIM_HandleTypeDef htim2;   /* PWM : CH1 gauche, CH3 droite */

#if USE_ENCODERS
extern TIM_HandleTypeDef htim3;   /* encodeur droit (16 bits)     */
extern TIM_HandleTypeDef htim5;   /* encodeur gauche (32 bits)    */

static uint32_t last_cnt[2];

/**
 * @brief  Option USE_ENCODERS, non compilee : demarre les codeurs en quadrature.
 * Appel : option
 */
void encoders_init(void)
{
  HAL_TIM_Encoder_Start(&htim5, TIM_CHANNEL_ALL);
  HAL_TIM_Encoder_Start(&htim3, TIM_CHANNEL_ALL);
  last_cnt[WHEEL_L] = __HAL_TIM_GET_COUNTER(&htim5);
  last_cnt[WHEEL_R] = __HAL_TIM_GET_COUNTER(&htim3);
}

/**
 * @brief  Option USE_ENCODERS, non compilee : renvoie les fronts depuis le dernier appel.
 * Appel : option
 */
int32_t encoder_delta(wheel_t w)
{
  int32_t d;
  if (w == WHEEL_L) {
    uint32_t c = __HAL_TIM_GET_COUNTER(&htim5);
    d = (int32_t)(c - last_cnt[WHEEL_L]);               /* compteur 32 bits */
    last_cnt[WHEEL_L] = c;
    return ENC_L_SIGN * d;
  }
  uint32_t c = __HAL_TIM_GET_COUNTER(&htim3);
  d = (int16_t)((uint16_t)c - (uint16_t)last_cnt[WHEEL_R]); /* gere le debordement 16 bits */
  last_cnt[WHEEL_R] = c;
  return ENC_R_SIGN * d;
}
#endif /* USE_ENCODERS */

/* ------------------------------------------------------------------ */
/* Brochage des voies du pont H                                       */
/*  L298N  voie A : PWM PA15 (D9) -> IN1, PD14 (D2) -> IN2, PA3 (D4) -> ENA */
/*         voie B : PWM PA2 (D10) -> IN3, PA4 (D7) -> IN4, PB2 (D8) -> ENB  */
/*  TB6612 voie A : PWM PA15 -> PWMA, PD14 -> AIN1, PA3 -> AIN2            */
/*         voie B : PWM PA2  -> PWMB, PA4  -> BIN1, PB2 -> BIN2, PB0 -> STBY */
/* ------------------------------------------------------------------ */
#define A_P1_PORT  MOT_L_IN1_GPIO_Port   /* L298N : IN2 (sens)  | TB6612 : AIN1 */
#define A_P1_PIN   MOT_L_IN1_Pin
#define A_P2_PORT  MOT_L_IN2_GPIO_Port   /* L298N : ENA         | TB6612 : AIN2 */
#define A_P2_PIN   MOT_L_IN2_Pin
#define B_P1_PORT  MOT_R_IN1_GPIO_Port   /* L298N : IN4 (sens)  | TB6612 : BIN1 */
#define B_P1_PIN   MOT_R_IN1_Pin
#define B_P2_PORT  MOT_R_IN2_GPIO_Port   /* L298N : ENB         | TB6612 : BIN2 */
#define B_P2_PIN   MOT_R_IN2_Pin

static volatile bool drv_enabled = false;   /* false : moteurs coupes quoi qu'on demande */

/**
 * @brief  Met a zero les PWM et toutes les broches du pont.
 * Appel : motors_*
 */
static void all_motor_pins_low(void)
{
  __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 0);
  __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, 0);
  HAL_GPIO_WritePin(A_P1_PORT, A_P1_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(A_P2_PORT, A_P2_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(B_P1_PORT, B_P1_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(B_P2_PORT, B_P2_PIN, GPIO_PIN_RESET);
}

/**
 * @brief  Regle la frequence PWM (10 kHz) et demarre les deux voies.
 * Appel : ControlTask, une fois
 */
void motors_init(void)
{
  /* frequence PWM selon le pont (app_config.h) ; horloge TIM2 = HCLK (APB1 /1) */
  __HAL_TIM_SET_AUTORELOAD(&htim2, (SystemCoreClock / PWM_FREQ_HZ) - 1U);
  __HAL_TIM_SET_COUNTER(&htim2, 0);
  all_motor_pins_low();
  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_3);
  motors_enable(1);
}

/**
 * @brief  Autorise ou interdit les moteurs, quoi que demande la commande.
 * Appel : init, SupervisorTask
 */
void motors_enable(int on)
{
  drv_enabled = (on != 0);
  if (!on) all_motor_pins_low();          /* L298N : ENA/ENB a 0 = roue libre */
  HAL_GPIO_WritePin(MOT_STBY_GPIO_Port, MOT_STBY_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * @brief  Coupe les moteurs (roues libres).
 * Appel : ControlTask, hors equilibre
 */
void motors_coast(void)
{
  all_motor_pins_low();                   /* L298N : EN = 0 ; TB6612 : IN1 = IN2 = 0 (stop) */
}

/**
 * @brief  Convertit une tension en sens et en rapport cyclique, zone morte et chute du pont
 *         comprises.
 * Appel : ControlTask
 */
void motor_set_voltage(motor_ch_t ch, float volts, float vbat, float deadband)
{
  /* compensation du frottement sec et, pour le L298N, de la chute dans la diode
   * pendant le freinage (zone morte) */
  if (volts > 0.01f)       volts += deadband;
  else if (volts < -0.01f) volts -= deadband;

  float vsupply = vbat - DRIVER_DROP_V;
  if (vsupply < 1.0f) vsupply = 1.0f;
  float duty = (volts >= 0.0f ? volts : -volts) / vsupply;
  if (duty > 1.0f) duty = 1.0f;
  const uint32_t top = __HAL_TIM_GET_AUTORELOAD(&htim2) + 1U;
  const uint32_t on = (uint32_t)(duty * (float)top);
  const bool fwd = (volts >= 0.0f);
  const bool en = drv_enabled;

#if MOTOR_DRIVER == DRIVER_L298N
  /* Decroissance lente, EN = 1 :
   *  avant   : IN2 = 0, IN1 = PWM(d)    -> t_on : avance, t_off : IN1 = IN2 = 0 (frein)
   *  arriere : IN2 = 1, IN1 = PWM(1-d)  -> t_on : recule, t_off : IN1 = IN2 = 1 (frein) */
  uint32_t ccr = en ? (fwd ? on : top - on) : 0U;
  GPIO_PinState dir = fwd ? GPIO_PIN_RESET : GPIO_PIN_SET;
  GPIO_PinState ena = en ? GPIO_PIN_SET : GPIO_PIN_RESET;
  if (!en) dir = GPIO_PIN_RESET;
  if (ch == MOTOR_CH_A) {
    HAL_GPIO_WritePin(A_P1_PORT, A_P1_PIN, dir);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, ccr);
    HAL_GPIO_WritePin(A_P2_PORT, A_P2_PIN, ena);
  } else {
    HAL_GPIO_WritePin(B_P1_PORT, B_P1_PIN, dir);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, ccr);
    HAL_GPIO_WritePin(B_P2_PORT, B_P2_PIN, ena);
  }
#else
  /* TB6612 : sens sur IN1/IN2, PWM sur PWMx (t_off = frein court-circuit) */
  uint32_t ccr = en ? on : 0U;
  GPIO_PinState p1 = (en && fwd) ? GPIO_PIN_SET : GPIO_PIN_RESET;
  GPIO_PinState p2 = (en && !fwd) ? GPIO_PIN_SET : GPIO_PIN_RESET;
  if (ch == MOTOR_CH_A) {
    HAL_GPIO_WritePin(A_P1_PORT, A_P1_PIN, p1);
    HAL_GPIO_WritePin(A_P2_PORT, A_P2_PIN, p2);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, ccr);
  } else {
    HAL_GPIO_WritePin(B_P1_PORT, B_P1_PIN, p1);
    HAL_GPIO_WritePin(B_P2_PORT, B_P2_PIN, p2);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, ccr);
  }
#endif
}
