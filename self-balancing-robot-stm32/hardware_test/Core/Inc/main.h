/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file (genere par CubeMX).
  *                   Les #define de broches viennent des "User Labels" du .ioc.
  ******************************************************************************
  */
/* USER CODE END Header */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32l4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported functions prototypes ---------------------------------------------*/
void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);

void Error_Handler(void);

/* Private defines -----------------------------------------------------------*/
#define USER_BTN_Pin GPIO_PIN_13
#define USER_BTN_GPIO_Port GPIOC
#define USER_BTN_EXTI_IRQn EXTI15_10_IRQn
#define VBAT_ADC_Pin GPIO_PIN_5
#define VBAT_ADC_GPIO_Port GPIOC
#define MOT_L_IN2_Pin GPIO_PIN_3
#define MOT_L_IN2_GPIO_Port GPIOA
#define MOT_R_IN1_Pin GPIO_PIN_4
#define MOT_R_IN1_GPIO_Port GPIOA
#define LED1_Pin GPIO_PIN_5
#define LED1_GPIO_Port GPIOA
#define MOT_STBY_Pin GPIO_PIN_0
#define MOT_STBY_GPIO_Port GPIOB
#define MOT_R_IN2_Pin GPIO_PIN_2
#define MOT_R_IN2_GPIO_Port GPIOB
#define LED2_Pin GPIO_PIN_14
#define LED2_GPIO_Port GPIOB
#define MOT_L_IN1_Pin GPIO_PIN_14
#define MOT_L_IN1_GPIO_Port GPIOD
#define DBG_LOOP_Pin GPIO_PIN_4
#define DBG_LOOP_GPIO_Port GPIOB
#define SPD_A_Pin GPIO_PIN_0
#define SPD_A_GPIO_Port GPIOA
#define SPD_A_EXTI_IRQn EXTI0_IRQn
#define SPD_B_Pin GPIO_PIN_6
#define SPD_B_GPIO_Port GPIOA
#define SPD_B_EXTI_IRQn EXTI9_5_IRQn

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
