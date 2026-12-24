/**
 * @file    textutil.h
 * @brief   Conversion nombre <-> texte sans malloc ni printf (newlib n'est pas
 *          reentrant entre taches FreeRTOS). Code C pur, teste sur PC.
 */
#ifndef TEXTUTIL_H
#define TEXTUTIL_H

#include <stdint.h>

/* Ecrit v avec 'decimals' decimales (0 a 6), ex. -1.25. Renvoie le nombre de caracteres. */
int   fmt_float(char *buf, float v, int decimals);

/* Ecrit un entier non signe. Renvoie le nombre de caracteres. */
int   fmt_u32(char *buf, uint32_t v);

/* Lit un nombre decimal (accepte '.' ou ','), saute les espaces de tete.
 * *end (si non NULL) pointe apres le dernier caractere lu. */
float parse_float(const char *s, const char **end);

#endif
