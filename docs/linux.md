# Timox SC FX Direct pour Linux x86-64

Cette première édition native pour X11 ou XWayland traite une piste stéréo dans le processus de l’hôte. Elle nécessite un hôte VST3 avec fenêtre intégrée X11 et boucle d’événements VST3 (IRunLoop). La banque fournie contient 158 entrées, dont les 24 effets Acid. Les graphes SuperCollider précompilés et leurs modules sont dans le bundle. Aucun serveur audio SuperCollider, interpréteur sclang ou pilote TimoxVasio à installer pour jouer cette banque.

## Installation via APT

Sur Debian 12 ou 13 et Ubuntu 24.04 ou 26.04 amd64, configurez le canal unstable du [dépôt Timox](https://timox.github.io/apt/) puis installez les modules souhaités. Évitez les doublons avec les versions installées manuellement dans ~/.vst3.

    sudo apt update
    sudo apt install timox-sc-probe timox-sc-analyzer timox-sc-fx-direct

Les modules sont dans /usr/lib/vst3. [SC Probe](probe.md) peut héberger un effet stéréo, afficher son éditeur et transmettre les écarts à Direct. Les paquets APT sont construits sur Debian 12.

## Installation manuelle

Fermez votre hôte, puis copiez les dossiers complets **Timox SC FX Direct.vst3**, **Timox SC Analyzer.vst3** et **Timox SC Probe.vst3** dans **~/.vst3/**. Conservez les sous-dossiers de Contents, notamment Resources. Relancez la détection des VST3 dans votre hôte. Le binaire de test a été construit sur Debian 13 et nécessite une glibc récente (2.38 ou supérieure), libstdc++, libX11 et libcairo. Sur une distribution plus ancienne, compilez localement.

Pour moduler les curseurs à partir d’une autre piste, consultez le [guide SC Analyzer](analyzer.md).

## Premier essai

1. Insérez Direct sur une piste stéréo en lecture. À gauche, cliquez sur **Acid - 01 Morsure**. Un clic charge et lance le preset. Parcourez le catalogue avec la molette ou les boutons − et +.
2. À droite, faites glisser la barre de **base**. Le repère orange suit votre réglage. Dans **Modulation**, cliquez sur **base**, puis **Graves**. Réglez la profondeur à +55 %. La barre verte indique la valeur envoyée au filtre.
3. Choisissez **Séquence**, réglez le cycle sur quatre temps puis dessinez les seize pas à la souris. L’hôte fournit le tempo lorsqu’il est disponible.
4. Enregistrez le projet dans votre hôte pour retrouver le preset, les positions de base et les modulations. Changer de preset recharge ses valeurs initiales. Le bouton **Arrêter** suspend le traitement de l’effet.

Les paramètres d’automation restent Dry/Wet et les seize arguments. Cette version ne propose pas l’édition de code SC, la compilation à la volée, le gestionnaire de fichiers de presets Windows ni les ports TimoxVasio. Les projets Linux utilisent les formules intégrées à la banque. La lecture d’un projet ne lance pas de code sclang.

## Compilation reproductible

Prérequis de développement sous Debian ou Ubuntu récents, en plus de Git, Bash et Python 3.9 ou supérieur, avec CMake 3.25 ou supérieur, Ninja, un compilateur C++17, pkg-config, libx11-dev, libcairo2-dev et supercollider-language. Sur une machine sans écran, utilisez Xvfb et xauth.

Depuis la racine du dépôt, lancez `xvfb-run -a bash linux/build.sh`, ou `bash linux/build.sh` dans une session X11. Le script télécharge le SDK VST3 v3.8.0_build_66 et SuperCollider Version-3.14.1, construit le moteur statique et les modules, puis produit les trois bundles dans `build/linux/plugins/VST3/Release/`. L’étape de construction de la banque évalue les sources du dépôt avec sclang. Utilisez uniquement des sources de confiance. Sans DISPLAY, le test d’interface est ignoré.

Le validateur Steinberg contrôle le module. Le test LinuxAudio charge le binaire, traite la banque en blocs de 127 échantillons et contrôle notamment la modulation de Dry/Wet. LinuxEditor crée une fenêtre hôte X11 et simule la manipulation de l’éditeur.
