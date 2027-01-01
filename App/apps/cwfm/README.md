# CW FM

Messages Morse tout prêts, **audibles sur un récepteur FM ordinaire** (F2A) : la porteuse FM reste en place et une
tonalité de 700 Hz est manipulée. Pour UV‑K1 / UV‑K5 V3 avec le firmware Fusion v8.0.0 de F4HWN.

État : fonctionne sur un UV‑K1 (essai du 2 janvier 2027). Tests sur PC avec un poste simulé :
`python3 -B test/test_cwfm.py`.

| Touche | Action |
|---|---|
| 1 | `CQ CQ CQ DE <MyCall> <MyCall> K` |
| 2 | `<MyCall>` |
| 3 | `5NN <numéro>` |
| 4 | `TU <MyCall>`, puis le numéro augmente |
| 5, 6 | `TU 73`, `QRZ?` |
| 7, 8, 9 | messages personnels, 31 caractères |
| 0 | CW FM Edit : messages 7 à 9 et MyCall |
| Haut / Bas | vitesse, 8 à 30 mots/min |
| F puis Haut / Bas | numéro de série |
| * | haut‑parleur |
| EXIT | quitter |

Pendant l’émission, n’importe quelle touche arrête le message, PTT compris. Une émission dure 60 s au plus.
Le VFO doit être en FM ; `TX OFF` s’affiche si le poste refuse d’émettre.

Installation : télécharger [CWFM.zip](https://github.com/moricef/uv-k1-kiss-uart/releases/download/cwfm-v1.0/CWFM.zip),
le décompresser, puis installer `CWFM.app` et `CWFMEdit.app` avec UV Studio (**Apps → Communauté → Installer un .app**).

Compilation : `make cwfm` à la racine.

Dérivée de CW Mem et CW Mem Edit (Johan Denoyer F4WAT) et de Beacon (Armel F4HWN), sous licence Apache 2.0.
