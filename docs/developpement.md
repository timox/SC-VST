# Compiler et comprendre SC-VST

Cette page décrit la compilation, les releases, le relais et la dépendance TimoxVasio.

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

### CI GitHub Actions

Deux workflows contrôlent chaque PR et chaque commit sur `main`. On peut aussi les lancer à la main depuis l’onglet **Actions** avec **Run workflow** :

- **Tests portables (Linux)** (`.github/workflows/tests.yml`) : les dix tests qui n’ont besoin ni du SDK VST3 ni de SuperCollider. Ils couvrent le dictionnaire SC-DSP, les presets, le relais TimoxVasio et la langue.
- **Plug-ins Windows (compilation et tests)** (`.github/workflows/windows.yml`) : compile les deux éditions et lance tous les tests `scfx_`, éditeurs compris. Il ne tourne pas pour une PR qui ne modifie que la documentation.

Les étapes de compilation et de test sont dans l’action locale `.github/actions/plugins`, que la release utilise aussi.

### Construire une release avec GitHub Actions

Le workflow manuel **Installeurs Windows (manuel)** (`.github/workflows/release.yml`) refait ces étapes sur un runner Windows, puis produit les deux ZIP, les deux installeurs et `SHA256SUMS.txt`. Lancez-le depuis l’onglet **Actions** avec **Run workflow** :

- `version` : nouvelle version de SC-VST (`X.Y.Z`), écrite dans `CMakeLists.txt` et les deux `.iss`. Vide : version actuelle. Refusé si le tag existe déjà. La description du champ rappelle la dernière version construite. Elle se met à jour par une PR après chaque release, car le `GITHUB_TOKEN` du workflow n’a pas le droit de modifier un fichier de workflow.
- `timoxvasio_version` : release de TimoxVasio que l’installeur de TimoxVasio SC FX propose. Vide : dernière release publiée. Le workflow lit le SHA-256 du Setup dans le `SHA256SUMS.txt` de cette release et met à jour `TvVersion`, `TvInstaller`, `TvURL` et `TvSHA256`.
- `draft_release` : crée aussi une release brouillon `v<version>` avec ces fichiers.

Les changements de version sont enregistrés par un commit sur la branche choisie avant la compilation. La même mise à jour se fait en local avec `python scripts/set-versions.py --version 1.2.4 --timoxvasio 1.3.12 --timoxvasio-sha256 <empreinte>`. La version minimale acceptée (`TvMinimum` et `kMinimumEngine` dans `session/EngineCheck.h`) reste un choix de compatibilité, à modifier à la main.

### Client TimoxVasio de chaque instance

Pourquoi un relais : TimoxVasio reconnaît ses clients par processus, alors qu’un plug-in vit dans le processus de l’hôte. Sans processus propre, toutes les pistes se confondraient avec Renoise. Chaque instance de **TimoxVasio SC FX** lance donc un petit processus, `scfx-relay.exe`, qui la représente auprès de TimoxVasio et demande les routes IN et OUT choisies dans l’éditeur. Il ne traite pas le son et ignore ce qui se trouve au bout des câbles. Il ne fait rien de lui-même : il agit à chaque demande du plug-in (sélection, liste des ports, nom de piste), envoie sa demande au moteur sans attendre d’accusé de réception, puis relit l’état une fois pour afficher ce que TimoxVasio a retenu : c’est l’implémentation générique d’un client TimoxVasio, ici utilisée par un plug-in SuperCollider. **Direct** n’en a pas besoin, puisqu’il ne passe pas par TimoxVasio.

![Séquence du relais : lancé par le plug-in, il charge TimoxVasio.dll, utilise une identité PID + instant de démarrage, publie les noms des ports et signale l’état des routes ; l’audio passe directement du plug-in au moteur.](images/schema-relais-client-timoxvasio.png)

<sub>Source : [docs/diagrams/relais-client-timoxvasio.mmd](diagrams/relais-client-timoxvasio.mmd)</sub>

Le relais est livré dans `Contents/Resources/session`. Le plug-in ouvre le canal audio au nom de ce processus, qui garde `TimoxVasio.dll` chargée, utilise une identité PID + instant de démarrage, pose les câbles demandés par l'éditeur (`configuration.apply`), nomme ses ports (`client.routing.publish`) et signale l'état de l'envoi et du retour. L'audio ne passe pas par lui, et il ignore ce qui se trouve au bout des câbles. Le nom publié reprend celui de l'hôte et de la piste, par exemple « Renoise · Basse ». Sans `scfx-relay.exe` dans le bundle, le plug-in revient au relais PowerShell `runtime.ps1`, en mode routage seulement (les câbles du patchbay n’y ouvrent pas l’échange audio).

Sources des schémas dans `docs/diagrams/` : les schémas d’usage sont des SVG exportés en PNG à 2× (les cas d’usage sont générés par `python3 docs/diagrams/usage_cases.py --png`) ; la séquence du relais est générée avec [mermaid-cli](https://github.com/mermaid-js/mermaid-cli) (`mmdc -i docs/diagrams/relais-client-timoxvasio.mmd -o docs/images/schema-relais-client-timoxvasio.png -s 2 -b white`).

`test/relay-diff` compare la logique de routage du relais aux scripts PowerShell sur un même état TimoxVasio (PowerShell 7 requis).

Le transport de la version externe provient de [TimoxVasio](https://github.com/timox/TimoxVasio). Le relais embarque [cpp-httplib](https://github.com/yhirose/cpp-httplib) et [nlohmann/json](https://github.com/nlohmann/json), sous licence MIT (`third_party/`). Licence du projet : GPLv3. La compilation Direct ci-dessus désactive le chargement de fichiers son via libsndfile.

## Dépendance client TimoxVasio

Le relais publie les noms une fois par modification. Avec un moteur qui annonce `routingPublishNoReply`, il omet l’identifiant de commande. Il contrôle ensuite dans l’état HTTP l’identifiant du client, le PID, la date de création et la révision. Cette confirmation des noms ne dépend ni de l’ouverture des buffers ni de l’activité audio.

Le transport audio vient du [SDK client TimoxVasio 1.3.0](https://github.com/timox/TimoxVasio/tree/main/sdk/client), épinglé à un commit dans `CMakeLists.txt` et lié via `TimoxVasio::Client`. Le relais reste ici : il gère les sessions, les choix IN/OUT et les noms de pistes du VST. Aucune copie du transport n’est maintenue dans SC-VST.

Pour compiler sans téléchargement avec le dépôt voisin, ajouter `-DFETCHCONTENT_SOURCE_DIR_TIMOXVASIO=C:/Users/timo/Documents/GitHub/TimoxVasio` à la configuration CMake (adapter le chemin). Le SDK exige Windows, C++17 et un moteur compatible API 2.0 / transport v10.

Le workflow **Installeurs Windows (manuel)** récupère cette même révision du SDK avant les compilations longues. Pousser d’abord le commit SDK dans TimoxVasio, puis les changements SC-VST. La release TimoxVasio proposée par l’installeur doit être publiée et au moins en version 1.3.5 ; le workflow lit son `SHA256SUMS.txt`. Les ZIP et Setup sont disponibles dans les artefacts du run, et dans une release brouillon si cette option est cochée.
