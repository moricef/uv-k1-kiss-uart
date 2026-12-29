# Firmware KISS pour le kit TIDRADIO BT425 (carte LT-BT8208B-V1.1)

Pont transparent entre l'UART du K1 (38 400 bauds) et le Bluetooth LE : service BLE KISS
standard, Nordic UART et `FF00`. Nom Bluetooth : `K1 KISS`.

## Matériel
- Puce TLSR8208, famille B80, révision A1 (`0xFE`), flash 128 Ko (JEDEC `85 44 11`).
- UART : TX `PB4`, RX `PB2`. Bouton : `PB5` (actif bas). LED bleue : `PB7`. État de liaison : `PB6`.
- Cadre à trois pastilles : carrée = 3 V (ne rien relier), milieu = GND, ronde du bout = SWS.
- Programmateur : Lilygo T3 V1.6.1, `GND` et `IO4` (SWS), avec `sws-esp32.patch` appliqué à
  <https://github.com/selvalt7/esp32-telink-swire-programmer>. Kit allumé sur sa batterie.

## Commandes, depuis la racine du projet
```sh
bash archives/firmware/tlsr8208/build.sh
python3 archives/firmware/tlsr8208/dump.py /dev/ttyACM0 sauvegarde.bin
python3 archives/firmware/tlsr8208/flash.py /dev/ttyACM0 build/tlsr8208/k1-kiss-lt807kit.bin sauvegardes/bt425-lt807-1.bin
# Remettre le firmware d'origine :
python3 archives/firmware/tlsr8208/flash.py /dev/ttyACM0 sauvegardes/bt425-lt807-1.bin sauvegardes/bt425-lt807-1.bin
```
`flash.py` ne touche pas aux réglages ni à l'adresse Bluetooth (au-delà de `0x10000`).
Tests : `test_flash.py IMAGE SAUVEGARDE`, `test_ota.py IMAGE`, `test_power.c` et `../telink/test.sh`.

## État au 28/12/2026

Version 1.3 installée sur le kit. Vérifié sur le kit, entièrement par Bluetooth avec `ota.py` :
- 1.2 vers 1.3, 1.3 vers le firmware d'origine (sauvegarde du kit), puis origine vers 1.3 ;
- le firmware d'origine accepte la mise à jour sans appairage ni appui sur le bouton ;
- commandes AT, 564 octets de pile jamais utilisés.
Réception et émission avec le K1 et APRS Connect : confirmées par l'utilisateur avec la version 1.1.
Consommation non mesurée. Un seul kit testé.

Les versions 1.1 et 1.2 ne peuvent pas recevoir le firmware d'origine (61 140 octets) : passer par la 1.3.
Kit éteint, le premier appui l'allume seulement : relâcher, puis tenir 3 s pour ouvrir la mise à jour.

## Dépannage

- **Kit introuvable** : il n'accepte qu'une connexion. Vérifier d'abord qu'un téléphone n'y est pas
  connecté, et avec `hcitool con` que le PC n'a pas une autre connexion en attente (`state 5`).
- **Puce muette par les fils** : mettre `RESETB` (broche 19) à la masse une seconde en pontant le petit
  condensateur au-dessus du quartz, pendant que `flash.py` attend le contact. L'écriture reprend seule.

## Commandes AT

Depuis le PC : `/usr/bin/python3 archives/firmware/tlsr8208/at.py ADRESSE 'AT+GMR' 'AT+STACK?'`
Par Bluetooth, écrire sur `FF22` (lignes terminées par CR ou LF), réponses notifiées sur `FF21` :
`AT`, `AT+GMR`, `AT+NAME?`, `AT+NAME=…` (18 caractères ASCII), `AT+BAUD?`, `AT+BAUD=0..9`,
`AT+RFPW?`, `AT+RFPW=0..39` (0 = 11,5 dBm, 24 = 2,9 dBm par défaut, 39 = -3,5 dBm), `AT+LBDADDR?`,
`AT+STACK?` (octets de pile jamais utilisés depuis le démarrage),
`AT+RST`, `AT+RESTORE`. Codes de débit de l'original : 2 = 9600, 3 = 14400, 4 = 19200, 5 = 38400,
6 = 57600, 7 = 115200, 8 = 256000, 9 = 460800, 0 = 576000, 1 = 1000000.
Les réglages s'appliquent après `AT+RST` et sont conservés en `0xF000`, y compris après une mise à jour.
`make bt-info` et `make bt-baud` fonctionnent avec ce canal. Pas de commandes AT par le port série du K1.
Tests : `test_at.c`.

## Installation et mise à jour par Bluetooth

Boîtier fermé, téléphone déconnecté, kit allumé :
- **depuis le firmware d'origine** : aucun appui, lancer directement la commande ;
- **depuis notre firmware** : tenir le bouton 3 s, la LED bleue clignote pendant 2 min.

    /usr/bin/python3 archives/firmware/tlsr8208/ota.py IMAGE [ADRESSE]

L'outil cherche `K1 KISS` : donner l'adresse si le kit s'annonce `TIDRADIO KIT`. IMAGE est notre image, ou une
sauvegarde du firmware d'origine pour y revenir. Vérifier ensuite avec `make bt-info BT=ADRESSE`.

La nouvelle image est écrite à côté de l'ancienne et n'est activée que si son CRC est bon. Une image valide
mais défectueuse au démarrage oblige à repasser par les fils. Un appui court éteint le kit au relâchement.

## Limites
- La pile Bluetooth est une bibliothèque binaire de Telink.
- La puce porte le code OTP `0x10000000`, refusé par les bibliothèques publiques.
  `accept_code.py` adapte ce contrôle dans l'image : ne pas la diffuser sans vérifier la licence.
- Version installée le 27/12 : ni veille, ni commandes AT, ni mise à jour Bluetooth.
- Version complète, installée le 28/12 : la puce dort entre deux annonces, jamais pendant une connexion, car
  le K1 envoie ses trames sans prévenir. Gain sur l'autonomie non mesuré.
- Pas de surveillance de la batterie : la puce est alimentée en 3,0 V régulés, et aucune
  broche reliée à la batterie n'a été identifiée.

## État au 27/12/2026
Installé sur le kit, écriture relue et vérifiée. Avec APRS Connect sur Samsung : 4 trames
reçues, 2 envoyées, et `TX 2` affiché par le K1 (compteur incrémenté après modulation).
Bouton vérifié par l'utilisateur.

Non vérifié : décodage des émissions par un autre récepteur, autonomie, restauration du firmware
d'origine (par les fils : testée en simulation seulement ; par Bluetooth : vérifiée sur le kit).

## Dépendances hors du dossier
Dans `build/toolchains/`, non versionné :
- `tc_ble_sdk_3412` : <https://github.com/telink-semi/tc_ble_simple_sdk>, tag `V3.4.1.2_Patch_0005` ;
- `tc_ble_simple_sdk` : même dépôt, V3.4.2.2, pour l'outil `check_fw` ;
- `tc32` : compilateur tc32-elf-gcc 4.5.1 ;
- `esp32-telink-swire-programmer` : révision `52d0611`.

Programmateur compilé avec ESP-IDF 5.3.5 dans `build/sws-esp32`, options
`-DIDF_TARGET=esp32 -DSWS_GPIO=4 -DALLOW_FLASH_WRITE=1`. Sans la dernière, il est en lecture seule.

## Sauvegardes (`sauvegardes/`, à copier ailleurs)
- `bt425-lt807-1.bin` : flash d'origine du kit, 128 Ko, contient son adresse Bluetooth.
- `lilygo-t3-v1.6.1-4MB.bin` : iGate APRS de la Lilygo, **pas encore remis**. Contient sans doute ses
  réglages et identifiants : ne pas le publier.

Pour remettre l'iGate, Lilygo seule branchée :
```sh
source ~/.espressif/v5.3.5/esp-idf/export.sh
python -m esptool --chip esp32 --port /dev/ttyACM0 -b 921600 write_flash 0 sauvegardes/lilygo-t3-v1.6.1-4MB.bin
```

## Diagnostic
Kit muet et LED éteinte après un flash : vérifier d'abord le code OTP. Sans `accept_code.py`, le SDK V3.4.2.2 a échoué ainsi sur ce kit.
Si `dump.py` ou `flash.py` ne trouvent pas la puce, allumer le kit : éteint, elle ne répond pas.
