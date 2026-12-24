/**
 * @file    usbproto.h
 * @brief   Protocole USB des gains PID (utilise par les scripts MATLAB). C pur, teste sur PC.
 *
 * Une commande par ligne, terminee par CR et/ou LF :
 *   K kp ki kd kp_v ki_v kp_psi kd_psi u_v_max   8 gains, appliques ensemble
 *                     -> "GAINS ... 1"  ou  "ERR gains"
 *   G                 -> "GAINS kp ki kd kp_v ki_v kp_psi kd_psi u_v_max custom"
 *                        (custom = 1 : gains envoyes par MATLAB, 0 : model_gains.h)
 *   S                 sauvegarde les gains en flash (moteurs arretes seulement)
 *                     -> "# reglages sauvegardes en flash" / "# sauvegarde refusee ..." / "# ERREUR ..."
 *   p                 telemetrie CSV 50 Hz on/off (en-tete "t_ms,..." a l'activation)
 * Toute autre ligne est ignoree sans reponse. Rien n'est renvoye en echo.
 */
#ifndef USBPROTO_H
#define USBPROTO_H
#include <stdbool.h>
#include <stddef.h>

#define USB_N_GAINS 8

typedef enum {
  USB_NONE = 0,     /* ligne vide ou inconnue : pas de reponse */
  USB_SET_GAINS,    /* K valide : k[] rempli                    */
  USB_BAD_GAINS,    /* K invalide : repondre "ERR gains"        */
  USB_GET_GAINS,    /* G                                        */
  USB_SAVE,         /* S                                        */
  USB_TELEMETRY     /* p                                        */
} usb_cmd_t;

/* Analyse une ligne (sans CR/LF). Pour K, ecrit les 8 gains dans k. */
usb_cmd_t usb_parse(const char *line, float k[USB_N_GAINS]);

/* Memes regles que cfg_valid : finis, |valeur| < 1000, 0 < U_V_MAX <= PID_U_V_LIMIT */
bool usb_gains_ok(const float k[USB_N_GAINS]);

/* Ecrit "GAINS g0 ... g7 custom\r\n" dans buf (taille >= 160). Renvoie la longueur. */
size_t usb_format_gains(char *buf, size_t size, const float k[USB_N_GAINS], bool custom);

#endif /* USBPROTO_H */
