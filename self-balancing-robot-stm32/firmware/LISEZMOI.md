# balbot_lite : programme du robot

Carte B-L4S5I-IOT01A (STM32L4S5), IMU LSM6DSL, pont L298N, 2 moteurs TT, 2 capteurs LM393, FreeRTOS V10.6.2.

## Compiler et flasher

- **STM32CubeIDE :** File > Import > Existing Projects into Workspace, choisir ce dossier, puis Build et Run.
- **Ligne de commande :** `make`, puis copier `build/balbot_lite.bin` sur le lecteur USB de la carte.
- **Sans compiler :** copier `prebuilt/balbot_lite.bin` sur ce lecteur.

## Dossiers

| Dossier | Contenu |
| --- | --- |
| `App/Inc/robot_setup.h` | tous les réglages du robot |
| `App/Src` | code du robot : 85 fonctions dans 14 fichiers |
| `Core` | initialisation de la carte, interruptions, `FreeRTOSConfig.h` |
| `Middlewares/FreeRTOS` | noyau FreeRTOS |
| `Drivers` | HAL et CMSIS de ST |
| `matlab` | réglage des gains et enregistrement par USB |
| `tools` | modèle et vérification sur PC |

## Utiliser le robot

1. Mettre sous tension sans bouger le robot pendant 2 s (LED2 clignote vite).
2. Le tenir droit (LED2 clignote lentement). Après 0,5 s, LED2 reste fixe : il est en équilibre.
3. Le bouton bleu arrête et redémarre. LED1 fixe signale une chute ou un défaut.

## Vérifier sur PC

`python tools/verify_firmware.py` compile le code C du robot pour le PC et lance 31 vérifications (gcc, numpy et scipy nécessaires).
