/**
 * @file    lsm6dsl.c
 * @brief   LSM6DSL sur I2C2 (PB10 SCL / PB11 SDA), lecture non bloquante pour le CPU.
 *
 * La lecture utilise HAL_I2C_Mem_Read_IT : pendant les ~0,4 ms du transfert, la
 * ControlTask est bloquee sur ulTaskNotifyTake() et le CPU est libre pour les
 * autres taches. Le callback d'interruption reveille la tache.
 */
#include "lsm6dsl.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"

#define LSM6DSL_ADDR        0xD4      /* 0x6A << 1 */
#define REG_WHO_AM_I        0x0F
#define REG_CTRL1_XL        0x10
#define REG_CTRL2_G         0x11
#define REG_CTRL3_C         0x12
#define REG_CTRL8_XL        0x17
#define REG_OUTX_L_G        0x22      /* 0x22..0x2D : gyro X,Y,Z puis accel X,Y,Z */
#define WHO_AM_I_VALUE      0x6A

#define GYRO_SENS_RAD       (0.0175f * 0.0174532925f)   /* 17,5 mdps/LSB a +-500 dps */
#define ACC_SENS_MS2        (0.000122f * 9.80665f)      /* 0,122 mg/LSB a +-4 g      */

extern I2C_HandleTypeDef hi2c2;

static uint8_t rx_buf[12];
static volatile bool xfer_error;
static TaskHandle_t waiting_task;

/**
 * @brief  Ecrit un registre de l'IMU par I2C.
 * Appel : lsm6dsl_init
 */
static bool write_reg(uint8_t reg, uint8_t val)
{
  return HAL_I2C_Mem_Write(&hi2c2, LSM6DSL_ADDR, reg, I2C_MEMADD_SIZE_8BIT, &val, 1, 10) == HAL_OK;
}

/**
 * @brief  Identifie l'IMU et la configure : 416 Hz, +-4 g, +-500 deg/s.
 * Appel : ControlTask
 */
bool lsm6dsl_init(void)
{
  uint8_t id = 0;
  if (HAL_I2C_Mem_Read(&hi2c2, LSM6DSL_ADDR, REG_WHO_AM_I, I2C_MEMADD_SIZE_8BIT, &id, 1, 10) != HAL_OK)
    return false;
  if (id != WHO_AM_I_VALUE)
    return false;
  bool ok = true;
  ok &= write_reg(REG_CTRL3_C, 0x44);   /* BDU = 1 (pas de melange d'echantillons), IF_INC = 1 */
  ok &= write_reg(REG_CTRL1_XL, 0x68);  /* accel : ODR 416 Hz, +-4 g                          */
  ok &= write_reg(REG_CTRL2_G, 0x64);   /* gyro  : ODR 416 Hz, +-500 dps                      */
  ok &= write_reg(REG_CTRL8_XL, 0xC0);  /* accel : filtre passe-bas LPF2 ~ ODR/9 (~46 Hz)      */
  return ok;
}

/**
 * @brief  Lance la lecture I2C par interruption et bloque la tache jusqu'a la notification de
 *         fin (2 ms au plus).
 * Appel : ControlTask
 */
bool lsm6dsl_read(imu_sample_t *out)
{
  xfer_error = false;
  /* [RTOS-10] Notification directe : l'ISR reveille cette tache par son handle, sans semaphore. */
  waiting_task = xTaskGetCurrentTaskHandle();
  (void)ulTaskNotifyTake(pdTRUE, 0);    /* purge une notification eventuelle */
  if (HAL_I2C_Mem_Read_IT(&hi2c2, LSM6DSL_ADDR, REG_OUTX_L_G, I2C_MEMADD_SIZE_8BIT, rx_buf, 12) != HAL_OK)
    return false;
  /* [RTOS-10] dort ici ; au bout de 2 ms sans reponse, la mesure est declaree perdue */
  if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2)) == 0 || xfer_error) {
    HAL_I2C_Master_Abort_IT(&hi2c2, LSM6DSL_ADDR);
    return false;
  }
  for (int i = 0; i < 3; i++) {
    int16_t g = (int16_t)((uint16_t)rx_buf[2 * i] | ((uint16_t)rx_buf[2 * i + 1] << 8));
    int16_t a = (int16_t)((uint16_t)rx_buf[6 + 2 * i] | ((uint16_t)rx_buf[6 + 2 * i + 1] << 8));
    out->gyro[i] = (float)g * GYRO_SENS_RAD;
    out->acc[i]  = (float)a * ACC_SENS_MS2;
  }
  return true;
}

/**
 * @brief  Fin de lecture I2C : notifie la tache de commande.
 * Appel : interruption I2C2
 *
 * Callbacks HAL (appeles sous interruption I2C2, priorite 5)
 */
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance == I2C2 && waiting_task != NULL) {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(waiting_task, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

/**
 * @brief  Erreur I2C : leve le drapeau d'erreur et notifie la tache de commande.
 * Appel : interruption I2C2
 */
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance == I2C2 && waiting_task != NULL) {
    BaseType_t woken = pdFALSE;
    xfer_error = true;
    vTaskNotifyGiveFromISR(waiting_task, &woken);
    portYIELD_FROM_ISR(woken);
  }
}
