# SC-VST

[Guide Renoise](docs/guide-renoise.md) · [Guide SCMixer](docs/guide-scmixer.md) · [Fonctions et paramètres de Direct](docs/guide-direct.md)

**SC-VST permet de créer un effet audio dans SuperCollider et de l’utiliser sur une piste de votre logiciel de musique.** Les deux plug-ins VST3 pour Windows x64 partagent le même éditeur. Choisissez l’édition selon le trajet du son.

## SC-DSP · dictionnaire partagé (branche de développement)

Les dix effets de [SC-DSP 1.0.0](https://github.com/timox/SC-DSP/tree/dfbefdbc1cd2872016701985e5111492c05662d3) sont embarqués et utilisables hors connexion. Merci à Fredrik Olofsson pour les six effets GFX (GPL) et à Mads Kjeldgaard pour les quatre adaptations de Sleet (GPLv3). Le [catalogue](https://github.com/timox/SC-DSP/blob/dfbefdbc1cd2872016701985e5111492c05662d3/catalog.json) indique les sources originales et les licences. Les adaptations sont sous GPLv3.

Dans **Presets**, sélectionnez **SC-DSP - Sleet DC**, cliquez sur **Charger** puis sur **Start SC** ou **Évaluer le code** si le moteur tourne déjà. Ouvrez **Fiche DSP** pour consulter les arguments et leurs bornes. La fiche reconnaît la formule d’origine. Après modification du code, elle revient à l’analyse du texte courant. Utilisez **Gérer → Dupliquer** pour enregistrer une copie personnelle. Direct et TimoxVasio SC FX partagent les mêmes effets. La session mémorise le code, les notes et les valeurs des macros.

Les presets intégrés sont générés depuis le catalogue avec `python3 sync.py --vst ../SC-VST` dans SC-DSP. Recompilez les deux éditions après synchronisation.

**Niveau d’écoute** — Commencez à faible volume. Les filtres GFX conservent leurs gains initiaux de +3 ou +6 dB, avec une borne basse de −120 dB au lieu de −∞. Le RQ initial des filtres résonants est de 0,1. Surveillez les crêtes et gardez la fréquence de coupure sous la moitié de la fréquence d’échantillonnage.

### Sans TimoxVasio · ajouter un écho à une piste

Insérez **Timox SC FX Direct** dans Renoise. L’effet reçoit la guitare enregistrée sur la piste et renvoie le son traité à cette même piste.

```mermaid
flowchart LR
    G["Guitare dans Renoise"] --> D["SC FX Direct · écho"]
    D --> R["Sortie de la piste"]
```

### Avec TimoxVasio · traiter le son d’un autre logiciel

Vous voulez appliquer cet écho au son de Firefox, puis enregistrer le résultat dans Ableton Live. Dans **TimoxVasio SC FX**, choisissez Firefox en entrée et Live en sortie. TimoxVasio relie les trois logiciels.

```mermaid
flowchart LR
    F["Firefox"] -->|TimoxVasio| P["SC FX dans Renoise · écho"]
    P -->|TimoxVasio| L["Ableton Live · enregistrement"]
```

[Suivre la prise en main illustrée](docs/quickstart.md)

## [SC-VST 1.2.4](https://github.com/timox/SC-VST/releases/tag/v1.2.4)

Le relais utilise désormais le SDK client TimoxVasio avec l’API 2.0 et le transport audio v10. Les deux éditions sont disponibles en [installateurs et archives ZIP](https://github.com/timox/SC-VST/releases/tag/v1.2.4).

### Versions compatibles

Les deux effets nécessitent **SuperCollider 3.14.1 x64** installé dans `C:\Program Files\SuperCollider-3.14.1`. Les installateurs proposent de l’installer si nécessaire.

| Édition | Routage | Téléchargement Windows x64 |
|---|---|---|
| **Timox SC FX Direct** | Sur la piste de l’hôte. | [Installer Direct](https://github.com/timox/SC-VST/releases/download/v1.2.4/Timox-SC-FX-Direct-1.2.4-Setup-x64.exe) |
| **TimoxVasio SC FX** | Utilisez [TimoxVasio 1.16.4](https://github.com/timox/TimoxVasio/releases/tag/v1.16.4) à la fréquence du projet. Le routage exige au minimum la version 1.3.5 avec l’API 2.0 et le transport v10. | [Installer TimoxVasio SC FX](https://github.com/timox/SC-VST/releases/download/v1.2.4/TimoxVasio-SC-FX-1.2.4-Setup-x64.exe) |

**TimoxVasio** relie les canaux des applications entre eux et à la carte son. L’installateur SC FX 1.2.4 propose la 1.3.5 lorsque le prérequis manque. Pour partir de la version publique actuelle, installez d’abord TimoxVasio 1.16.4.

[**SCMixer 0.2.28**](https://github.com/timox/SCMixer/releases/tag/v0.2.28-windows) est une console facultative pour mixer et traiter plusieurs sources routées par TimoxVasio. Elle requiert TimoxVasio 1.3.5 minimum avec l’API 2.0 et Node.js 22 ou supérieur. Son SuperCollider embarqué ne remplace pas l’installation requise par SC-VST. Renoise et Mixxx sont des applications tierces, non fournies avec ces projets.

## Installation dans Renoise

**Pour Direct**, fermez l’hôte si le VST3 y est chargé, lancez l’installateur et acceptez l’autorisation Windows. Il place le plug-in dans le dossier VST3 commun et ajoute les presets à votre bibliothèque. Les presets existants sont conservés. Si SuperCollider 3.14.1 x64 manque, l’assistant propose de télécharger et de lancer son installeur officiel après vérification du SHA-256. À la prochaine ouverture de Renoise ou Live, actualisez la liste des effets.

**Pour une installation manuelle avec le ZIP**, suivez ces étapes.

1. Décompressez l’archive de l’édition souhaitée. Les deux éditions peuvent coexister.
2. Copiez le **dossier `.vst3` entier** dans `C:\Program Files\Common Files\VST3`. Conservez le sous-dossier `Contents`, qui contient le binaire et les scripts.
3. Relancez l’analyse des plug-ins dans les préférences de Renoise. Cherchez **Timox** dans la liste des effets, insérez le VST3 sur une piste stéréo et ouvrez son éditeur.

## Direct : fonctionnement

![Direct : la piste passe par une fonction SuperCollider calculée dans le plug-in, puis revient sur la piste.](docs/images/schema-usage-direct.png)

L’éditeur fait compiler la fonction par `sclang` (SuperCollider installé), puis un serveur SuperCollider embarqué dans le plug-in traite le son de la piste. Direct n’utilise pas TimoxVasio.

![Patchbay TimoxVasio avec Direct dans Renoise : seul le bloc Renoise.exe apparaît, Out 1/2 vers Mon L/R du pilote SSL.](docs/images/capture-direct-timoxvasio.png)

*Capture : Direct inséré dans Renoise, qui utilise ici le pilote TimoxVasio pour sortir sur une carte SSL. Le patchbay ne montre que Renoise et la carte : aucun bloc pour le plug-in, puisque le traitement SuperCollider a lieu dans Renoise, sur la piste.*

### Premier essai

1. Si vous avez utilisé le ZIP manuel, copiez les fichiers `fx-*.scfx` du dossier **Presets** dans `%LOCALAPPDATA%\TimoxVasio\SC FX\Presets`. Créez le dossier si nécessaire. Pour conserver vos modifications, gardez les fichiers déjà présents.
2. Faites jouer une boucle sur une piste stéréo et ouvrez **Timox SC FX Direct**. Si vous venez d’ajouter des presets, rouvrez la fenêtre de l’effet pour actualiser la liste.
3. Onglet **Presets** : choisissez **Direct - 4-10 ms - Clip du retard** et cliquez sur **Charger**. Onglet **SC** : cliquez sur **Start SC**. Revenez à l’onglet **Principal**. Réglez **Dry/Wet** à 100 % et déplacez **commande**. Le timbre change au milieu de la course et se stabilise aux extrémités.
4. Modifiez la formule sur plusieurs lignes dans **Fonction SuperCollider**, puis cliquez sur **Évaluer le code** pour écouter la modification.

Le ZIP contient 89 presets, dont 37 exemples Direct commentés. Le guide explique comment nommer et automatiser les curseurs, borner une durée ou un diviseur et enregistrer ses propres presets. [Lire le guide utilisateur de Direct](docs/guide-direct.md)

### Onglets de l’éditeur

| Onglet | Contenu |
|---|---|
| **Principal** | Fonction, Fiche DSP, Syntaxe du VST, Évaluer le code, Dry/Wet, curseurs et toile des réglages. Dans TimoxVasio SC FX, les sélecteurs IN et OUT en bas. |
| **Presets** | Liste, **Charger**, **Sauver**. **Gérer…** ouvre le panneau : rechercher, sauver sous un nom, dupliquer, renommer, supprimer (vers la corbeille), ouvrir le dossier. Un double-clic charge le preset. |
| **SC** | Voyant dans le titre : vert quand un graphe SC compilé traite le son de l’instance, orange sinon. État de la compilation, charge, installation de SuperCollider, dernier message. **Start SC**, **Stop**, **Lancer SC au chargement**, **Signal de test 440 Hz**. |
| **TimoxVasio** | TimoxVasio SC FX seulement. Disponibilité de l’API et format du moteur, routes déployées (celles des instances SC FX sont marquées `[SC FX]`), état du client de la piste, **Mesurer la latence**, **Ouvrir TimoxVasio**. |

**Ouvrir le journal** (onglet SC) ouvre `%LOCALAPPDATA%\TimoxVasio\SC FX\logs\scfx.log`. Le plug-in et ses relais y écrivent une ligne par événement : activation et désactivation par l'hôte, commandes Start et Stop, lancement et fin du relais avec leur motif, emplacement réservé, routes appliquées ou redemandées, connexion et déconnexion, changements d'état. Chaque ligne indique l'heure, le PID et les 8 premiers caractères de l'identifiant d'instance.

Le **signal de test** remplace la fonction par une sinusoïde de 440 Hz, compilée par `sclang` et jouée par le serveur embarqué : il vérifie toute la chaîne SC sans toucher au preset. **Start SC** ne relance pas une compilation déjà en cours pour le même code, et l’effet reste en place quand l’hôte suspend puis réactive le plug-in à la même fréquence.

**Fiche DSP** identifie les arguments du code. Son entrée **Déclarer les arguments et leurs bornes** liste les arguments avec leur minimum et leur maximum : on les ajoute, modifie, retire ou réordonne, puis **Régénérer les variables** réécrit `|input, …|` et les lignes `// @range` dans la fonction. Le corps de la fonction et les valeurs par défaut déjà écrites sont conservés. L’unité affichée est déduite du code et n’est pas modifiable.

![SC FX Direct dans Renoise avec le preset Hauteur - Detune v2, les réglages gauche et droite et leur profil.](docs/images/direct-renoise-detune.png)

**Saisie dans Renoise.** Avant de taper du code, cochez **Enable Keyboard** en bas à gauche de la fenêtre du plug-in (la case est décochée sur la capture), puis cliquez dans le champ **Fonction**. Renoise dirige alors les frappes vers l’éditeur. Décochez cette option pour reprendre le jeu au clavier sur la piste. [Manuel Renoise](https://tutorials.renoise.com/wiki/Plugin#Typing_Text_Into_A_Plugin)

Pour installer les exemples depuis les sources, exécutez `python install-examples.py` à la racine du dépôt. Le script ajoute les fichiers manquants. [Parcourir les exemples Direct](examples/direct)

## TimoxVasio SC FX : IN et OUT

![TimoxVasio SC FX : la fonction SuperCollider prend sa source (IN) et envoie son résultat (OUT) soit sur la piste, soit vers un port TimoxVasio.](docs/images/schema-usage-timoxvasio.png)

L’éditeur est celui de Direct, avec un onglet **TimoxVasio** en plus. Les sélecteurs IN et OUT, en bas de l’onglet **Principal**, choisissent d’où vient le son traité (IN) et où va le résultat (OUT). Depuis l’hôte, il utilise ainsi le routage TimoxVasio sans ouvrir l’interface principale de TimoxVasio.

### Cas d’usage

![Cas 1 : IN = Piste, OUT = Piste, comme Direct.](docs/images/schema-cas-1-comme-direct.png)

![Cas 2 : IN = port d’Ableton, OUT = Piste ; le son d’Ableton est traité et arrive sur la piste.](docs/images/schema-cas-2-traiter-un-autre-logiciel.png)

![Patchbay TimoxVasio, cas 2 : la copie WASAPI de firefox.exe est câblée sur RELAI-IN du plug-in, rattaché à Renoise.exe ; RELAI-OUT est inutilisé.](docs/images/capture-cas-2-firefox-in.png)

*Capture du cas 2 : IN = le son joué par Firefox, OUT = Piste. Dans le patchbay, le plug-in apparaît dans la zone de Renoise.exe, sous le nom de son processus (AudioPluginServer64.exe). La copie WASAPI de Firefox arrive sur RELAI-IN. RELAI-OUT reste en pointillés, car le résultat sort sur la piste, puis par Out 1/2 de Renoise vers la carte SSL.*

![Cas 3 : IN = Piste, OUT = port de Reaper ; la piste est traitée et envoyée à Reaper, elle devient muette.](docs/images/schema-cas-3-envoyer-vers-un-autre-logiciel.png)

![Cas 4 : IN = port d’Ableton, OUT = port de Reaper ; la piste Renoise est muette et ne sert qu’au routage.](docs/images/schema-cas-4-piste-de-routage.png)

![Patchbay TimoxVasio, cas 4 : firefox.exe vers RELAI-IN, RELAI-OUT vers In 1/2 d'Ableton Live, dont les sorties vont à la carte SSL.](docs/images/capture-cas-4-firefox-vers-live.png)

*Capture du cas 4 : IN = le son joué par Firefox, OUT = In 1/2 d'Ableton Live. Le son de Firefox passe par la fonction SuperCollider du plug-in, dans Renoise, puis entre dans Live, qui le sort sur la carte SSL. La piste Renoise est muette et ne sert qu'au routage. Cette fois, RELAI-IN et RELAI-OUT sont tous deux câblés. Le traitement s'entend dans Live, et Dry/Wet à 0 rend le son de Firefox non traité.*

Ableton, Reaper et la carte son ne sont que des exemples : IN et OUT proposent tous les ports connus de TimoxVasio.

![Patchbay TimoxVasio : Renoise avec le plug-in (IN = Firefox), et Ableton Live dont Out 1 à 4 sont câblés à la main vers Mon L/R et Line 3/4 de la carte SSL.](docs/images/capture-live-et-renoise.png)

*Capture : le cas 2 précédent est toujours en place (Firefox vers RELAI-IN), et Ableton Live est ouvert en même temps. Les sorties de Live ont été câblées à la main dans le patchbay de TimoxVasio vers la même carte SSL. Les deux logiciels partagent la carte par TimoxVasio, et le plug-in n'intervient pas dans ces routes-là. Ses listes IN et OUT proposent désormais aussi les ports de Live.*

### Mise en œuvre

Les listes IN et OUT n’affichent jamais l’hôte, le relais de l’instance ni les processus qu’il a lancés. Choisissez IN et OUT, puis **Appliquer IN/OUT** : le plug-in demande lui-même les routes au moteur TimoxVasio et les repose après une reconnexion. Le patchbay de TimoxVasio n’est pas nécessaire ; un câble qu’on y trace vers les ports de la piste est toutefois pris en compte. Remettre IN et OUT sur **Piste** retire les routes de l’instance.

Dès que l’effet est actif, la piste apparaît dans TimoxVasio comme un client nommé d’après l’hôte et la piste (« Renoise · Basse »). La ligne sous les sélecteurs, et l’onglet **TimoxVasio**, indiquent l’attente du moteur (« Waiting for TimoxVasio... »), puis le nom publié et l’état de IN et OUT. Le plug-in ne surveille rien en continu : il agit quand l’utilisateur agit. Si TimoxVasio n’est pas lancé ou redémarre, l’état l’indique ; **Appliquer IN/OUT**, l’ouverture d’une liste IN ou OUT, ou **Actualiser** (onglet TimoxVasio) relancent la connexion et reposent les routes.

Le plug-in ne vérifie que l’API de TimoxVasio (`GET /api/v1/state` sur 127.0.0.1:52525) ; la vérification de l’installation revient à l’installeur. Si l’API ne répond pas, ou si le moteur est plus ancien que 1.3.5, l’état affiche une erreur ; la connexion est retentée à la prochaine action (Appliquer IN/OUT, ouverture d’une liste, Actualiser) ou à la réactivation du plug-in. Pendant ce temps, IN et OUT reviennent à la piste et l’effet SuperCollider continue. Tant que SuperCollider n’est pas démarré, la fonction est contournée : IN passe tel quel vers OUT.

![Cas 5 : OUT vers Reaper, IN depuis la sortie de Reaper ; la mesure date le signal de test au retour.](docs/images/schema-cas-5-mesurer-la-latence.png)

**Mesurer la latence** (onglet TimoxVasio) envoie un signal de test de 31 échantillons sur OUT et reconnaît sa signature sur IN, inversion de polarité comprise. Il faut donc que IN et OUT soient des ports et que le son revienne de OUT vers IN (par exemple OUT vers un autre logiciel, et IN depuis sa sortie). Un traitement qui déforme fortement cette signature peut empêcher la mesure, et le signal s’entend au bout de la chaîne. Le résultat est affiché ; la latence annoncée à l’hôte reste celle du moteur SuperCollider, comme pour Direct.

### Installation de TimoxVasio SC FX

L’installeur `installer/timoxvasio-sc-fx.iss` (Inno Setup 6) vérifie SuperCollider 3.14.1 x64 et TimoxVasio 1.3.5 ou plus récent. Pour chaque composant absent ou trop ancien, il propose de télécharger l’installeur officiel (pour TimoxVasio, la release fixée par `TvVersion`), en vérifie la somme SHA-256, puis le lance. On peut décocher un composant pour l’installer plus tard. Construction : `ISCC /DPayload=<dossier du ZIP TimoxVasio SC FX extrait> installer\timoxvasio-sc-fx.iss`.

Les applications ASIO doivent ouvrir leurs canaux TimoxVasio. Les applications Windows en lecture partagée peuvent servir de sources de capture. Les listes proposent aussi les entrées et sorties physiques du pilote actif et les ponts WASAPI ouverts. Une destination déjà occupée signale un conflit. Le morceau conserve les sélections. Après le redémarrage d’une application capturée par son processus Windows, sélectionnez-la à nouveau.

### Latence

Pour **TimoxVasio SC FX**, utilisez **Mesurer la latence** sur la boucle OUT → IN que vous avez configurée.

À 48 kHz, **Direct** annonce 64 échantillons de latence. La mesure par impulsion a retrouvé ces 64 échantillons (1,33 ms) avec des blocs hôte de 256 et 512 échantillons.

Si le moteur TimoxVasio redémarre pendant que Renoise est ouvert et que Renoise signale le pilote inaccessible, réinitialisez le pilote ASIO dans les préférences audio de Renoise.

## Compiler sous Windows x64

Prérequis de compilation : Visual Studio 2022 avec Desktop C++, CMake 3.25+, Git, le SDK VST3 v3.8.0_build_66 avec ses sous-modules et les sources de SuperCollider 3.14.1. Les chemins ci-dessous sont relatifs à la racine du dépôt.

```powershell
git clone --branch v3.8.0_build_66 --recursive https://github.com/steinbergmedia/vst3sdk.git build/vst3sdk
git clone --branch Version-3.14.1 --recursive https://github.com/supercollider/supercollider.git build/supercollider
$sc = (Resolve-Path build/supercollider).Path
$sdk = (Resolve-Path build/vst3sdk).Path
cmake -S $sc -B build/sc -G 'Visual Studio 17 2022' -A x64 -DSYSTEM_PORTAUDIO=OFF -DNO_LIBSNDFILE=ON -DSC_ABLETON_LINK=OFF -DSC_QT=OFF -DSC_IDE=OFF -DSC_HIDAPI=OFF -DENABLE_TESTSUITE=OFF -DFFT_GREEN=ON -DNOVA_SIMD=OFF -DSUPERNOVA=OFF '-DCMAKE_POLICY_VERSION_MINIMUM=3.10'
cmake --build build/sc --config Release --target libscsynth
$scBuild = (Resolve-Path build/sc).Path
cmake -S . -B build/plugins -G 'Visual Studio 17 2022' -A x64 "-DVST3_SDK_ROOT=$sdk" "-DSC_SOURCE_ROOT=$sc" "-DSC_BUILD_ROOT=$scBuild" -DSCFX_BUILD_DIRECT=ON
cmake --build build/plugins --config Release --target TimoxScFx TimoxScFxDirect scfx_editor_test scfx_direct_editor_test scfx_state_test
ctest --test-dir build/plugins -C Release -R '^scfx_' --output-on-failure
```

Copiez les deux dossiers `.vst3` de `build/plugins/VST3/Release` dans `C:\Program Files\Common Files\VST3`. Les scripts sous `Contents/Resources` font partie de chaque bundle.

### Construire une release avec GitHub Actions

Le workflow manuel **Installeurs Windows (manuel)** (`.github/workflows/release.yml`) refait ces étapes sur un runner Windows, puis produit les deux ZIP, les deux installeurs et `SHA256SUMS.txt`. Lancez-le depuis l’onglet **Actions** avec **Run workflow** :

- `version` : nouvelle version de SC-VST (`X.Y.Z`), écrite dans `CMakeLists.txt` et les deux `.iss`. Vide : version actuelle. Refusé si le tag existe déjà.
- `timoxvasio_version` : release de TimoxVasio que l’installeur de TimoxVasio SC FX propose. Vide : dernière release publiée. Le workflow lit le SHA-256 du Setup dans le `SHA256SUMS.txt` de cette release et met à jour `TvVersion`, `TvInstaller`, `TvURL` et `TvSHA256`.
- `draft_release` : crée aussi une release brouillon `v<version>` avec ces fichiers.

Les changements de version sont enregistrés par un commit sur la branche choisie avant la compilation. La même mise à jour se fait en local avec `python scripts/set-versions.py --version 1.2.4 --timoxvasio 1.3.12 --timoxvasio-sha256 <empreinte>`. La version minimale acceptée (`TvMinimum` et `kMinimumEngine` dans `session/EngineCheck.h`) reste un choix de compatibilité, à modifier à la main.

### Client TimoxVasio de chaque instance

Pourquoi un relais : TimoxVasio reconnaît ses clients par processus, alors qu’un plug-in vit dans le processus de l’hôte. Sans processus propre, toutes les pistes se confondraient avec Renoise. Chaque instance de **TimoxVasio SC FX** lance donc un petit processus, `scfx-relay.exe`, qui la représente auprès de TimoxVasio et demande les routes IN et OUT choisies dans l’éditeur. Il ne traite pas le son et ignore ce qui se trouve au bout des câbles. Il ne fait rien de lui-même : il agit à chaque demande du plug-in (sélection, liste des ports, nom de piste), envoie sa demande au moteur sans attendre d’accusé de réception, puis relit l’état une fois pour afficher ce que TimoxVasio a retenu : c’est l’implémentation générique d’un client TimoxVasio, ici utilisée par un plug-in SuperCollider. **Direct** n’en a pas besoin, puisqu’il ne passe pas par TimoxVasio.

![Séquence du relais : lancé par le plug-in, il charge TimoxVasio.dll, utilise une identité PID + instant de démarrage, publie les noms des ports et signale l’état des routes ; l’audio passe directement du plug-in au moteur.](docs/images/schema-relais-client-timoxvasio.png)

<sub>Source : [docs/diagrams/relais-client-timoxvasio.mmd](docs/diagrams/relais-client-timoxvasio.mmd)</sub>

Le relais est livré dans `Contents/Resources/session`. Le plug-in ouvre le canal audio au nom de ce processus, qui garde `TimoxVasio.dll` chargée, utilise une identité PID + instant de démarrage, pose les câbles demandés par l'éditeur (`configuration.apply`), nomme ses ports (`client.routing.publish`) et signale l'état de l'envoi et du retour. L'audio ne passe pas par lui, et il ignore ce qui se trouve au bout des câbles. Le nom publié reprend celui de l'hôte et de la piste, par exemple « Renoise · Basse ». Sans `scfx-relay.exe` dans le bundle, le plug-in revient au relais PowerShell `runtime.ps1`, en mode routage seulement (les câbles du patchbay n’y ouvrent pas l’échange audio).

Sources des schémas dans `docs/diagrams/` : les schémas d’usage sont des SVG exportés en PNG à 2× (les cas d’usage sont générés par `python3 docs/diagrams/usage_cases.py --png`) ; la séquence du relais est générée avec [mermaid-cli](https://github.com/mermaid-js/mermaid-cli) (`mmdc -i docs/diagrams/relais-client-timoxvasio.mmd -o docs/images/schema-relais-client-timoxvasio.png -s 2 -b white`).

`test/relay-diff` compare la logique de routage du relais aux scripts PowerShell sur un même état TimoxVasio (PowerShell 7 requis).

Le transport de la version externe provient de [TimoxVasio](https://github.com/timox/TimoxVasio). Le relais embarque [cpp-httplib](https://github.com/yhirose/cpp-httplib) et [nlohmann/json](https://github.com/nlohmann/json), sous licence MIT (`third_party/`). Licence du projet : GPLv3. La compilation Direct ci-dessus désactive le chargement de fichiers son via libsndfile.

### Interface language / Langue de l’interface

Both VST editions open in English by default. Choose **English** or **Français**
in the top-right menu. The choice is saved for your Windows user and shared by
both editions; other open instances pick it up when their editor is reopened.
Code, preset names, listening notes and SuperCollider documentation are kept as authored.

Les deux éditions démarrent en anglais. Le menu **English / Français**, en haut
à droite, mémorise le choix pour votre compte Windows. Le code, les noms de
presets, les notes et les pages SuperCollider conservent leur texte d’origine.

## Dépendance client TimoxVasio

Le relais publie les noms une fois par modification. Avec un moteur qui annonce `routingPublishNoReply`, il omet l’identifiant de commande. Il contrôle ensuite dans l’état HTTP l’identifiant du client, le PID, la date de création et la révision. Cette confirmation des noms ne dépend ni de l’ouverture des buffers ni de l’activité audio.

Le transport audio vient du [SDK client TimoxVasio 1.3.0](https://github.com/timox/TimoxVasio/tree/main/sdk/client), épinglé à un commit dans `CMakeLists.txt` et lié via `TimoxVasio::Client`. Le relais reste ici : il gère les sessions, les choix IN/OUT et les noms de pistes du VST. Aucune copie du transport n’est maintenue dans SC-VST.

Pour compiler sans téléchargement avec le dépôt voisin, ajouter `-DFETCHCONTENT_SOURCE_DIR_TIMOXVASIO=C:/Users/timo/Documents/GitHub/TimoxVasio` à la configuration CMake (adapter le chemin). Le SDK exige Windows, C++17 et un moteur compatible API 2.0 / transport v10.

Le workflow **Installeurs Windows (manuel)** récupère cette même révision du SDK avant les compilations longues. Pousser d’abord le commit SDK dans TimoxVasio, puis les changements SC-VST. La release TimoxVasio proposée par l’installeur doit être publiée et au moins en version 1.3.5 ; le workflow lit son `SHA256SUMS.txt`. Les ZIP et Setup sont disponibles dans les artefacts du run, et dans une release brouillon si cette option est cochée.
