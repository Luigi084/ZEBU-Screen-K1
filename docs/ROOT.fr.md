# Rooter sa K1, K1 Max ou K1C, pas à pas

[English](ROOT.md)

Le root donne accès au système de l'imprimante en SSH. C'est ce qui permet d'installer Moonraker, Fluidd ou Mainsail, puis ZEBU Screen K1. Comptez 30 à 45 minutes, mise à jour du firmware comprise.

> **À lire avant.** Le root est proposé par Creality lui-même, mais à vos risques : Creality garde la garantie du matériel, pas l'assistance sur le logiciel modifié. Une remise à zéro (étape 3) efface vos réglages de l'écran Creality et vos calibrations : notez ce que vous voulez garder.

## 0. Votre machine peut-elle être rootée ?

| Machine | Root officiel |
|---|---|
| K1, K1 Max, K1C (premières séries) | oui |
| K1C 2025, K1 Max 2025 | **non** : le menu « Root account information » a été retiré par Creality |

Pour savoir : sur l'écran, ouvrez **Réglages**. Si l'entrée **Root account information** (« Informations du compte root ») existe, c'est bon. Sinon, la machine est une version 2025 : ZEBU Screen K1 ne peut pas s'y installer.

## 1. Préparer

- Une clé USB, formatée en **FAT32** (taille d'unité d'allocation 4096).
- Un ordinateur sur le même réseau que l'imprimante. Windows 10 et 11 ont déjà SSH (dans PowerShell) ; Linux et macOS aussi (dans le Terminal).
- L'adresse IP de l'imprimante : dans les réglages réseau de son écran, ou dans la liste des appareils de votre box.

## 2. Mettre le firmware à jour

Le Helper Script demande le firmware **1.3.3.5 ou plus récent**. Votre version est affichée dans **Réglages**, rubrique des informations système.

Si votre version est ancienne, montez par étapes, sans en sauter :

| Version actuelle | Étapes |
|---|---|
| 1.2.9.14 ou plus ancienne | 1.2.9.15 (clé USB), puis 1.2.9.22, puis 1.3.0.30, puis 1.3.1.4 |
| 1.2.9.17 à 1.2.9.21 | 1.2.9.22, puis 1.3.0.30, puis 1.3.1.4 |
| 1.3.0.30 | 1.3.1.4 |
| 1.3.1.4 ou plus récente | directement la dernière |

Les firmwares sont sur le site de Creality (page de téléchargement de la K1, K1 Max ou K1C) et sur Creality Cloud. Pour installer par clé USB :

1. Copier le fichier `.img` à la racine de la clé.
2. Allumer l'imprimante et attendre l'écran d'accueil.
3. Brancher la clé à l'avant, appuyer sur **Upgrade** et attendre : l'imprimante redémarre seule.
4. Retirer la clé.

## 3. Remettre à zéro (conseillé)

Le Helper Script conseille de partir d'une machine remise à zéro : **Réglages**, puis la remise aux paramètres d'usine. Ensuite, refaire un **autotest** (Self-check) depuis les réglages.

À savoir : une remise à zéro supprime aussi le root et tout ce que le Helper Script a installé. Il faut refaire les étapes 4 et suivantes.

## 4. Activer le root

1. Sur l'écran : **Réglages**, puis **Root account information**.
2. Lire l'avertissement, cocher la case, **attendre 30 secondes**, appuyer sur **OK**.
3. Quand l'écran confirme, appuyer de nouveau sur **OK**.

L'écran indique l'utilisateur et le mot de passe : `root` et `creality_2023`.

## 5. Se connecter en SSH

Sur l'ordinateur, ouvrir PowerShell (Windows) ou le Terminal (Linux, macOS), puis taper, avec l'adresse de votre imprimante :

```
ssh root@192.168.1.50
```

- À la première connexion, répondre `yes` pour accepter la clé de l'imprimante.
- Mot de passe : `creality_2023`. Rien ne s'affiche pendant la frappe, c'est normal.
- L'invite devient `root@K1-xxxx` : vous êtes sur l'imprimante.

## 6. Installer Moonraker avec le Helper Script de Guilouz

ZEBU Screen K1 a besoin de Moonraker. Le Helper Script l'installe proprement :

```
git clone --depth 1 https://github.com/Guilouz/Creality-Helper-Script.git /usr/data/helper-script
sh /usr/data/helper-script/helper.sh
```

Si `git clone` échoue avec une erreur de certificat, taper d'abord `git config --global http.sslVerify false` puis recommencer. Vérifiez aussi que la date et l'heure de l'imprimante sont justes.

Dans le menu du Helper Script :

1. **Install** : **Moonraker and Nginx** (en premier).
2. **Install** : **Fluidd** ou **Mainsail**, pour piloter la K1 depuis un navigateur.
3. Quitter le menu.

Si Moonraker, Fluidd ou Mainsail de Creality étaient déjà installés, les retirer d'abord depuis le menu **Remove** du Helper Script.

Contrôle : `http://adresse-de-la-k1:4408` ouvre Fluidd (ou `:4409` pour Mainsail).

## 7. Installer ZEBU Screen K1

Toujours en SSH :

```
wget --no-check-certificate -qO- https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-K1/main/get.sh | sh
```

ZEBU Screen s'affiche aussitôt, en essai : un redémarrage ramène l'écran précédent.

- Il vous plaît : `zebu-screen garder`.
- L'image est à l'envers : `zebu-screen tourner`.
- Revenir en arrière : `zebu-screen retour`.

## En cas de souci

| Problème | Solution |
|---|---|
| « Imprimante éteinte » à l'écran | Moonraker ne répond pas : refaire l'étape 6, puis `zebu-screen relancer` |
| L'écran ne réagit pas au doigt au bon endroit | Ajouter `"touch": {"invert_x": true}` (ou `invert_y`, `swap_xy`) dans `config.json`, puis `zebu-screen relancer` : voir [réglages](CONFIGURATION.fr.md) |
| Écran noir | `zebu-screen journal` pour lire les messages, `zebu-screen retour` pour revenir à l'écran précédent |
| `ssh` refuse le mot de passe | Le root a été perdu (remise à zéro ou mise à jour) : refaire l'étape 4 |

Sources : [wiki du Helper Script](https://guilouz.github.io/Creality-Helper-Script-Wiki/) (installation du firmware, accès root, installation du script) et [K1 Series Annex de Creality](https://github.com/CrealityOfficial/K1_Series_Annex).
