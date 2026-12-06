# SC-VST

Deux effets stéréo VST3 pour Windows x64. Dans Renoise, utilisez **Direct** pour écrire un effet SuperCollider sur une piste, ou **TimoxVasio SC FX** pour recevoir le son d’une autre application et envoyer celui de la piste vers une autre destination.

| Édition | Prérequis | Téléchargement |
|---|---|---|
| **Timox SC FX Direct** | SuperCollider 3.14.1 x64 installé dans `C:\Program Files\SuperCollider-3.14.1` | [Installateur Windows x64 (.exe)](https://github.com/timox/SC-VST/releases/download/direct-v1.1.4/Timox-SC-FX-Direct-1.1.4-Setup-x64.exe) · [ZIP manuel](https://github.com/timox/SC-VST/raw/refs/heads/main/dist/windows-x64/Timox%20SC%20FX%20Direct.zip) |
| **TimoxVasio SC FX** | Moteur TimoxVasio 1.3.2 actif, à la fréquence du projet. SuperCollider est requis uniquement pour **Avec SuperCollider**. | [Télécharger TimoxVasio SC FX (.zip)](https://github.com/timox/SC-VST/raw/refs/heads/main/dist/windows-x64/TimoxVasio%20SC%20FX.zip) |

## Installation dans Renoise

**Pour Direct**, fermez l’hôte si le VST3 y est chargé, lancez l’installateur et acceptez l’autorisation Windows. Il place le plug-in dans le dossier VST3 commun et ajoute les presets à votre bibliothèque. Les presets existants sont conservés. Si SuperCollider 3.14.1 x64 manque, l’assistant propose de télécharger et de lancer son installeur officiel après vérification du SHA-256. À la prochaine ouverture de Renoise ou Live, actualisez la liste des effets.

**Pour une installation manuelle avec le ZIP**, suivez ces étapes.

1. Décompressez l’archive de l’édition souhaitée. Les deux éditions peuvent coexister.
2. Copiez le **dossier `.vst3` entier** dans `C:\Program Files\Common Files\VST3`. Conservez le sous-dossier `Contents`, qui contient le binaire et les scripts.
3. Relancez l’analyse des plug-ins dans les préférences de Renoise. Cherchez **Timox** dans la liste des effets, insérez le VST3 sur une piste stéréo et ouvrez son éditeur.

## Essayer Direct en une minute

1. Si vous avez utilisé le ZIP manuel, copiez les fichiers `fx-*.scfx` du dossier **Presets** dans `%LOCALAPPDATA%\TimoxVasio\SC FX\Presets`. Créez le dossier si nécessaire. Pour conserver vos modifications, gardez les fichiers déjà présents.
2. Faites jouer une boucle sur une piste stéréo et ouvrez **Timox SC FX Direct**. Si vous venez d’ajouter des presets, rouvrez la fenêtre de l’effet pour actualiser la liste.
3. Dans **Preset**, choisissez **Direct - 4-10 ms - Clip du retard**, cliquez sur **Charger**, puis sur **Start SC**. Réglez **Dry/Wet** à 100 % et déplacez **commande**. Le timbre change au milieu de la course et se stabilise aux extrémités.
4. Modifiez la formule sur plusieurs lignes dans **Fonction SuperCollider**, puis cliquez sur **Évaluer le code** pour écouter la modification.

Le ZIP contient 89 presets, dont 37 exemples Direct commentés. Le guide explique comment nommer et automatiser les curseurs, borner une durée ou un diviseur et enregistrer ses propres presets. [Lire le guide utilisateur de Direct](docs/guide-direct.md)

L’éditeur sombre affiche la toile des réglages, la charge CPU du FX et son nombre d’UGens. **Fiche DSP** identifie les arguments du code et **Aide** ouvre le mémo intégré.

![SC FX Direct dans Renoise avec le preset Hauteur - Detune v2, les réglages gauche et droite et leur profil.](docs/images/direct-renoise-detune.png)

**Saisie dans Renoise.** Avant de taper du code, cochez **Enable Keyboard** en bas à gauche de la fenêtre du plug-in (la case est décochée sur la capture), puis cliquez dans le champ **Fonction**. Renoise dirige alors les frappes vers l’éditeur. Décochez cette option pour reprendre le jeu au clavier sur la piste. [Manuel Renoise](https://tutorials.renoise.com/wiki/Plugin#Typing_Text_Into_A_Plugin)

Pour installer les exemples depuis les sources, exécutez `python install-examples.py` à la racine du dépôt. Le script ajoute les fichiers manquants. [Parcourir les exemples Direct](examples/direct)

## Routage depuis TimoxVasio SC FX

Cliquez sur **Sans traitement** pour ouvrir les ports de l’API TimoxVasio. Choisissez **IN** et **OUT**, puis **Appliquer les ports**. **Avec SuperCollider** insère la formule entre ces deux ports. **Sans traitement** rétablit le trajet direct. **Stop** retire les câbles de cette instance.

| Trajet | IN | OUT |
|---|---|---|
| Écouter une application sur la piste | Sortie de l’application | Sortie de la piste |
| Envoyer la piste vers un autre logiciel | Entrée de la piste | Entrée de l’autre logiciel |
| Relier deux applications | Sortie de la première | Entrée de la seconde |

La ligne d’état confirme la présence des câbles dans le graphe actif de l’API. Avec deux ports externes, le flux circule entre les applications et la piste hôte conserve son propre son. Les anciens projets gardent leur routage aller-retour jusqu’au choix d’un mode dans l’éditeur.

![Éditeur de TimoxVasio SC FX avec les sélecteurs IN et OUT de part et d’autre du traitement facultatif.](docs/images/external.png)

Les applications ASIO doivent ouvrir leurs canaux TimoxVasio. Les applications Windows en lecture partagée peuvent servir de sources de capture. Les listes proposent aussi les entrées et sorties physiques du pilote actif et les ponts WASAPI ouverts. Une destination déjà occupée signale un conflit. Le morceau conserve les sélections. Après le redémarrage d’une application capturée par son processus Windows, sélectionnez-la à nouveau.

### Latence et limites observées

À 48 kHz, **Direct** annonce 64 échantillons de latence. La mesure par impulsion a retrouvé ces 64 échantillons (1,33 ms) avec des blocs hôte de 256 et 512 échantillons.

Avec le moteur TimoxVasio 1.3.2 et des blocs de 512 échantillons, les retours effectivement traités par **scsynth externe** ont pris 1 536 échantillons (32 ms). Pendant les essais, le relais a perdu par intermittence son identifiant de routage. Les câbles peuvent alors disparaître du graphe actif et l’effet passer en bypass. Cette mesure porte sur l’aller-retour SuperCollider externe. La latence du routage simple entre deux applications reste à mesurer.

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

Chaque instance de **TimoxVasio SC FX** est un client TimoxVasio distinct : `scfx-relay.exe`, livré dans `Contents/Resources/session`. Le plug-in ouvre le canal audio au nom de ce processus, qui garde `TimoxVasio.dll` chargée, réserve un slot, pose les câbles par l'API (`configuration.apply`), nomme ses ports (`client.routing.publish`) et lance `scsynth`/`sclang` en mode SuperCollider. L'audio ne passe pas par lui. Le nom publié reprend celui de l'hôte et de la piste, par exemple « Renoise · Basse ». Sans `scfx-relay.exe` dans le bundle, le plug-in revient au relais PowerShell `runtime.ps1`.

`test/relay-diff` compare la logique de routage du relais aux scripts PowerShell sur un même état TimoxVasio (PowerShell 7 requis).

Le transport de la version externe provient de [TimoxVasio](https://github.com/timox/TimoxVasio). Le relais embarque [cpp-httplib](https://github.com/yhirose/cpp-httplib) et [nlohmann/json](https://github.com/nlohmann/json), sous licence MIT (`third_party/`). Licence du projet : GPLv3. La compilation Direct ci-dessus désactive le chargement de fichiers son via libsndfile.
