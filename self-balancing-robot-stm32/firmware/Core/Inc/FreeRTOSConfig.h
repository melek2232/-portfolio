/**
 * @file    FreeRTOSConfig.h
 * @brief   Configuration FreeRTOS V10.6 pour STM32L4S5 (Cortex-M4F, 4 bits de priorite).
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#if defined(__ICCARM__) || defined(__CC_ARM) || defined(__GNUC__)
  #include <stdint.h>
  extern uint32_t SystemCoreClock;
  void vAssertCalled(const char *file, int line);
#endif

#define configUSE_PREEMPTION                     1         /* une tache plus prioritaire interrompt aussitot les autres */
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  1         /* choix de la tache par l'instruction CLZ (rapide) */
#define configUSE_TICKLESS_IDLE                  0
#define configCPU_CLOCK_HZ                       (SystemCoreClock)
#define configTICK_RATE_HZ                       ((TickType_t)1000) /* 1 tick = 1 ms */
#define configMAX_PRIORITIES                     7         /* 0 (Idle) a 6 (commande) */
#define configMINIMAL_STACK_SIZE                 ((uint16_t)128) /* mots : pile de la tache Idle */
#define configMAX_TASK_NAME_LEN                  16
#define configUSE_16_BIT_TICKS                   0
#define configIDLE_SHOULD_YIELD                  1
#define configUSE_TASK_NOTIFICATIONS             1         /* lecture IMU */
#define configUSE_MUTEXES                        1         /* emission USB */
#define configUSE_RECURSIVE_MUTEXES              0
#define configUSE_COUNTING_SEMAPHORES            1
#define configQUEUE_REGISTRY_SIZE                8
#define configUSE_TIME_SLICING                   1         /* sans effet ici : priorites toutes differentes */
#define configUSE_NEWLIB_REENTRANT               0
#define configSTACK_DEPTH_TYPE                   uint16_t

/* Memoire */
#define configSUPPORT_STATIC_ALLOCATION          0
#define configSUPPORT_DYNAMIC_ALLOCATION         1
#define configTOTAL_HEAP_SIZE                    ((size_t)(32 * 1024)) /* 10,6 Ko utilises sur 32 */

/* Crochets et diagnostic */
#define configUSE_IDLE_HOOK                      0
#define configUSE_TICK_HOOK                      0
#define configCHECK_FOR_STACK_OVERFLOW           2         /* methode 2 : motif verifie en fin de pile */
#define configUSE_MALLOC_FAILED_HOOK             1
#define configUSE_TRACE_FACILITY                 1
#define configUSE_STATS_FORMATTING_FUNCTIONS     0
#define configGENERATE_RUN_TIME_STATS            0

/* Temporisateurs logiciels : non utilises (pas de tache de service cachee) */
#define configUSE_TIMERS                         0
#define configTIMER_TASK_PRIORITY                (configMAX_PRIORITIES - 2)
#define configTIMER_QUEUE_LENGTH                 5
#define configTIMER_TASK_STACK_DEPTH             256

/* API incluses */
#define INCLUDE_vTaskPrioritySet                 1
#define INCLUDE_uxTaskPriorityGet                1
#define INCLUDE_vTaskDelete                      0
#define INCLUDE_vTaskSuspend                     1
#define INCLUDE_xTaskDelayUntil                  1
#define INCLUDE_vTaskDelay                       1
#define INCLUDE_xTaskGetSchedulerState           1
#define INCLUDE_xTaskGetCurrentTaskHandle        1
#define INCLUDE_uxTaskGetStackHighWaterMark      1

/* Priorites d'interruption (Cortex-M : plus petit = plus prioritaire).
 * Une ISR qui appelle une fonction ...FromISR doit avoir une priorite >= 5 :
 *   I2C2 = 5, USART1 = 6, capteurs de roue (EXTI0, EXTI9_5) = 6, bouton (EXTI15_10) = 7,
 *   TIM6 (base de temps HAL), SysTick et PendSV = 15.                        */
#ifdef __NVIC_PRIO_BITS
  #define configPRIO_BITS                        __NVIC_PRIO_BITS
#else
  #define configPRIO_BITS                        4
#endif
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY       15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY  5
#define configKERNEL_INTERRUPT_PRIORITY      (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define configASSERT(x) if ((x) == 0) { vAssertCalled(__FILE__, __LINE__); }

/* Le portage fournit directement ces vecteurs */
#define vPortSVCHandler    SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

#endif /* FREERTOS_CONFIG_H */
