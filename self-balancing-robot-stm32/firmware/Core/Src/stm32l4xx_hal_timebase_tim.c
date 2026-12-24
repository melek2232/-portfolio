/**
 * @file    stm32l4xx_hal_timebase_tim.c
 * @brief   HAL_GetTick() cadence par TIM6 a 1 kHz (SysTick appartient a FreeRTOS).
 */
#include "stm32l4xx_hal.h"

TIM_HandleTypeDef htim6;

HAL_StatusTypeDef HAL_InitTick(uint32_t TickPriority)
{
  RCC_ClkInitTypeDef clk;
  uint32_t latency;
  __HAL_RCC_TIM6_CLK_ENABLE();
  HAL_RCC_GetClockConfig(&clk, &latency);
  uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();
  uint32_t timclk = (clk.APB1CLKDivider == RCC_HCLK_DIV1) ? pclk1 : 2U * pclk1;

  htim6.Instance = TIM6;
  htim6.Init.Period = (1000000U / 1000U) - 1U;          /* 1 ms */
  htim6.Init.Prescaler = (timclk / 1000000U) - 1U;      /* 1 MHz */
  htim6.Init.ClockDivision = 0;
  htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim6) != HAL_OK) return HAL_ERROR;

  if (TickPriority < (1UL << __NVIC_PRIO_BITS)) {
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, TickPriority, 0U);
    uwTickPrio = TickPriority;
  } else {
    return HAL_ERROR;
  }
  HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
  return HAL_TIM_Base_Start_IT(&htim6);
}

void HAL_SuspendTick(void) { __HAL_TIM_DISABLE_IT(&htim6, TIM_IT_UPDATE); }
void HAL_ResumeTick(void)  { __HAL_TIM_ENABLE_IT(&htim6, TIM_IT_UPDATE); }
