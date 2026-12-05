# SC-VST

Deux effets stéréo VST3 pour Renoise et les hôtes Windows x64.

- **Timox SC FX Direct** compile une fonction SuperCollider et traite les blocs audio de la piste dans le plug-in. Il utilise SuperCollider 3.14.1 x64 installé dans Program Files et annonce 64 échantillons de latence.
- **TimoxVasio SC FX** donne accès aux entrées et sorties du moteur TimoxVasio depuis son éditeur. Il propose également un aller-retour vers une instance externe de SuperCollider.

## Routage depuis le VST

Démarrez le moteur TimoxVasio à la fréquence du projet, insérez **TimoxVasio SC FX** sur une piste et cliquez sur **Routage inter-apps**. Les deux listes se remplissent avec les paires stéréo disponibles. Le mode routage fonctionne indépendamment de SuperCollider.

**Recevoir sur la piste** remplace le signal local par celui de la source sélectionnée. **Envoyer la piste vers** envoie le signal qui entre dans l’insert. Les deux opérations peuvent fonctionner simultanément. Pour un départ seul, gardez **Entrée de la piste** comme source. Pour un retour seul, gardez **Aucun envoi** comme destination. Cliquez sur **Appliquer le routage**. La ligne d’état confirme chaque direction lorsque les deux canaux sont actifs.

Les applications ASIO doivent ouvrir leurs canaux TimoxVasio. Les applications Windows en lecture partagée peuvent apparaître comme sources de capture via l’inventaire du moteur ou la liste des applications à fenêtre ouverte. La capture utilise le mixage partagé de Windows. Les entrées et sorties physiques du pilote actif et les ponts WASAPI déjà ouverts figurent aussi dans les listes. Une entrée déjà occupée signale un conflit. **Stop** retire les routes de l’insert. La ligne d’état compte aussi les trames de retour manquantes, les trames non envoyées et les anciennes trames écartées lors du rattrapage des horloges. Ces compteurs couvrent les échanges actifs de cet insert. Le morceau mémorise le mode et les sélections. Une capture Windows liée à un processus doit être resélectionnée après redémarrage de cette application.

## Exemples SuperCollider

Lancez `python install-examples.py` pour ajouter 52 presets à la bibliothèque locale des deux éditions. Rouvrez l’éditeur, choisissez un preset et cliquez sur **Charger**, puis **Start SC** ou **Évaluer le code**. Le paramètre **Dry/Wet** accepte l’automation de l’hôte.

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
