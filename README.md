# SC-VST

Deux effets stéréo VST3 pour Windows x64. Dans Renoise, utilisez **Direct** pour écrire un effet SuperCollider sur une piste, ou **TimoxVasio SC FX** pour recevoir le son d’une autre application et envoyer celui de la piste vers une autre destination.

| Édition | Prérequis | Téléchargement |
|---|---|---|
| **Timox SC FX Direct** | SuperCollider 3.14.1 x64 installé dans `C:\Program Files\SuperCollider-3.14.1` | [Télécharger Direct (.zip)](https://github.com/timox/SC-VST/raw/refs/heads/main/dist/windows-x64/Timox%20SC%20FX%20Direct.zip) |
| **TimoxVasio SC FX** | Moteur TimoxVasio 1.3.2 actif, à la fréquence du projet. SuperCollider est requis uniquement pour **Avec SuperCollider**. | [Télécharger TimoxVasio SC FX (.zip)](https://github.com/timox/SC-VST/raw/refs/heads/main/dist/windows-x64/TimoxVasio%20SC%20FX.zip) |

## Installation dans Renoise

1. Décompressez l’archive de l’édition souhaitée. Les deux éditions peuvent coexister.
2. Copiez le **dossier `.vst3` entier** dans `C:\Program Files\Common Files\VST3`. Conservez le sous-dossier `Contents`, qui contient le binaire et les scripts.
3. Relancez l’analyse des plug-ins dans les préférences de Renoise. Cherchez **Timox** dans la liste des effets, insérez le VST3 sur une piste stéréo et ouvrez son éditeur.

## Premier effet avec Direct

Faites jouer un son sur la piste, ouvrez **Timox SC FX Direct** et cliquez sur **Start SC** pour entendre le preset **Stereo delay**. Pour essayer votre propre formule, remplacez le contenu du champ **Fonction SuperCollider** par l’exemple ci-dessous, puis cliquez sur **Évaluer le code**. Le filtre atténue les aigus au-dessus de 1,8 kHz. **Dry/Wet** règle le mélange avec le son d’origine et accepte l’automation de l’hôte.

```supercollider
{ |input| LPF.ar(input, 1800) }
```

Les arguments après `input` nomment les curseurs et les paramètres d’automation dans Direct. Dans l’exemple ci-dessous, **frequence** règle le filtre de 100 Hz à 12 kHz et **gain** règle le niveau. Cliquez sur **Évaluer le code** après avoir changé un nom. Les quatre curseurs restent visibles. Chaque argument déclaré donne son nom au curseur correspondant. Les emplacements libres gardent leur nom « Macro » et leur numéro. Chaque valeur va de 0 à 1. L’automation reste liée à la position de l’argument lors d’un renommage.

```supercollider
{ |input, frequence, gain|
    LPF.ar(input, frequence.linexp(0, 1, 100, 12000)) * gain.linlin(0, 1, 0.25, 1)
}
```

![Éditeur de Timox SC FX Direct avec la formule du délai stéréo, le réglage Dry/Wet et les boutons de démarrage et d’évaluation.](docs/images/direct.png)

### Emplacement des presets sous Windows

Les deux VST3 partagent le même dossier pour les exemples et les presets enregistrés avec **Sauver**. Collez ce chemin dans la barre d’adresse de l’Explorateur Windows, puis appuyez sur **Entrée**.

```text
%LOCALAPPDATA%\TimoxVasio\SC FX\Presets
```

Chaque preset correspond à un fichier `fx-<nom>.scfx`. Pour sauvegarder ou transférer votre bibliothèque, copiez ces fichiers.

### Charger les 52 exemples

Téléchargez les sources du dépôt, puis exécutez `python install-examples.py` depuis leur dossier racine. Le script ajoute les exemples manquants dans le dossier des presets et préserve vos versions modifiées.

Rouvrez l’éditeur, choisissez un nom dans **Preset**, puis cliquez sur **Charger**. Cliquez sur **Start SC** pour démarrer ou sur **Évaluer le code** si le moteur SC tourne déjà. Essayez **Echo - Dub** sur une caisse claire ou **Filtre - Enveloppe** sur une basse. Chaque exemple contient une formule éditable et une note d’écoute. [Parcourir les 52 formules](examples.tsv)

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

Le transport de la version externe provient de [TimoxVasio](https://github.com/timox/TimoxVasio). Licence du projet : GPLv3. La compilation Direct ci-dessus désactive le chargement de fichiers son via libsndfile.
