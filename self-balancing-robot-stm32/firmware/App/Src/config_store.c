/**
 * @file    config_store.c
 * @brief   Copie partagee des reglages + sauvegarde dans la derniere page de la flash.
 *
 * STM32L4S5 (2 Mo) :
 *  - double banque (DBANK = 1, reglage usine) : pages de 4 Ko, derniere page
 *    = banque 2 page 255 = 0x081FF000. Le code tourne en banque 1 : la CPU
 *    continue pendant l'effacement (lecture pendant ecriture).
 *  - simple banque (DBANK = 0) : pages de 8 Ko, derniere page = 0x081FE000 ;
 *    la CPU est figee ~25 ms pendant l'effacement (moteurs deja coupes).
 * Le script de liens s'arrete 16 Ko avant la fin : le programme ne peut
 * jamais deborder sur cette page.
 */
#include <string.h>
#include "config.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"

volatile int  g_cfg_ecc_error = 0;
volatile bool g_cfg_saving = false;

static app_cfg_t g_cfg;          /* reglages en service */

/**
 * @brief  Copie les reglages en service dans une section critique.
 * Appel : toutes les taches
 */
void cfg_get(app_cfg_t *out)
{
  /* [RTOS-11] 72 octets : la copie n'est pas atomique. La section critique evite de lire un melange */
  /* d'anciens et de nouveaux gains. Elle masque les interruptions quelques microsecondes. */
  taskENTER_CRITICAL();
  *out = g_cfg;
  taskEXIT_CRITICAL();
}

/**
 * @brief  Remplace les reglages en service dans une section critique.
 * Appel : App_Init, CommandTask
 */
void cfg_set(const app_cfg_t *in)
{
  app_cfg_t c = *in;
  cfg_seal(&c);
  taskENTER_CRITICAL();
  g_cfg = c;
  taskEXIT_CRITICAL();
}

/**
 * @brief  Indique si la flash est en double banque.
 * Appel : cfg_*
 */
static bool dual_bank(void)
{
  return (FLASH->OPTR & FLASH_OPTR_DBANK) != 0u;
}

/**
 * @brief  Donne l'adresse de la derniere page de la flash.
 * Appel : cfg_flash_*
 */
static uint32_t cfg_address(void)
{
  return dual_bank() ? 0x081FF000u : 0x081FE000u;
}

/**
 * @brief  Relit et controle les reglages sauvegardes.
 * Appel : App_Init
 */
bool cfg_flash_load(app_cfg_t *c, bool *migrated)
{
  if (migrated) *migrated = false;
  g_cfg_ecc_error = 0;
  memcpy(c, (const void *)cfg_address(), sizeof(*c));   /* NMI_Handler gere une erreur ECC */
  if (g_cfg_ecc_error) return false;
  if (cfg_valid(c)) return true;
  /* ancien firmware LQR (version 4, 64 octets) : on garde ses reglages */
  app_cfg_v4_t v4;
  memcpy(&v4, (const void *)cfg_address(), sizeof(v4));
  if (g_cfg_ecc_error || !cfg_from_v4(c, &v4)) return false;
  if (migrated) *migrated = true;
  return true;
}

/**
 * @brief  Efface la page, ecrit les reglages, puis les relit pour controle.
 * Appel : CommandTask
 */
bool cfg_flash_save(const app_cfg_t *c)
{
  app_cfg_t img = *c;
  cfg_seal(&img);
  const uint32_t addr = cfg_address();

  FLASH_EraseInitTypeDef er = {0};
  uint32_t page_error = 0;
  er.TypeErase = FLASH_TYPEERASE_PAGES;
  er.Banks = dual_bank() ? FLASH_BANK_2 : FLASH_BANK_1;
  er.Page = 255;
  er.NbPages = 1;

  g_cfg_saving = true;                 /* le superviseur tolere la pause */
  bool ok = (HAL_FLASH_Unlock() == HAL_OK);
  if (ok) {
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    ok = (HAL_FLASHEx_Erase(&er, &page_error) == HAL_OK);
    for (uint32_t i = 0; ok && i < sizeof(img); i += 8u) {
      uint64_t dw;
      memcpy(&dw, (const uint8_t *)&img + i, 8u);
      ok = (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + i, dw) == HAL_OK);
    }
    (void)HAL_FLASH_Lock();
  }
  /* vider le cache de donnees avant de relire la page */
  __HAL_FLASH_DATA_CACHE_DISABLE();
  __HAL_FLASH_DATA_CACHE_RESET();
  __HAL_FLASH_DATA_CACHE_ENABLE();
  g_cfg_saving = false;

  app_cfg_t back;
  return ok && cfg_flash_load(&back, NULL) && memcmp(&back, &img, sizeof(img)) == 0;
}
