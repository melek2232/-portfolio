/**
 * @file    task_usb.c
 * @brief   Liaison USB (USART1 = port COM virtuel du ST-LINK, 115200 8N1) reduite
 *          au reglage des gains PID depuis MATLAB.
 *
 * Aucun dialogue terminal : pas d'echo, pas de ligne d'etat, pas de message.
 * Le robot ne parle que pour repondre aux commandes de usbproto.h :
 *   K <8 gains> -> GAINS ... | ERR gains
 *   G           -> GAINS ...
 *   S           -> # reglages sauvegardes en flash | # sauvegarde refusee ... | # ERREUR ...
 *   p           -> telemetrie CSV 50 Hz on/off (pour balbot_log.m)
 */
#include <string.h>
#include "app.h"
#include "app_config.h"
#include "main.h"
#include "textutil.h"
#include "config.h"
#include "controller.h"
#include "usbproto.h"

#define RAD2DEG 57.2957795f

extern UART_HandleTypeDef huart1;
static uint8_t rx_byte;
static volatile bool csv_on = false;

/* ------------------------------------------------------------------ */
/* UART : emission sous interruption protegee par mutex               */
/* ------------------------------------------------------------------ */

/**
 * @brief  Emet une chaine : prend le mutex, lance l'emission par interruption, attend le
 *         semaphore de fin, rend le mutex.
 * Appel : CommandTask, TelemetryTask
 */
void uart_write(const char *s)
{
  size_t len = strlen(s);
  if (len == 0) return;
  /* [RTOS-8] Une seule tache emet a la fois : une reponse ne peut pas couper une ligne CSV. */
  if (xSemaphoreTake(xUartTxMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
  /* [RTOS-9] Vide un ancien jeton, lance l'emission, puis dort jusqu'a la fin (donnee par l'ISR). */
  (void)xSemaphoreTake(xUartTxDone, 0);
  if (HAL_UART_Transmit_IT(&huart1, (const uint8_t *)s, (uint16_t)len) == HAL_OK) {
    /* 115200 bauds : ~87 us par caractere */
    (void)xSemaphoreTake(xUartTxDone, pdMS_TO_TICKS(5 + len / 8));
  }
  xSemaphoreGive(xUartTxMutex);
}

/**
 * @brief  Fin d'emission : donne le semaphore binaire qui reveille uart_write.
 * Appel : interruption USART1
 */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) {
    BaseType_t woken = pdFALSE;
    /* [RTOS-9] fin d'emission : reveille uart_write */
    xSemaphoreGiveFromISR(xUartTxDone, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

/**
 * @brief  Octet recu : le range dans le tampon de flux et relance la reception.
 * Appel : interruption USART1
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) {
    BaseType_t woken = pdFALSE;
    /* [RTOS-7] l'octet recu passe de l'interruption a CommandTask */
    xStreamBufferSendFromISR(xUartRxStream, &rx_byte, 1, &woken);
    HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
    portYIELD_FROM_ISR(woken);
  }
}

/**
 * @brief  Erreur de reception : relance la reception pour ne pas rester sourd.
 * Appel : interruption USART1
 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
}

/* ------------------------------------------------------------------ */
/* Telemetrie CSV (seulement apres 'p')                               */
/* ------------------------------------------------------------------ */
static const char CSV_HEADER[] =
  "t_ms,mode,theta_deg,theta_acc_deg,theta_dot_dps,u_speed_V,x_m,xdot_ms,psi_deg,uL_V,uR_V,vbat_V,bias_dps,wL,wR,exec_us,exec_max_us\r\n";

/**
 * @brief  Ajoute un nombre reel et une virgule a la ligne CSV.
 * Appel : TelemetryTask
 */
static void put_f(char **p, float v, int d) { *p += fmt_float(*p, v, d); *(*p)++ = ','; }

/**
 * @brief  Ajoute un entier et une virgule a la ligne CSV.
 * Appel : TelemetryTask
 */
static void put_u(char **p, uint32_t v)     { *p += fmt_u32(*p, v);     *(*p)++ = ','; }

/**
 * @brief  Envoie l'etat du robot en CSV a 50 Hz quand la commande p l'a demande.
 * Appel : tache, priorite 2
 */
void TelemetryTask(void *arg)
{
  (void)arg;
  static char line[200];               /* statique : ne charge pas la pile */
  robot_state_t st;
  TickType_t last_wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(TELEM_PERIOD_MS));
    /* [RTOS-5] lecture de la boite aux lettres sans la vider */
    if (!csv_on || xQueuePeek(xStateMailbox, &st, 0) != pdPASS) continue;
    char *p = line;
    put_u(&p, st.t_ms);
    put_u(&p, (uint32_t)st.mode);
    put_f(&p, st.theta * RAD2DEG, 2);
    put_f(&p, st.theta_acc * RAD2DEG, 2);
    put_f(&p, st.theta_dot * RAD2DEG, 1);
    put_f(&p, st.u_v, 2);
    put_f(&p, st.x, 3);
    put_f(&p, st.x_dot, 3);
    put_f(&p, st.psi * RAD2DEG, 1);
    put_f(&p, st.uL, 2);
    put_f(&p, st.uR, 2);
    put_f(&p, st.vbat, 2);
    put_f(&p, st.gyro_bias * RAD2DEG, 3);
    put_f(&p, st.wL, 2);
    put_f(&p, st.wR, 2);
    put_u(&p, st.exec_us);
    put_u(&p, st.exec_max_us);
    p[-1] = '\r'; *p++ = '\n'; *p = '\0';
    uart_write(line);
  }
}

/* ------------------------------------------------------------------ */
/* Commandes                                                          */
/* ------------------------------------------------------------------ */

/**
 * @brief  Repond GAINS suivi des 8 gains en service.
 * Appel : CommandTask
 */
static void send_gains(void)
{
  static char buf[160];
  app_cfg_t c;
  cfg_get(&c);
  usb_format_gains(buf, sizeof(buf), c.k, c.gains_id == CFG_GAINS_CUSTOM);
  uart_write(buf);
}

/**
 * @brief  Sauvegarde les reglages en flash ; refuse si les moteurs tournent.
 * Appel : CommandTask
 */
static void save_gains(void)
{
  robot_mode_t m = g_mode;
  if (m == MODE_BALANCE || m == MODE_MOTOR_TEST) {
    uart_write("# sauvegarde refusee pendant que les moteurs tournent\r\n");
    return;
  }
  app_cfg_t c;
  cfg_get(&c);
  c.spd_scale = ctrl_clampf(g_spd_scale, SPD_SCALE_MIN, SPD_SCALE_MAX);   /* appris en roulant */
  cfg_set(&c);
  uart_write(cfg_flash_save(&c) ? "# reglages sauvegardes en flash\r\n"
                                : "# ERREUR d'ecriture flash, reglages non sauvegardes\r\n");
}

/**
 * @brief  Execute une ligne recue : K, G, S ou p.
 * Appel : CommandTask
 */
static void execute(const char *s)
{
  float k[USB_N_GAINS];
  app_cfg_t c;
  switch (usb_parse(s, k)) {
    case USB_SET_GAINS:
      cfg_get(&c);
      memcpy(c.k, k, sizeof(k));
      c.gains_id = CFG_GAINS_CUSTOM;
      cfg_set(&c);                      /* les 8 gains changent ensemble, a la periode suivante */
      send_gains();
      break;
    case USB_BAD_GAINS: uart_write("ERR gains\r\n"); break;
    case USB_GET_GAINS: send_gains(); break;
    case USB_SAVE:      save_gains(); break;
    case USB_TELEMETRY:
      csv_on = !csv_on;
      if (csv_on) uart_write(CSV_HEADER);
      break;
    case USB_NONE:
    default:            break;
  }
}

/**
 * @brief  Assemble les octets recus en lignes, puis les execute ; dort tant que rien n'arrive.
 * Appel : tache, priorite 3
 */
void CommandTask(void *arg)
{
  (void)arg;
  char line[128];
  size_t n = 0;
  bool overflow = false;
  HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
  for (;;) {
    uint8_t ch;
    /* [RTOS-7] portMAX_DELAY : la tache ne consomme aucun temps processeur tant que rien n'arrive. */
    if (xStreamBufferReceive(xUartRxStream, &ch, 1, portMAX_DELAY) != 1) continue;
    if (ch == '\r' || ch == '\n') {
      if (n > 0 && !overflow) { line[n] = '\0'; execute(line); }
      n = 0;
      overflow = false;
    } else if (ch >= 32 && ch < 127) {
      if (n < sizeof(line) - 1) line[n++] = (char)ch;
      else overflow = true;             /* ligne trop longue : ignoree en entier */
    }
  }
}
