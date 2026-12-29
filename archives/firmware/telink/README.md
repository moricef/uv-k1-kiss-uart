# Prototype Telink pour cartes de développement

> Le firmware installé sur le kit est dans [`../tlsr8208`](../tlsr8208/README.md). Il réutilise
> `app_att.c`, `app_att.h` et `spp.c` de ce dossier : ne pas les supprimer.

Les deux ELF dans `build/telink-reference` ciblent les cartes d’évaluation
B85 et B87 du SDK Telink. **Ne pas les installer sur le BT425.** La lecture
BLE du module indique LT807 et un identifiant Telink. La caractéristique
`…2b12` du service `…1911` renvoie `00`. Cela ne permet de déduire ni la
puce ni le brochage, le plan de flash ou les possibilités de restauration.

Le prototype diffuse le [service BLE KISS](https://github.com/hessu/aprs-specs/blob/master/BLE-KISS-API.md)
et expose aussi Nordic UART et la paire de données FF01/FF02. Un seul flux
UART 38 400 bauds utilise le profil abonné, priorité KISS puis NUS puis FF00.
Le MTU ATT est 23. Le client doit activer les notifications avant d’écrire.
Le prototype conserve les octets KISS y compris les échappements. En cas de
saturation, il coupe la connexion. Il ne reproduit ni les commandes AT, ni
l’OTA, ni la gestion d’énergie du module. Les broches PB1 TX et PB0 RX sont
celles des exemples du SDK. Aucun essai sur silicium n’a été réalisé.

## Essais sans programmer de matériel

- `make test-telink` exerce le code C compilé sur le PC avec l’API BLE et le
  DMA simulés. Le test rejoue la trame de la touche 2 et simule la congestion.
- `make demo-kiss` fait annoncer **K1 KISS DEMO** par BlueZ pendant 120 s.
  Un téléphone abonné reçoit une trame de démonstration NOCALL toutes les
  15 secondes. Les écritures sont ignorées et aucun port du poste n’est ouvert.
  Le PC utilise BlueZ pour le GATT et le code de transport C pour le rejeu.
- `make telink-reference` compile les deux cibles dans un répertoire temporaire,
  contrôle les UUID, handles et déclarations GATT des images liées puis conserve
  les ELF et journaux. Aucun paquet de mise à jour n’est produit.

## Dépendances

Le SDK et le compilateur sont dans `build/toolchains` sur la machine de travail.
Sur une autre machine Linux x86-64, installer Git, GCC, CMake, Ninja, patch,
Python 3 et indiquer les chemins vers ces dépôts avec TELINK_SDK et TC32.

- [Telink tc_ble_single_sdk](https://github.com/telink-semi/tc_ble_single_sdk/tree/fbc17e70dec1f5151c405798554421c0443de8d2),
  version 3.4.3.2. Le script utilise git archive à cette révision et applique
  sdk.patch à la copie. Le patch adapte les exemples Telink sous Apache 2.0.
  Les bibliothèques liées restent soumises aux licences du SDK.
- [TC32 Linux](https://github.com/flyskywhy/tc32/tree/8ec375bb95ef63b6d0a4b18008913c03e7928710),
  tc32-elf-gcc 4.5.1. Le chemin désigne le parent de bin.
