# KISS TNC 1.3 pour F4HWN Fusion 8.0.0

KISS TNC transforme un Quansheng UV‑K1 ou UV‑K5 V3 en TNC KISS pour APRS et packet AFSK 1 200 bauds.
Cette version ajoute la prise K‑Plug à l’USB‑C : le poste peut alors dialoguer avec un câble de
programmation ou un adaptateur Bluetooth.

**Télécharger : [KISSTNC.zip](https://github.com/moricef/uv-k1-kiss-uart/releases/latest/download/KISSTNC.zip)**

**Débutant ? Suivre le [tuto pas à pas](TUTO.md)** : du poste au téléphone, avec le module Bluetooth TIDRADIO.

**Aussi dans ce dépôt : [CW FM](App/apps/cwfm/README.md)**, messages Morse tout prêts, audibles en FM
([télécharger](https://github.com/moricef/uv-k1-kiss-uart/releases/tag/cwfm-v1.0)).

## D’où vient cette application

- **KISS TNC** est l’œuvre de Johan Denoyer, F4WAT ([jdenoy](https://github.com/jdenoy)).
- Elle fait partie du **firmware Fusion** d’Armel, F4HWN ([armel](https://github.com/armel/uv-k1-k5v3-firmware-custom)),
  qui fournit aussi le chargeur d’applications.
- Ce dépôt part de [KISS TNC 1.1 du tag v8.0.0](https://github.com/armel/uv-k1-k5v3-firmware-custom/tree/v8.0.0/App/apps/kisstnc)
  et n’y ajoute que le port K‑Plug : choix du port (touche **4**) et du débit (touche **5**).
  Toutes les différences sont dans [`kplug.patch`](App/apps/kisstnc/kplug.patch), à appliquer avec `patch -p1` depuis
  `App/apps/kisstnc` du tag v8.0.0.

C’est une version modifiée, non officielle, sans lien avec le catalogue de F4HWN. La version 1.1 du catalogue ne
gère que l’USB.

## Installation avec UV Studio

Il faut un UV‑K1 ou un UV‑K5 V3 sous **Fusion v8.0.0**, un câble USB‑C de données et un navigateur de bureau
compatible Web Serial (Chrome, Edge, Brave, Opera ou Firefox 151+). Si le poste n’a pas encore ce firmware, suivre
d’abord les [notes de la version 8.0.0](https://github.com/armel/uv-k1-k5v3-firmware-custom/releases/tag/v8.0.0),
sauvegarde de la calibration comprise.

1. Télécharger [KISSTNC.zip](https://github.com/moricef/uv-k1-kiss-uart/releases/latest/download/KISSTNC.zip) et le décompresser : il contient `KISSTNC.app`.
2. Allumer le poste normalement (pas en mode DFU) et le relier à l’ordinateur.
3. Ouvrir [UV Studio](https://armel.github.io/uvstudio/), rubrique **Apps**, et connecter la radio.
4. Onglet **Communauté**, bouton **Installer un .app** : choisir `KISSTNC.app` dans **Fichier app (.app)**, puis
   **Installer l’app**.
5. Sur le poste, ouvrir le menu des applications avec **F** puis **7**, choisir `KISS TNC` et appuyer sur **M**.

L’application garde le nom `KISS TNC` : n’en installer qu’une seule copie. Si la version 1.1 du catalogue est déjà
présente, la mettre à jour avec ce fichier ou la supprimer d’abord. Réinstaller ensuite KISS TNC depuis le catalogue
officiel ferait perdre le port K‑Plug.

## Utilisation

Le premier lancement utilise l’USB. La touche **4** commute entre
`APP_SERIAL_USB` et `APP_SERIAL_KPLUG`. Fusion réserve un seul port par
exécution. L’application mémorise donc le choix puis demande sa propre relance
par `handoff`. Relâcher la touche pour terminer la bascule. Si le menu
réapparaît, rouvrir KISS TNC. Une trame en attente est abandonnée à la bascule.

| Port | Réglage du client KISS | Indication |
|---|---|---|
| USB‑C | USB CDC, débit ignoré | `USB` si DTR actif, sinon `NO USB` |
| K‑Plug | UART TTL 3,3 V, 9 600 ou 38 400 bauds, 8N1, sans contrôle de flux | `K-PLUG` si l’UART est disponible, `NO UART` sinon |

Le K‑Plug n’indique pas la présence d’un câble. Utiliser un câble de
programmation compatible. Le contact RX est partagé avec le PTT du micro.
Les deux ports utilisent le même KISS et la même modulation radio AFSK 1 200 bauds.

- **5** en mode K‑Plug change le débit entre 38 400 (par défaut) et 9 600 bauds.
  Le débit affiché est mémorisé. La relance automatique vide les trames partielles.
- **1** active ou coupe le haut-parleur. Ce réglage reste mémorisé.
- **2** envoie une trame de test au client sur le port sélectionné, sans émission RF.
- **3** active ou désactive la réception seule (`RX ONLY` ou `RX UART`).
  Ce mode est conservé pendant la bascule automatique et réinitialisé après
  une sortie normale par **EXIT**.

## Vérification Bluetooth avec un TIDRADIO KIT

Le [profil du TD-BL-1 d’origine](https://github.com/PACKET-P/tidradio-bl1-kiss/blob/main/docs/STOCK-PROTOCOL.md)
utilise le service BLE `FF00`. Vérifier les UUID sur son exemplaire, car le
nom Bluetooth seul ne garantit pas la version du module. Un seul client BLE doit être connecté.
Sur le kit testé (YHD VerLT807), le débit initial était de 9 600 bauds.
Après changement et reconnexion, le kit a confirmé **38 400 bauds**.
Utiliser **4** pour sélectionner K‑Plug si nécessaire. Sur la v1.3, si
l’écran indique 9 600, appuyer sur **5** pour afficher `5 Baud 38400`.
La v1.2 utilise déjà 38 400 bauds en mode K‑Plug.

### Avec nRF Connect sur Android

1. Fermer Odmaster et connecter `TIDRADIO KIT` dans nRF Connect.
2. Sous `0000ff00-0000-1000-8000-00805f9b34fb`, activer les notifications
   de `FF01` (UUID commençant par `0000ff01`).
3. Dans KISS TNC, vérifier que le poste affiche `K-PLUG` ou `RX UART`
   et appuyer sur **2**. La trame fait 39 octets, parfois répartis sur
   plusieurs notifications. Elle commence par `C0 00 82 A0 B4 96 62 40 60`,
   contient `>UV-K1 KISS TNC test` et finit par `C0`. Aucun paquet RF
   n’est nécessaire pour ce test du sens poste vers téléphone.
4. Si les octets sont incohérents, vérifier le débit du kit. Activer les
   notifications sur `FF21`, puis sur `FF22` choisir une écriture avec
   réponse (« Write Request »). Envoyer en hexadécimal
   `41 54 2B 42 41 55 44 3F 0D 0A` (requête `AT+BAUD?` suivie de CR LF).
   Comparer la réponse, par exemple `+BAUD: 38400bps`, avec le débit du K1. Ne rien envoyer sur
   `FF02`, qui transmettrait les octets au K1. Si les UUID ne correspondent
   pas, relever les services du kit avant de poursuivre.

### Avec BlueZ sous Linux

La commande `make bt-profile` lit les services BLE et les informations du
service standard `180A`, sans envoyer de commandes AT. Le kit testé annonce
le modèle **BT425** (`2A24`), le fabricant **EHOLDER** (`2A29`) et le firmware
**LT807** (`2A26`). La révision matérielle (`2A27`) est absente.
`make bt-info` interroge aussi le débit et la version du module par commandes AT.
L’identifiant constructeur BLE `0x0211` correspond à
[Telink](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Assigned_Numbers/out/en/index-en.html).
Il ne permet pas de déduire le modèle exact du microcontrôleur.
Le service de données `FF00` est présent. Le service `AE00` est absent.
L’[outil PACKET/P](https://github.com/PACKET-P/tidradio-bl1-kiss/blob/main/web/js/ble.js)
exige les caractéristiques `AE01` et `AE02` d’une autre révision du BL-1.
Ne pas utiliser son image JieLi AC632N sur cet exemplaire.

Déconnecter nRF Connect avant de lancer `make test-bt` sur le PC. Si
plusieurs kits sont connus, utiliser `make test-bt BT=AA:BB:CC:DD:EE:FF`
avec l’adresse du kit. L’outil nécessite BlueZ, `python3-dbus` et `python3-gi`
pour le Python système. Il interroge le débit sans le modifier si le canal
de commande est présent, puis écoute les notifications pendant 60 secondes.
Appuyer sur **2** à l’invite. Le succès est indiqué par `PASS KISS BLE`.
La commande `make test-bt-mock` vérifie séparément le traitement avec un
kit simulé, sans accès Bluetooth.

### Réglage persistant du débit du kit

La commande `make bt-baud` lit le débit du kit sans le modifier. Pour le changer,
indiquer explicitement l’adresse Bluetooth du kit et le débit souhaité.
Remplacer l’adresse d’exemple par celle affichée lors de la lecture.

```sh
make bt-baud BT=AA:BB:CC:DD:EE:FF BAUD=38400
```

Le réglage passe par le canal de commande du kit (`FF22`, réponses sur `FF21`).
Si le débit diffère, la commande demande le changement puis redémarre le kit.
La liaison BLE peut se couper avant l’accusé de réception du redémarrage.
Le contrôle final relit le débit après reconnexion au même appareil.
Pour revenir à 9 600 bauds, utiliser la même commande avec `BAUD=9600`.
Le réglage sur le K1 reste indépendant.

### Firmware KISS libre pour le kit

Le kit BT425 / LT807 (carte `LT-BT8208B-V1.1`) a son propre firmware KISS, qui s’installe par Bluetooth depuis
**<https://moricef.github.io/tidradio-bt425-kiss-web/>** ([sources](https://github.com/moricef/tidradio-bt425-kiss)).
Il s’annonce `K1 KISS` et APRS Connect s’y connecte directement par un canal Bluetooth LE TNC (KISS, port 0), sans
passerelle. Sur le K1, choisir `K-PLUG` à 38 400 bauds.

Les paragraphes sur `TIDRADIO KIT`, les commandes AT et les cibles `make bt-*` concernent le firmware d’origine. La
première version du firmware libre reste dans `archives/firmware/tlsr8208` pour mémoire : ne pas l’installer.

### Avec APRS Connect et le firmware d'origine

Le kit testé a transmis la trame de la touche **2** au PC à 38 400 bauds.
Le canal [Bluetooth LE TNC](https://aprsconnect.com/docs/ble-tnc) d’APRS
Connect sur le Samsung refuse toutefois le service propriétaire `FF00`
du kit. Il attend un service BLE KISS ou Nordic UART. Changer le débit,
le numéro de port KISS ou le réglage de protocole ne modifie pas les
services Bluetooth annoncés par le kit.

Pour une connexion directe sous Android, sélectionner le mode USB sur le K1
et le canal [USB TNC](https://aprsconnect.com/docs/connect-a-radio) avec
un câble USB de données et le téléphone en mode hôte OTG. Pour conserver
le kit Bluetooth, il faut une passerelle qui expose ses données en KISS
sur TCP au canal **Network TNC** d’APRS Connect.

## Vérification du câble sous Linux

Brancher le câble de programmation entre la double prise du poste et le PC.
Sélectionner K‑Plug à 38 400 bauds avec **4** et **5** si nécessaire, puis passer en réception seule
avec **3**. Depuis la racine du projet, lancer `make test-link`. La commande
ouvre le seul `/dev/ttyUSB*` en lecture seule à 38 400 bauds. Si plusieurs
ports sont présents, préciser par exemple `make test-link PORT=/dev/ttyUSB1`.
Le port USB-C natif du poste est généralement `/dev/ttyACM0` et doit être
sélectionné explicitement pour tester le mode USB.

Dès que le terminal indique « Écoute », appuyer sur **2** dans KISS TNC.
Le contrôle attend 60 secondes et affiche `PASS KISS` à réception de la trame
de test complète. Ce contrôle vérifie le sens poste vers PC. Pour afficher
aussi les autres trames reçues, utiliser la commande suivante.

```sh
python3 App/apps/kisstnc/test/kiss_host.py /dev/ttyUSB0 --listen 60
```

## Compilation et tests autonomes

Sous Linux, utiliser Bash, Make, Python 3, GCC Arm Embedded
(`arm-none-eabi-gcc`, `arm-none-eabi-objcopy`), GCC ou Clang natif et,
pour le test ARM, `qemu-system-arm` avec la machine `microbit`.

```sh
make             # compile et vérifie build/Apps/KISSTNC.app
make test        # recompile et exécute tous les tests
make clean       # supprime les fichiers générés
```

- `check_app.py` contrôle l’en-tête FAP1, les tailles, les CRC et le contenu du paquet.
- `test_tnc.py` compare USB et K‑Plug sur PC avec une API simulée. Il couvre
  la réception et l’émission AX.25, le bouclage audio, les échappements KISS,
  un délai d’écriture USB dépassé et une trame UART à 9 600 et à 38 400 bauds.
- `arm_smoke.sh` exécute le code ARM du fichier `.app` à son adresse
  `0x20000280` sous QEMU. Il simule les services du chargeur, les touches
  et les ports, y compris les états sans hôte USB et sans UART.

Ces tests ne valident ni le câblage, ni les temporisations sur le matériel
PY32, ni le trajet RF réel. Les écritures UART sont bloquantes et l’anneau DMA
de 256 octets ne signale pas les débordements. Le client doit envoyer une
seule trame à la fois, en particulier pendant une émission radio.

Licence Apache 2.0. Voir [LICENSE](LICENSE) et [NOTICE](NOTICE).
