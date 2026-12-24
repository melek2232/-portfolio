/**
 * @file    textutil.c
 * @brief   Conversion nombre <-> texte sans allocation dynamique.
 */
#include "textutil.h"

/**
 * @brief  Ecrit un entier en texte.
 * Appel : TelemetryTask, CommandTask
 */
int fmt_u32(char *buf, uint32_t v)
{
  char tmp[11];
  int n = 0, k = 0;
  do { tmp[n++] = (char)('0' + v % 10U); v /= 10U; } while (v && n < 10);
  while (n) buf[k++] = tmp[--n];
  buf[k] = '\0';
  return k;
}

/**
 * @brief  Ecrit un reel en texte, sans printf ni allocation.
 * Appel : TelemetryTask, CommandTask
 */
int fmt_float(char *buf, float v, int decimals)
{
  char *p = buf;
  if (decimals < 0) decimals = 0;
  if (decimals > 6) decimals = 6;
  if (v != v) { buf[0] = 'n'; buf[1] = 'a'; buf[2] = 'n'; buf[3] = '\0'; return 3; }   /* NaN */
  if (v < 0.0f) { *p++ = '-'; v = -v; }
  if (v > 4.0e9f) v = 4.0e9f;                     /* evite le debordement de uint32_t */

  uint32_t scale = 1;
  for (int i = 0; i < decimals; i++) scale *= 10U;
  /* partie entiere et decimale calculees separement : pas de debordement */
  uint32_t ip = (uint32_t)v;
  uint32_t fp = (uint32_t)((v - (float)ip) * (float)scale + 0.5f);
  if (fp >= scale) { ip += 1U; fp -= scale; }     /* arrondi qui deborde : 0.999 -> 1.00 */

  p += fmt_u32(p, ip);
  if (decimals > 0) {
    *p++ = '.';
    for (int i = decimals - 1; i >= 0; i--) { p[i] = (char)('0' + fp % 10U); fp /= 10U; }
    p += decimals;
  }
  *p = '\0';
  return (int)(p - buf);
}

/**
 * @brief  Lit un reel dans un texte.
 * Appel : CommandTask
 */
float parse_float(const char *s, const char **end)
{
  while (*s == ' ' || *s == '\t') s++;
  float sign = 1.0f, v = 0.0f;
  if (*s == '-') { sign = -1.0f; s++; } else if (*s == '+') { s++; }
  while (*s >= '0' && *s <= '9') v = v * 10.0f + (float)(*s++ - '0');
  if (*s == '.' || *s == ',') {
    float f = 0.1f;
    s++;
    while (*s >= '0' && *s <= '9') { v += f * (float)(*s++ - '0'); f *= 0.1f; }
  }
  if (end) *end = s;
  return sign * v;
}
