# Installer et utiliser SC-VST

Cette page rassemble l’installation, l’éditeur, les entrées et sorties, et la latence. Pour savoir à quoi sert SC-VST, voir le [README](../README.md).

## Installation dans Renoise

**Pour Direct**, fermez l’hôte si le VST3 y est chargé, lancez l’installateur et acceptez l’autorisation Windows. Il place le plug-in dans le dossier VST3 commun et ajoute les presets à votre bibliothèque. Les presets existants sont conservés. Si SuperCollider 3.14.1 x64 manque, l’assistant propose de télécharger et de lancer son installeur officiel après vérification du SHA-256. À la prochaine ouverture de Renoise ou Live, actualisez la liste des effets.

**Pour une installation manuelle avec le ZIP**, suivez ces étapes.

1. Décompressez l’archive de l’édition souhaitée. Les deux éditions peuvent coexister.
2. Copiez le **dossier `.vst3` entier** dans `C:\Program Files\Common Files\VST3`. Conservez le sous-dossier `Contents`, qui contient le binaire et les scripts.
3. Relancez l’analyse des plug-ins dans les préférences de Renoise. Cherchez **Timox** dans la liste des effets, insérez le VST3 sur une piste stéréo et ouvrez son éditeur.

## Direct : fonctionnement

![Direct : la piste passe par une fonction SuperCollider calculée dans le plug-in, puis revient sur la piste.](images/schema-usage-direct.png)

L’éditeur fait compiler la fonction par `sclang` (SuperCollider installé), puis un serveur SuperCollider embarqué dans le plug-in traite le son de la piste. Direct n’utilise pas TimoxVasio.

![Patchbay TimoxVasio avec Direct dans Renoise : seul le bloc Renoise.exe apparaît, Out 1/2 vers Mon L/R du pilote SSL.](images/capture-direct-timoxvasio.png)

*Capture : Direct inséré dans Renoise, qui utilise ici le pilote TimoxVasio pour sortir sur une carte SSL. Le patchbay ne montre que Renoise et la carte : aucun bloc pour le plug-in, puisque le traitement SuperCollider a lieu dans Renoise, sur la piste.*

### Premier essai

1. Si vous avez utilisé le ZIP manuel, copiez les fichiers `fx-*.scfx` du dossier **Presets** dans `%LOCALAPPDATA%\TimoxVasio\SC FX\Presets`. Créez le dossier si nécessaire. Pour conserver vos modifications, gardez les fichiers déjà présents.
2. Faites jouer une boucle sur une piste stéréo et ouvrez **Timox SC FX Direct**. Si vous venez d’ajouter des presets, rouvrez la fenêtre de l’effet pour actualiser la liste.
3. Onglet **Presets** : choisissez **Direct - 4-10 ms - Clip du retard** et cliquez sur **Charger**. Onglet **SC** : cliquez sur **Start SC**. Revenez à l’onglet **Principal**. Réglez **Dry/Wet** à 100 % et déplacez **commande**. Le timbre change au milieu de la course et se stabilise aux extrémités.
4. Modifiez la formule sur plusieurs lignes dans **Fonction SuperCollider**, puis cliquez sur **Évaluer le code** pour écouter la modification.

Le ZIP contient 89 presets, dont 37 exemples Direct commentés. Le guide explique comment nommer et automatiser les curseurs, borner une durée ou un diviseur et enregistrer ses propres presets. [Lire le guide utilisateur de Direct](guide-direct.md)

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

![SC FX Direct dans Renoise avec le preset Hauteur - Detune v2, les réglages gauche et droite et leur profil.](images/direct-renoise-detune.png)

**Saisie dans Renoise.** Avant de taper du code, cochez **Enable Keyboard** en bas à gauche de la fenêtre du plug-in (la case est décochée sur la capture), puis cliquez dans le champ **Fonction**. Renoise dirige alors les frappes vers l’éditeur. Décochez cette option pour reprendre le jeu au clavier sur la piste. [Manuel Renoise](https://tutorials.renoise.com/wiki/Plugin#Typing_Text_Into_A_Plugin)

Pour installer les exemples depuis les sources, exécutez `python install-examples.py` à la racine du dépôt. Le script ajoute les fichiers manquants. [Parcourir les exemples Direct](../examples/direct)

## TimoxVasio SC FX : IN et OUT

![TimoxVasio SC FX : la fonction SuperCollider prend sa source (IN) et envoie son résultat (OUT) soit sur la piste, soit vers un port TimoxVasio.](images/schema-usage-timoxvasio.png)

L’éditeur est celui de Direct, avec un onglet **TimoxVasio** en plus. Les sélecteurs IN et OUT, en bas de l’onglet **Principal**, choisissent d’où vient le son traité (IN) et où va le résultat (OUT). Depuis l’hôte, il utilise ainsi le routage TimoxVasio sans ouvrir l’interface principale de TimoxVasio.

### Cas d’usage

![Cas 1 : IN = Piste, OUT = Piste, comme Direct.](images/schema-cas-1-comme-direct.png)

![Cas 2 : IN = port d’Ableton, OUT = Piste ; le son d’Ableton est traité et arrive sur la piste.](images/schema-cas-2-traiter-un-autre-logiciel.png)

![Patchbay TimoxVasio, cas 2 : la copie WASAPI de firefox.exe est câblée sur RELAI-IN du plug-in, rattaché à Renoise.exe ; RELAI-OUT est inutilisé.](images/capture-cas-2-firefox-in.png)

*Capture du cas 2 : IN = le son joué par Firefox, OUT = Piste. Dans le patchbay, le plug-in apparaît dans la zone de Renoise.exe, sous le nom de son processus (AudioPluginServer64.exe). La copie WASAPI de Firefox arrive sur RELAI-IN. RELAI-OUT reste en pointillés, car le résultat sort sur la piste, puis par Out 1/2 de Renoise vers la carte SSL.*

![Cas 3 : IN = Piste, OUT = port de Reaper ; la piste est traitée et envoyée à Reaper, elle devient muette.](images/schema-cas-3-envoyer-vers-un-autre-logiciel.png)

![Cas 4 : IN = port d’Ableton, OUT = port de Reaper ; la piste Renoise est muette et ne sert qu’au routage.](images/schema-cas-4-piste-de-routage.png)

![Patchbay TimoxVasio, cas 4 : firefox.exe vers RELAI-IN, RELAI-OUT vers In 1/2 d'Ableton Live, dont les sorties vont à la carte SSL.](images/capture-cas-4-firefox-vers-live.png)

*Capture du cas 4 : IN = le son joué par Firefox, OUT = In 1/2 d'Ableton Live. Le son de Firefox passe par la fonction SuperCollider du plug-in, dans Renoise, puis entre dans Live, qui le sort sur la carte SSL. La piste Renoise est muette et ne sert qu'au routage. Cette fois, RELAI-IN et RELAI-OUT sont tous deux câblés. Le traitement s'entend dans Live, et Dry/Wet à 0 rend le son de Firefox non traité.*

Ableton, Reaper et la carte son ne sont que des exemples : IN et OUT proposent tous les ports connus de TimoxVasio.

![Patchbay TimoxVasio : Renoise avec le plug-in (IN = Firefox), et Ableton Live dont Out 1 à 4 sont câblés à la main vers Mon L/R et Line 3/4 de la carte SSL.](images/capture-live-et-renoise.png)

*Capture : le cas 2 précédent est toujours en place (Firefox vers RELAI-IN), et Ableton Live est ouvert en même temps. Les sorties de Live ont été câblées à la main dans le patchbay de TimoxVasio vers la même carte SSL. Les deux logiciels partagent la carte par TimoxVasio, et le plug-in n'intervient pas dans ces routes-là. Ses listes IN et OUT proposent désormais aussi les ports de Live.*

### Mise en œuvre

Les listes IN et OUT n’affichent jamais l’hôte, le relais de l’instance ni les processus qu’il a lancés. Choisissez IN et OUT, puis **Appliquer IN/OUT** : le plug-in demande lui-même les routes au moteur TimoxVasio et les repose après une reconnexion. Le patchbay de TimoxVasio n’est pas nécessaire ; un câble qu’on y trace vers les ports de la piste est toutefois pris en compte. Remettre IN et OUT sur **Piste** retire les routes de l’instance.

Dès que l’effet est actif, la piste apparaît dans TimoxVasio comme un client nommé d’après l’hôte et la piste (« Renoise · Basse »). La ligne sous les sélecteurs, et l’onglet **TimoxVasio**, indiquent l’attente du moteur (« Waiting for TimoxVasio... »), puis le nom publié et l’état de IN et OUT. Le plug-in ne surveille rien en continu : il agit quand l’utilisateur agit. Si TimoxVasio n’est pas lancé ou redémarre, l’état l’indique ; **Appliquer IN/OUT**, l’ouverture d’une liste IN ou OUT, ou **Actualiser** (onglet TimoxVasio) relancent la connexion et reposent les routes.

Le plug-in ne vérifie que l’API de TimoxVasio (`GET /api/v1/state` sur 127.0.0.1:52525) ; la vérification de l’installation revient à l’installeur. Si l’API ne répond pas, ou si le moteur est plus ancien que 1.3.5, l’état affiche une erreur ; la connexion est retentée à la prochaine action (Appliquer IN/OUT, ouverture d’une liste, Actualiser) ou à la réactivation du plug-in. Pendant ce temps, IN et OUT reviennent à la piste et l’effet SuperCollider continue. Tant que SuperCollider n’est pas démarré, la fonction est contournée : IN passe tel quel vers OUT.

![Cas 5 : OUT vers Reaper, IN depuis la sortie de Reaper ; la mesure date le signal de test au retour.](images/schema-cas-5-mesurer-la-latence.png)

**Mesurer la latence** (onglet TimoxVasio) envoie un signal de test de 31 échantillons sur OUT et reconnaît sa signature sur IN, inversion de polarité comprise. Il faut donc que IN et OUT soient des ports et que le son revienne de OUT vers IN (par exemple OUT vers un autre logiciel, et IN depuis sa sortie). Un traitement qui déforme fortement cette signature peut empêcher la mesure, et le signal s’entend au bout de la chaîne. Le résultat est affiché ; la latence annoncée à l’hôte reste celle du moteur SuperCollider, comme pour Direct.

### Installation de TimoxVasio SC FX

L’installeur `installer/timoxvasio-sc-fx.iss` (Inno Setup 6) vérifie SuperCollider 3.14.1 x64 et TimoxVasio 1.3.5 ou plus récent. Pour chaque composant absent ou trop ancien, il propose de télécharger l’installeur officiel (pour TimoxVasio, la release fixée par `TvVersion`), en vérifie la somme SHA-256, puis le lance. On peut décocher un composant pour l’installer plus tard. Construction : `ISCC /DPayload=<dossier du ZIP TimoxVasio SC FX extrait> installer\timoxvasio-sc-fx.iss`.

Les applications ASIO doivent ouvrir leurs canaux TimoxVasio. Les applications Windows en lecture partagée peuvent servir de sources de capture. Les listes proposent aussi les entrées et sorties physiques du pilote actif et les ponts WASAPI ouverts. Une destination déjà occupée signale un conflit. Le morceau conserve les sélections. Après le redémarrage d’une application capturée par son processus Windows, sélectionnez-la à nouveau.

### Latence

Pour **TimoxVasio SC FX**, utilisez **Mesurer la latence** sur la boucle OUT → IN que vous avez configurée.

À 48 kHz, **Direct** annonce 64 échantillons de latence. La mesure par impulsion a retrouvé ces 64 échantillons (1,33 ms) avec des blocs hôte de 256 et 512 échantillons.

Si le moteur TimoxVasio redémarre pendant que Renoise est ouvert et que Renoise signale le pilote inaccessible, réinitialisez le pilote ASIO dans les préférences audio de Renoise.

## Presets SC-DSP

Dans **Presets**, sélectionnez **SC-DSP - Sleet DC**, cliquez sur **Charger** puis sur **Start SC** ou **Évaluer le code** si le moteur tourne déjà. Ouvrez **Fiche DSP** pour consulter les arguments et leurs bornes. La fiche reconnaît la formule d’origine. Après modification du code, elle revient à l’analyse du texte courant. Utilisez **Gérer → Dupliquer** pour enregistrer une copie personnelle. Direct et TimoxVasio SC FX partagent les mêmes effets. La session mémorise le code, les notes et les valeurs des macros.

Les presets intégrés sont générés depuis le catalogue avec `python3 sync.py --vst ../SC-VST` dans SC-DSP. Recompilez les deux éditions après synchronisation.

**Niveau d’écoute** — Commencez à faible volume. Les filtres GFX conservent leurs gains initiaux de +3 ou +6 dB, avec une borne basse de −120 dB au lieu de −∞. Le RQ initial des filtres résonants est de 0,1. Surveillez les crêtes et gardez la fréquence de coupure sous la moitié de la fréquence d’échantillonnage.

## Interface language / Langue de l’interface

Both VST editions open in English by default. Choose **English** or **Français**
in the top-right menu. The choice is saved for your Windows user and shared by
both editions; other open instances pick it up when their editor is reopened.
Code, preset names, listening notes and SuperCollider documentation are kept as authored.

Les deux éditions démarrent en anglais. Le menu **English / Français**, en haut
à droite, mémorise le choix pour votre compte Windows. Le code, les noms de
presets, les notes et les pages SuperCollider conservent leur texte d’origine.
