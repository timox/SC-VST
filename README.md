# SC-VST

Deux effets stéréo VST3 pour Windows x64. Ils diffèrent par l’endroit où le son est traité : **Direct** calcule une fonction SuperCollider dans le plug-in ; **TimoxVasio SC FX** ne calcule rien et relie la piste à [TimoxVasio](https://github.com/timox/TimoxVasio), qui la câble vers un autre logiciel.

| Usage | Plug-in |
|---|---|
| Écrire et régler un effet SuperCollider sur la piste | **Direct** |
| Faire traiter la piste par un autre logiciel (SuperCollider externe, Ableton, Reaper…) et récupérer le résultat | **TimoxVasio SC FX** |
| Envoyer la piste vers un autre logiciel, ou écouter une autre application sur la piste | **TimoxVasio SC FX** |
| Mesurer la latence d’un aller-retour par TimoxVasio | **TimoxVasio SC FX** |

| Édition | Prérequis | Téléchargement |
|---|---|---|
| **Timox SC FX Direct** | SuperCollider 3.14.1 x64 installé dans `C:\Program Files\SuperCollider-3.14.1` | [Installateur Windows x64 (.exe)](https://github.com/timox/SC-VST/releases/download/direct-v1.1.4/Timox-SC-FX-Direct-1.1.4-Setup-x64.exe) · [ZIP manuel](https://github.com/timox/SC-VST/raw/refs/heads/main/dist/windows-x64/Timox%20SC%20FX%20Direct.zip) |
| **TimoxVasio SC FX** | Moteur TimoxVasio 1.3.2 actif, à la fréquence du projet. | [Télécharger TimoxVasio SC FX (.zip)](https://github.com/timox/SC-VST/raw/refs/heads/main/dist/windows-x64/TimoxVasio%20SC%20FX.zip) |

## Installation dans Renoise

**Pour Direct**, fermez l’hôte si le VST3 y est chargé, lancez l’installateur et acceptez l’autorisation Windows. Il place le plug-in dans le dossier VST3 commun et ajoute les presets à votre bibliothèque. Les presets existants sont conservés. Si SuperCollider 3.14.1 x64 manque, l’assistant propose de télécharger et de lancer son installeur officiel après vérification du SHA-256. À la prochaine ouverture de Renoise ou Live, actualisez la liste des effets.

**Pour une installation manuelle avec le ZIP**, suivez ces étapes.

1. Décompressez l’archive de l’édition souhaitée. Les deux éditions peuvent coexister.
2. Copiez le **dossier `.vst3` entier** dans `C:\Program Files\Common Files\VST3`. Conservez le sous-dossier `Contents`, qui contient le binaire et les scripts.
3. Relancez l’analyse des plug-ins dans les préférences de Renoise. Cherchez **Timox** dans la liste des effets, insérez le VST3 sur une piste stéréo et ouvrez son éditeur.

## Direct : fonctionnement

![Direct : la piste passe par une fonction SuperCollider calculée dans le plug-in, puis revient sur la piste.](docs/images/schema-usage-direct.png)

L’éditeur fait compiler la fonction par `sclang` (SuperCollider installé), puis un serveur SuperCollider embarqué dans le plug-in traite le son de la piste. Direct n’utilise pas TimoxVasio.

### Premier essai

1. Si vous avez utilisé le ZIP manuel, copiez les fichiers `fx-*.scfx` du dossier **Presets** dans `%LOCALAPPDATA%\TimoxVasio\SC FX\Presets`. Créez le dossier si nécessaire. Pour conserver vos modifications, gardez les fichiers déjà présents.
2. Faites jouer une boucle sur une piste stéréo et ouvrez **Timox SC FX Direct**. Si vous venez d’ajouter des presets, rouvrez la fenêtre de l’effet pour actualiser la liste.
3. Dans **Preset**, choisissez **Direct - 4-10 ms - Clip du retard**, cliquez sur **Charger**, puis sur **Start SC**. Réglez **Dry/Wet** à 100 % et déplacez **commande**. Le timbre change au milieu de la course et se stabilise aux extrémités.
4. Modifiez la formule sur plusieurs lignes dans **Fonction SuperCollider**, puis cliquez sur **Évaluer le code** pour écouter la modification.

Le ZIP contient 89 presets, dont 37 exemples Direct commentés. Le guide explique comment nommer et automatiser les curseurs, borner une durée ou un diviseur et enregistrer ses propres presets. [Lire le guide utilisateur de Direct](docs/guide-direct.md)

L’éditeur sombre affiche la toile des réglages, la charge CPU du FX et son nombre d’UGens. **Fiche DSP** identifie les arguments du code et **Aide** ouvre le mémo intégré.

![SC FX Direct dans Renoise avec le preset Hauteur - Detune v2, les réglages gauche et droite et leur profil.](docs/images/direct-renoise-detune.png)

**Saisie dans Renoise.** Avant de taper du code, cochez **Enable Keyboard** en bas à gauche de la fenêtre du plug-in (la case est décochée sur la capture), puis cliquez dans le champ **Fonction**. Renoise dirige alors les frappes vers l’éditeur. Décochez cette option pour reprendre le jeu au clavier sur la piste. [Manuel Renoise](https://tutorials.renoise.com/wiki/Plugin#Typing_Text_Into_A_Plugin)

Pour installer les exemples depuis les sources, exécutez `python install-examples.py` à la racine du dépôt. Le script ajoute les fichiers manquants. [Parcourir les exemples Direct](examples/direct)

## La piste comme client TimoxVasio

![TimoxVasio SC FX : la piste est envoyée par TimoxVasio vers un autre logiciel, puis revient par le même chemin.](docs/images/schema-usage-timoxvasio.png)

Dès que l’effet est actif, la piste apparaît dans TimoxVasio comme un client à part, nommé d’après l’hôte et la piste (« Renoise · Basse »), avec un envoi (sorties 1/2) et un retour (entrées 1/2). Le traitement se trouve ailleurs : SuperCollider, une piste d’Ableton ou de Reaper, un autre logiciel ou une sortie physique, câblés dans le patchbay de TimoxVasio.

Les sélecteurs **IN** et **OUT** de l’éditeur sont un raccourci pour poser ces câbles sans quitter l’hôte : choisissez-les, puis **Appliquer les ports**. **Retirer les câbles** enlève ceux de l’instance ; le client reste visible.

| Trajet | IN (retour dans la piste) | OUT (envoi de la piste) |
|---|---|---|
| Insert externe (traitement par un autre logiciel) | Sortie de l’autre logiciel | Entrée de l’autre logiciel |
| Écouter une application sur la piste | Sortie de l’application | Aucun envoi |
| Envoyer la piste vers un autre logiciel | Aucun retour | Entrée de l’autre logiciel |

Un câble tracé dans le patchbay compte autant qu’un câble posé depuis l’éditeur : dès qu’une route active touche l’envoi ou le retour du client, l’effet ouvre l’échange audio correspondant. **Dry/Wet** mélange le son de la piste et le retour. Sans retour câblé, la piste garde son son. La ligne d’état indique le nom publié et l’état de l’envoi et du retour.

**Mesurer la latence** envoie un signal de test de 31 échantillons et reconnaît sa signature au retour. Un traitement qui déforme fortement cette signature peut empêcher la mesure. L’envoi et le retour doivent être câblés, et l’impulsion s’entend au bout de la chaîne ; pendant la mesure, la piste reste sèche. La latence trouvée est annoncée à l’hôte, qui recale la piste, et elle est enregistrée avec le projet. Une nouvelle mesure la remplace. Cette mesure concerne seulement **TimoxVasio SC FX** : **Direct** n’utilise pas TimoxVasio et annonce sa latence fixe.

Les applications ASIO doivent ouvrir leurs canaux TimoxVasio. Les applications Windows en lecture partagée peuvent servir de sources de capture. Les listes proposent aussi les entrées et sorties physiques du pilote actif et les ponts WASAPI ouverts. Une destination déjà occupée signale un conflit. Le morceau conserve les sélections. Après le redémarrage d’une application capturée par son processus Windows, sélectionnez-la à nouveau.

### Latence et limites observées

À 48 kHz, **Direct** annonce 64 échantillons de latence. La mesure par impulsion a retrouvé ces 64 échantillons (1,33 ms) avec des blocs hôte de 256 et 512 échantillons.

Avec le moteur TimoxVasio 1.3.2 et des blocs de 512 échantillons, les retours effectivement traités par **scsynth externe** ont pris 1 536 échantillons (32 ms). Pendant les essais, le relais a perdu par intermittence son identifiant de routage. Les câbles peuvent alors disparaître du graphe actif et l’effet passer en bypass. Cette mesure porte sur l’aller-retour SuperCollider externe, avec l’ancien relais PowerShell ; le relais natif garde `TimoxVasio.dll` chargée pour éviter cette perte. La latence du routage simple entre deux applications reste à mesurer.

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

### Client TimoxVasio de chaque instance

Pourquoi un relais : TimoxVasio reconnaît ses clients par processus, alors qu’un plug-in vit dans le processus de l’hôte. Sans processus propre, toutes les pistes se confondraient avec Renoise. Chaque instance de **TimoxVasio SC FX** lance donc un petit processus, `scfx-relay.exe`, qui la représente auprès de TimoxVasio. Il ne traite pas le son et ignore ce qui se trouve au bout des câbles ; d’où le terme de client agnostique. **Direct** n’en a pas besoin, puisqu’il ne passe pas par TimoxVasio.

![Séquence du relais : lancé par le plug-in, il charge TimoxVasio.dll, réserve un slot, publie les noms des ports et signale l’état des routes ; l’audio passe directement du plug-in au moteur.](docs/images/schema-relais-client-timoxvasio.png)

<sub>Source : [docs/diagrams/relais-client-timoxvasio.mmd](docs/diagrams/relais-client-timoxvasio.mmd)</sub>

Le relais est livré dans `Contents/Resources/session`. Le plug-in ouvre le canal audio au nom de ce processus, qui garde `TimoxVasio.dll` chargée, réserve un slot, pose les câbles demandés par l'éditeur (`configuration.apply`), nomme ses ports (`client.routing.publish`) et signale l'état de l'envoi et du retour. L'audio ne passe pas par lui, et il ignore ce qui se trouve au bout des câbles. Le nom publié reprend celui de l'hôte et de la piste, par exemple « Renoise · Basse ». Sans `scfx-relay.exe` dans le bundle, le plug-in revient au relais PowerShell `runtime.ps1`, en mode routage seulement (les câbles du patchbay n’y ouvrent pas l’échange audio).

Sources des schémas dans `docs/diagrams/` : les deux schémas d’usage sont des SVG exportés en PNG à 2× ; la séquence du relais est générée avec [mermaid-cli](https://github.com/mermaid-js/mermaid-cli) (`mmdc -i docs/diagrams/relais-client-timoxvasio.mmd -o docs/images/schema-relais-client-timoxvasio.png -s 2 -b white`).

`test/relay-diff` compare la logique de routage du relais aux scripts PowerShell sur un même état TimoxVasio (PowerShell 7 requis).

Le transport de la version externe provient de [TimoxVasio](https://github.com/timox/TimoxVasio). Le relais embarque [cpp-httplib](https://github.com/yhirose/cpp-httplib) et [nlohmann/json](https://github.com/nlohmann/json), sous licence MIT (`third_party/`). Licence du projet : GPLv3. La compilation Direct ci-dessus désactive le chargement de fichiers son via libsndfile.
