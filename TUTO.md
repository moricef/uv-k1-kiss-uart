# Relier son Quansheng UV‑K1 / UV‑K5 V3 à son téléphone en Bluetooth, pour l’APRS

## De quoi s’agit‑il ?

L’APRS est un système des radioamateurs : des stations envoient par radio leur position, la météo ou de courts
messages, qui s’affichent sur une carte.

Ici, le Quansheng capte ces signaux et le téléphone les affiche. Entre les deux, un petit module Bluetooth TIDRADIO se
branche sur la prise micro/casque du poste, à la place d’un câble.

D’origine, ce module sert à programmer des postes, et APRS Connect ne le reconnaît pas. Il lui faut donc un nouveau
logiciel, qui s’installe depuis une page web : rien à ouvrir, rien à souder.

## C’est pour qui ?

- **Radioamateurs :** réception et émission.
- **Les autres :** écoute uniquement. Émettre demande un indicatif.
- **Si l’APRS ne vous intéresse pas,** ce montage ne vous servira à rien : pour programmer ces postes, le câble USB‑C
  suffit.

## Ce qu’il faut

- un UV‑K1 ou un UV‑K5 V3 avec le firmware **Fusion v8.0.0** de F4HWN (les anciens UV‑K5 ne conviennent pas) ;
- un module Bluetooth TIDRADIO, version **BT425** ;
- un câble USB‑C de données, pas seulement de charge ;
- un ordinateur avec Bluetooth et Chrome ou Edge ;
- un téléphone Android avec l’application APRS Connect.

Pas encore Fusion v8.0.0 ? Suivez d’abord
[ses instructions](https://github.com/armel/uv-k1-k5v3-firmware-custom/releases/tag/v8.0.0), sauvegarde de la
calibration comprise.

> Projet amateur, gratuit et sans garantie. Si le nouveau logiciel du module ne démarre pas, il faut ouvrir le boîtier
> pour le réparer.

## 1. L’application KISS TNC sur le poste

Elle fait dialoguer le poste et le téléphone. Créée par Johan F4WAT, elle est modifiée ici pour accepter le module.

1. Téléchargez [KISSTNC.zip](https://github.com/moricef/uv-k1-kiss-uart/releases/latest/download/KISSTNC.zip) et
   décompressez‑le.
2. Allumez le poste et reliez‑le à l’ordinateur en USB‑C.
3. Ouvrez [UV Studio](https://armel.github.io/uvstudio/), rubrique **Apps**, et connectez le poste.
4. **Communauté**, puis **Installer un .app** : choisissez `KISSTNC.app`, puis **Installer l’app**.

Si `KISS TNC` est déjà sur le poste, supprimez‑la d’abord.

## 2. Le module Bluetooth (une seule fois)

1. Chargez le module et allumez‑le.
2. Sur l’ordinateur, ouvrez la [page d’installation](https://moricef.github.io/tidradio-bt425-kiss-web/) (en anglais).
3. **Connect**, puis choisissez `TIDRADIO KIT`.
4. **Install KISS**, puis attendez sans rien éteindre.
5. La page enregistre le logiciel d’origine sur votre ordinateur. **Gardez ce fichier :** lui seul permet de revenir en
   arrière.
6. Cochez la case, puis **Finish**. Le module s’appelle maintenant `K1 KISS`.

La page refuse votre module ? C’est sans doute une autre version, qui a
[son propre projet](https://github.com/PACKET-P/tidradio-bl1-kiss).

## 3. Le poste

1. Mettez‑vous sur **144.800 MHz** en FM, la fréquence APRS en Europe.
2. Débranchez l’USB et branchez le module sur la prise micro/casque.
3. **F** puis **7**, choisissez `KISS TNC`, puis **M**.
4. Touche **4** pour afficher `K-PLUG`. L’application redémarre ; si le menu revient, rouvrez‑la.
5. Le débit doit être 38400. Sinon, touche **5**.
6. **Sans indicatif :** touche **3** (réception seule, `RX UART`) à chaque lancement, et ne touchez pas au PTT.

## 4. Le téléphone

1. Allumez le module : sa LED bleue fait un éclat toutes les 2 secondes.
2. Dans APRS Connect, ajoutez un canal **Bluetooth LE TNC**.
3. Choisissez `K1 KISS`, protocole KISS, port 0. La LED devient fixe : c’est connecté.
4. Touche **2** sur le poste : un message de test arrive sur le téléphone, sans passer par la radio.

Les stations captées s’affichent ensuite au fur et à mesure.

## En cas de problème

- **`K1 KISS` introuvable :** fermez la page sur l’ordinateur, un seul appareil peut se connecter à la fois.
- **Module éteint :** il s’arrête après 1 h sans connexion. Un appui court le rallume.
- **Le test n’arrive pas :** vérifiez `K-PLUG` et 38400.
- **Le test arrive, mais aucune station :** il n’y en a peut‑être pas à portée. Essayez dehors.
- **Sous Linux, la page ne trouve pas le Bluetooth :** activez
  `chrome://flags/#enable-experimental-web-platform-features`, puis relancez le navigateur.

## Merci à

Johan F4WAT (KISS TNC), Armel F4HWN (Fusion et UV Studio) et PACKET/P (modèle de la page d’installation).
