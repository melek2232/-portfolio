/**
 * @file    usbproto.c
 * @brief   Protocole USB des gains PID (voir usbproto.h). C pur, teste sur PC.
 */
#include <math.h>
#include <string.h>
#include "usbproto.h"
#include "textutil.h"
#include "app_config.h"

/**
 * @brief  Lit une liste de nombres et refuse tout element invalide.
 * Appel : usb_parse
 *
 * Lit jusqu'a max nombres separes par des espaces. Renvoie le nombre lu,
 * -1 si un element n'est pas un nombre ou s'il y en a trop.
 */
static int parse_list(const char *s, float *out, int max)
{
  int n = 0;
  for (;;) {
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '\0') return n;
    if (n == max) return -1;
    const char *e;
    const char *q = s;
    if (*q == '-' || *q == '+') q++;
    if (!((*q >= '0' && *q <= '9') || ((*q == '.') && q[1] >= '0' && q[1] <= '9'))) return -1;
    out[n++] = parse_float(s, &e);
    if (*e != '\0' && *e != ' ' && *e != '\t') return -1;
    s = e;
  }
}

/**
 * @brief  Verifie que les 8 gains sont finis et dans leurs bornes.
 * Appel : usb_parse
 */
bool usb_gains_ok(const float k[USB_N_GAINS])
{
  for (int i = 0; i < USB_N_GAINS; i++) if (!isfinite(k[i]) || fabsf(k[i]) >= 1000.0f) return false;
  return k[7] > 0.0f && k[7] <= PID_U_V_LIMIT;
}

/**
 * @brief  Reconnait une commande K, G, S ou p.
 * Appel : CommandTask
 */
usb_cmd_t usb_parse(const char *line, float k[USB_N_GAINS])
{
  while (*line == ' ' || *line == '\t') line++;
  const char c = line[0];
  const char *rest = line + 1;
  /* commandes d'une lettre : rien d'autre que des espaces apres */
  if (c == 'G' || c == 'S' || c == 'p') {
    while (*rest == ' ' || *rest == '\t') rest++;
    if (*rest != '\0') return USB_NONE;
    return (c == 'G') ? USB_GET_GAINS : (c == 'S') ? USB_SAVE : USB_TELEMETRY;
  }
  if (c == 'K') {
    if (*rest != ' ' && *rest != '\t') return USB_BAD_GAINS;
    float t[USB_N_GAINS];
    if (parse_list(rest, t, USB_N_GAINS) != USB_N_GAINS || !usb_gains_ok(t)) return USB_BAD_GAINS;
    memcpy(k, t, sizeof(t));
    return USB_SET_GAINS;
  }
  return USB_NONE;
}

/**
 * @brief  Ecrit la reponse GAINS.
 * Appel : CommandTask
 */
size_t usb_format_gains(char *buf, size_t size, const float k[USB_N_GAINS], bool custom)
{
  char tmp[24];
  size_t n = 0;
  const char *head = "GAINS";
  while (*head && n + 1 < size) buf[n++] = *head++;
  for (int i = 0; i < USB_N_GAINS; i++) {
    int len = fmt_float(tmp, k[i], 5);
    if (n + 2 + (size_t)len + 1 >= size) break;
    buf[n++] = ' ';
    if (k[i] >= 0.0f) buf[n++] = '+';
    memcpy(buf + n, tmp, (size_t)len);
    n += (size_t)len;
  }
  const char *tail = custom ? " 1\r\n" : " 0\r\n";
  while (*tail && n + 1 < size) buf[n++] = *tail++;
  buf[n] = '\0';
  return n;
}
