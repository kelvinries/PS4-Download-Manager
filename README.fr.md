# PS4 Download Manager

Gestionnaire de téléchargements pour **PS4 avec GoldHEN**. Vous ouvrez une page sur votre téléphone ou votre PC, vous collez un lien et la console télécharge elle-même le fichier avec plusieurs connexions simultanées. Elle extrait également les archives compressées et installe les fichiers PKG qu'elles contiennent automatiquement.

Version PS4 créée par **Kelvin Ries** ([@KelvinRies_ sur X](https://x.com/KelvinRies_)). Version actuelle : **0.16.57** (voir `src/version.h`).

- **Télécharger l'application (toujours la dernière version) :** [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg) · [page de la dernière version](https://github.com/kelvinries/PS4-Download-Manager/releases/latest)
- **Guide complet d'utilisation :** [`docs/GUIA.md`](docs/GUIA.md)
- **Scripts de tutoriels vidéo :** [`docs/ROTEIROS-VIDEO.md`](docs/ROTEIROS-VIDEO.md)

## 🚀 Démarrer de zéro : choisissez votre parcours

Les deux parcours mènent au même résultat. Suivez **uniquement le vôtre**, du début à la fin.

- 🖥️ **[J'ai un PC](#jai-un-pc)** : vous téléchargez et installez tout depuis l'ordinateur.
- 📱 **[Téléphone uniquement](#telephone-uniquement)** : vous n'avez pas de PC ou préférez tout faire depuis le téléphone.

**Avant tout, dans les deux cas (une seule fois) :**
1. Activez **GoldHEN** sur la PS4, comme vous en avez l'habitude.
2. Sur la PS4, ouvrez **GoldHEN → Debug Settings → Server Settings** et activez **PayLoader Server** (port **9090**). Activez également **FTP Server** (port **2121**) si vous comptez utiliser le FTP.

<a id="jai-un-pc"></a>

### 🖥️ J'ai un PC

**1. Téléchargez l'application sur le PC :** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**

**2. Transférez le fichier vers la PS4,** de l'une de ces deux façons :
- **Clé USB** (formatée en exFAT ou FAT32) : copiez `PS4DM.pkg` à la **racine** de la clé, hors de tout dossier, puis branchez-la sur la PS4.
- **FTP** (sans clé USB) : avec un client FTP comme FileZilla, connectez-vous à `IP-de-la-PS4`, port **2121**, et envoyez `PS4DM.pkg` dans le dossier **`/data/pkg`**.

**3. Installez :** sur la PS4, **GoldHEN → Debug Settings → Package Installer** → choisissez `PS4DM.pkg`. L'icône **PS4 Download Manager** apparaît sur l'écran d'accueil.

**4. Ouvrez l'application.** La TV affiche l'**adresse** (par exemple `http://192.168.1.80:8130`) et un **code à 4 chiffres**.

**5. Sur le PC,** saisissez cette adresse dans le navigateur, entrez le code et c'est prêt : collez un lien et cliquez sur **Télécharger**.

**Bonus sur PC :**
- **Extension navigateur :** envoie vers la PS4 les liens des sites que vous ouvrez sur PC. Téléchargez [PS4DM-extensao-1.1.1.zip](https://github.com/kelvinries/PS4-Download-Manager/releases/download/v0.16.54/PS4DM-extensao-1.1.1.zip) ([installation : Guide, section 16](docs/GUIA.md#16-extensão-para-o-navegador-do-pc)).
- **Envoyer des fichiers du PC vers la PS4** directement depuis la page, sans FTP ([Guide, section 15](docs/GUIA.md#15-enviar-arquivos-do-pc-ou-celular)).

<a id="telephone-uniquement"></a>

### 📱 Téléphone uniquement

**1. Téléchargez l'application sur le téléphone :** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**

**2. Transférez le fichier vers la PS4,** de l'une de ces deux façons :
- **Clé USB avec adaptateur OTG** (formatée en exFAT ou FAT32) : branchez la clé sur le téléphone, copiez `PS4DM.pkg` à sa **racine**, hors de tout dossier, puis branchez la clé sur la PS4.
- **Application FTP sur téléphone** (sans clé USB) : connectez-vous à `IP-de-la-PS4`, port **2121**, et envoyez `PS4DM.pkg` dans le dossier **`/data/pkg`**.

> Le navigateur de la PS4 ne peut pas enregistrer de fichiers, le pkg doit donc arriver par l'un de ces deux moyens. Ce n'est nécessaire que la première fois : ensuite, les mises à jour arrivent automatiquement via la notification sur la TV.

**3. Installez :** sur la PS4, **GoldHEN → Debug Settings → Package Installer** → choisissez `PS4DM.pkg`. L'icône **PS4 Download Manager** apparaît sur l'écran d'accueil.

**4. Ouvrez l'application.** La TV affiche un **code QR** et un **code à 4 chiffres**.

**5. Sur le téléphone,** pointez la caméra vers le code QR, ouvrez le lien, saisissez le code et c'est prêt : collez un lien et appuyez sur **Télécharger**.

> **Astuce :** le téléphone doit être sur le **même réseau Wi‑Fi** que la PS4, pas en données mobiles.

---

**Dans les deux cas :** une fois le téléchargement lancé, vous pouvez appuyer sur le bouton PS et jouer. Le téléchargement, l'extraction et l'installation continuent automatiquement (voir ci-dessous). Les détails pas à pas se trouvent dans le **[Guide complet](docs/GUIA.md)**.

## 🎮 Jouez pendant le téléchargement

L'application fonctionne en **arrière-plan**. Après avoir lancé le téléchargement, appuyez sur le bouton PS et **jouez normalement** :

- les **téléchargements**, l'**extraction** (ZIP, RAR, 7z) et l'**installation des PKG** continuent automatiquement via un service en arrière-plan (le *daemon*) ;
- cela reste vrai **même si l'application est fermée**. Si la PS4 ferme l'application lorsque vous lancez un jeu, le travail continue ;
- **pour voir et contrôler depuis votre téléphone ou PC, l'application doit être ouverte.** La page web est hébergée dans l'application : lorsqu'elle est fermée, la page n'est pas accessible. Quand vous la rouvrez, tout s'affiche à jour.

> 😴 **Mode repos : l'application ne télécharge pas en mode repos.** En mode repos, la PS4 suspend les programmes GoldHEN, y compris le service d'arrière-plan. L'option « Rester connecté à Internet » ne s'applique qu'au PlayStation Store.
> - **Pour télécharger la nuit :** dans **Paramètres → Paramètres d'économie d'énergie → Définir le temps jusqu'à la mise en mode repos de la PS4**, choisissez **« Ne pas passer en mode repos »**. Vous pouvez éteindre uniquement la TV : la PS4 continue de télécharger.
> - **Si la console passe en mode repos, rien n'est perdu :** réveillez la PS4, activez GoldHEN et ouvrez l'application. Le téléchargement reprend là où il s'était arrêté si le lien est encore valide.

> 🎮 **La PS4 semble figée (le bouton PS et la manette ne répondent plus) ?** Avant de l'éteindre de force, faites ce test rapide pour savoir si le problème vient de la PS4 ou seulement de la manette :
> 1. Branchez la manette en **câble USB** et appuyez sur le bouton PS. Si possible, testez **une autre manette**.
> 2. Sur votre téléphone, essayez de naviguer avec **PS Remote Play** ou **PlayStation App**.
> 3. Si rien ne répond, éteignez la console. Avant de rouvrir l'application, récupérez les logs (`/data/ps4dm/ps4dm.txt` et `daemon.txt`, par FTP) et envoyez-les sur l'[Issue #6](https://github.com/kelvinries/PS4-Download-Manager/issues/6) avec le résultat du test.

## Prérequis

| Quoi | Pourquoi |
|---|---|
| **PS4 avec GoldHEN activé** | L'application est un homebrew. |
| **PayLoader Server de GoldHEN activé** (GoldHEN → *Debug Settings* → *Server Settings*, port **9090**) | L'application utilise ce port pour lancer le daemon automatiquement, sans PC. |
| Téléphone ou PC **sur le même réseau** que la PS4 | Permet de contrôler l'application. |
| **Compte TorBox** (optionnel, payant) | Télécharge à votre place depuis les sites lents ou bloquants, ainsi que les torrents et magnets. |

> ✅ **Testé et fonctionnel avec GoldHEN :**
> - firmware **9.00** (utilisateur) ;
> - PS4 Pro, firmware **13.04** (console de l'auteur) ;
> - PS4 Slim, firmware **14.02** (utilisateur, [Issue #2](../../issues/2)) ;
> - PS4 Pro, firmware **14.04** (utilisateur, [Issue #1](../../issues/1)).
>
> Le 14.xx fonctionne depuis la 0.16.53. Sur d'autres firmwares et modèles, cela n'a pas encore été testé : ça peut fonctionner, mais sans garantie.
> Si vous testez, indiquez le modèle, le firmware et le résultat dans une [Issue](../../issues/new/choose).

## Fonctionnalités

### Téléchargements
- HTTP et HTTPS avec jusqu'à 32 connexions, **pause et reprise** (y compris après redémarrage de la console), file d'attente, limite de vitesse, horaire de démarrage et 1 à 3 téléchargements simultanés.
- **HTTPS léger :** le déchiffrement utilise les instructions AES-NI et PCLMUL du processeur de la PS4, environ 10× plus léger qu'avant. Il reste du CPU pour les jeux et les connexions rapides.
- **32 connexions réparties entre les téléchargements :** avec 1 téléchargement, il les utilise toutes ; avec 2, 16 chacun. Lorsqu'un se termine, les autres récupèrent ses connexions. Le bouton **Connexions** sur la carte change le nombre sans rien perdre. Sur **Wi-Fi faible** (toute PS4 Fat en Wi-Fi est en 2,4 GHz), choisissez **8** dans la liste **Connexions** au-dessus du bouton Télécharger (enregistré sur la PS4) : la vitesse reste similaire et le réseau domestique respire ([tableau dans le Guide](docs/GUIA.md#quantas-conexões-usar)).
- **Test automatique du lien :** collez le lien et, en 1 seconde, la page indique s'il fonctionne (nom et taille), s'il est cassé, si c'est une page web ou la raison donnée par le site. Rien n'est téléchargé.
- **Reprendre sans consommer le lien :** en pause/reprise, l'application essaie d'abord l'URL directe déjà obtenue, sans repasser par la page du site (évite les captchas et les liens à usage unique).
- **Plusieurs liens d'un coup :** collez une liste (un par ligne) et chaque lien devient un téléchargement dans l'ordre.
- **File automatique :** lorsqu'un téléchargement se termine, le suivant démarre. Un téléchargement mis en pause par vos soins reste en pause.
- **Bon nom de fichier**, même quand le lien ne le contient pas (l'application lit ce que renvoie le serveur).
- **SHA-256** optionnel : vérification du fichier à la fin.
- **Stockage interne de la PS4 ou SSD/HDD externe** (`/mnt/usb0`…) : choisissez le dossier et c'est parti. Sur un disque externe, les connexions progressent ensemble sur le fichier, donc même un jeu de 40 Go démarre en quelques secondes.
- **Le plus récent en haut :** la liste et l'historique vont du plus récent au plus ancien.
- **Paramètres instantanés :** limite de vitesse, téléchargements simultanés et horaire s'appliquent aussi aux téléchargements en cours.
- **Notification PS4** à la fin ou en cas d'erreur.

### 🔗 Liens directs et indirects

- **Lien direct :** pointe vers le **fichier lui-même**. Ouvert dans un navigateur, le téléchargement démarre immédiatement sans page intermédiaire. Finit souvent par `.pkg`, `.zip`, `.rar` ou `.7z`. Exemple : le lien fixe de l'application, `https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg`.
- **Lien indirect :** ouvre une **page** avec un bouton, un compte à rebours, des pubs ou un captcha avant le fichier. C'est le cas de **VikingFile, MediaFire, 1fichier, Mega, Google Drive, AkiraBox et FileKeeper**. Sur les sites connus, l'application suit les étapes toute seule. Pour les autres, utilisez **TorBox**, l'**extension navigateur PC** ou collez le **lien final**.
- **Avec captcha** (Mocha, FileDitch et similaires) : l'application ne le contourne pas volontairement. Utilisez TorBox, l'extension ou le lien final.

### Sites de fichiers supportés

| Site | État |
|---|---|
| Lien direct | ✅ testé sur console (jusqu'à ~39 Mo/s depuis la 0.16.34) |
| TorBox (tout site compatible, magnet, `.torrent`) | ✅ testé (34–48 Mo/s depuis la 0.16.40) |
| FileKeeper | ✅ testé (16,6 Mo/s) |
| 1fichier, y compris **avec mot de passe** | ✅ testé (le site limite la vitesse gratuite) |
| MediaFire | ✅ fonctionne ; le site est souvent lent |
| Mega (avec clé dans le lien, `#...`) | prêt, en attente de test sur console |
| Google Drive (y compris l'avertissement antivirus) | prêt, en attente de test sur console |
| Sites **XFileSharing** (« Free Download »/« Premium Download » et compte à rebours) | prêt, en attente de test sur console |
| Dropbox, GitHub, Pixeldrain, Rootz | ✅ |
| Autres pages | l'application cherche un lien de fichier dans la page |

**Mot de passe du fichier sur le site :** si le site le demande (1fichier, XFileSharing), la carte affiche « 🔒 Ce fichier a un mot de passe » et le bouton **Saisir le mot de passe**.

### TorBox
- Enregistrez la clé API (torbox.app → *Settings* → *API key*) dans la carte TorBox.
- Sous le lien apparaît **Utiliser TorBox**. Si TorBox accepte le site, la case est déjà cochée.
- **Basculement automatique** (dans *Options*, activé par défaut) : si un lien ouvre une page ou télécharge à moins de 1 Mo/s avec beaucoup restant, il passe automatiquement sur TorBox si le site est pris en charge.

### Extraire et installer
- Cochez **« À la fin : extraire et installer »**. Un `.pkg` est installé. Une archive est extraite dans un nouveau dossier et les PKG internes sont installés dans l'ordre : jeu, mise à jour, puis DLC.
- **Archives en plusieurs parties** (`.part1.rar`, `.7z.001`, `.z01`…) : l'application attend **toutes** les parties, y compris celles en pause, et extrait une seule fois.
- Formats : **RAR5** (mot de passe, solide, multivolume), **7z** (LZMA/LZMA2, BCJ/BCJ2, delta, AES-256), **zip/zip64** (mot de passe classique), **tar**, **tar.gz**, **tar.xz**, **gz** et **xz**. RAR4 n'est pas encore supporté.
- **Mot de passe demandé à la volée** si l'archive est protégée.
- **Plusieurs PKG d'un coup (jeu + mise à jour + DLC) :** dans l'onglet **Fichiers**, cochez-les tous et appuyez sur **Installer**.
- **PKG sur SSD/HDD externe :** le bouton **Installer** fonctionne aussi directement depuis le disque externe, sans copier sur le interne.

### Envoyer des fichiers depuis un PC ou téléphone
1. Choisissez la destination dans **Enregistrer dans** (stockage interne ou SSD/HDD externe).
2. Ouvrez **Envoyer des fichiers depuis cet appareil**, sélectionnez les fichiers et appuyez sur **Envoyer**.
3. Gardez la page ouverte jusqu'à la fin. Les gros fichiers fonctionnent.

### Autres
- **Gestionnaire de fichiers** : icône du jeu sur les `.pkg`, dossiers, renommer, copier, déplacer, supprimer (définitivement ou corbeille 7 jours), favoris, aussi sur disque externe.
- **Onglet Installer PKG** : détecte les `.pkg` sur la PS4 et les disques externes, affiche icône, nom, version et taille, et permet de **« Renommer selon le nom du jeu »**.
- **Historique des téléchargements**, **extension Chrome/Edge/Brave** (`extension/`), **écran TV** avec code QR, **protection par code à 4 chiffres** et interface traduite en **portugais, anglais, turc et espagnol** (turc par [korayaclan](https://github.com/korayaclan)).

## Limites connues
- **Les captchas ne sont pas contournés** (volontairement).
- La **page n'utilise pas HTTPS** : à utiliser uniquement sur un réseau de confiance.
- Les **dossiers** Mega et AkiraBox ne sont pas encore supportés.
- Le **mot de passe 1fichier via TorBox** n'est pas encore transmis.
- **N'installez pas le pkg de PS4 Download Manager depuis l'application elle-même** (elle le refuse).
- La boîte de réception du daemon (`/data/ps4dm/inbox`) peut être écrite par quiconque a accès au FTP GoldHEN. Désactivez le FTP quand vous ne l'utilisez pas.
- La console renvoie parfois des valeurs d'espace libre erronées (« espace libre inconnu »).

## Mettre à jour l'application
> ⚠️ **Vous utilisez la 0.16.44 ou antérieure ?** Mettez à jour manuellement une seule fois avec [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg).
>
> ⚠️ **Vous venez de la 0.16.53 ou antérieure ? Redémarrez la PS4 avant de mettre à jour.**

**Par la notification (à partir de la 0.16.45) :**
1. Utilisez **Options → Vérifier les mises à jour** (ou suivez la carte affichée sur la TV).
2. Appuyez sur **Télécharger la mise à jour** (SHA-256 vérifié).
3. Appuyez sur **Installer maintenant**. L'application se ferme, remplace l'ancienne version et vous notifie **« PS4DM atualizado »**.

**Manuellement :** copiez le nouveau `.pkg`, **supprimez l'ancienne application** depuis le menu PS4, puis installez le nouveau via **GoldHEN → Debug Settings → Package Installer**.

Vos téléchargements, historique, paramètres et clé TorBox restent conservés dans `/data/ps4dm`.

## Problèmes ? Envoyer un rapport
Dans l'onglet **Log**, appuyez sur **Envoyer un rapport** (0.16.55+) : décrivez le problème en une phrase et envoyez. Les journaux sont automatiquement nettoyés (IP externes, mots de passe, cookies et clés sont supprimés). Vous pouvez aussi copier les logs manuellement (`ps4dm.txt` et `daemon.txt` dans `/data/ps4dm/`).

## Origine et licence
**PS4 Download Manager** — créé par **Kelvin Ries** (2026), [@KelvinRies_](https://x.com/KelvinRies_).
Dérivé de [PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager) de jpemendonca (GPL-3.0). Licence **GPL-3.0** (voir `LICENSE`).

### Contributeurs
- 🇹🇷 **Traduction turque :** [korayaclan](https://github.com/korayaclan) ([@kryaclan](https://x.com/kryaclan) sur X).

Vous souhaitez contribuer à une traduction ? Consultez l'[Issue #10](https://github.com/kelvinries/PS4-Download-Manager/issues/10).
