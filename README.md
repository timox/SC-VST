# SC-VST

[Direct pour Linux x86-64](docs/linux.md)

[Poser un effet VST3 sur un flux TimoxVasio](docs/loader.md) · [Héberger un VST3 et écouter la différence avec SC Probe](docs/probe.md) · [Moduler les curseurs des presets](docs/modulation.md) · [Comparer un effet avant et après avec SC Analyzer](docs/analyzer.md)

[24 effets Acid et synchronisation VST3 (sources de développement)](docs/acid.md)

[Installer et utiliser](docs/utilisation.md) · [Renoise](docs/guide-renoise.md) · [SCMixer](docs/guide-scmixer.md) · [Fonctions de Direct](docs/guide-direct.md) · [Compiler](docs/developpement.md)

**SC-VST permet de créer un effet audio dans SuperCollider et de l’utiliser sur une piste de votre logiciel de musique.** Il existe en deux plug-ins VST3 pour Windows x64, qui partagent le même éditeur.


La version publique est la **1.2.4**. La branche de développement 1.2.7 inclut les 41 préréglages de [SC-DSP 1.4.1](https://timox.github.io/sc-dsp/), dont cinq égaliseurs Mix 3. Ces préréglages sont absents des installateurs 1.2.4.

## Versions compatibles

**Timox SC FX Direct** traite la piste sur laquelle il est inséré.

![Direct : la piste passe par une fonction SuperCollider calculée dans le plug-in, puis revient sur la piste.](docs/images/schema-usage-direct.png)

**TimoxVasio SC FX** peut aussi prendre le son d’un autre logiciel, ou lui envoyer le résultat.

![TimoxVasio SC FX : la fonction SuperCollider prend sa source (IN) et envoie son résultat (OUT) soit sur la piste, soit vers un port TimoxVasio.](docs/images/schema-usage-timoxvasio.png)

| Édition | Routage | Téléchargement Windows x64 |
|---|---|---|
| **Timox SC FX Direct** | Sur la piste, sans TimoxVasio. | [Installer Direct](https://github.com/timox/SC-VST/releases/download/v1.2.4/Timox-SC-FX-Direct-1.2.4-Setup-x64.exe) |
| **TimoxVasio SC FX** | Entre logiciels, avec [TimoxVasio 1.16.4](https://github.com/timox/TimoxVasio/releases/tag/v1.16.4) (minimum 1.3.5). | [Installer TimoxVasio SC FX](https://github.com/timox/SC-VST/releases/download/v1.2.4/TimoxVasio-SC-FX-1.2.4-Setup-x64.exe) |

Les deux éditions nécessitent **SuperCollider 3.14.1 x64**, que les installeurs proposent d’ajouter. Celui de SCMixer ne le remplace pas. [Installation](docs/utilisation.md) · [Release 1.2.4](https://github.com/timox/SC-VST/releases/tag/v1.2.4) · [Changelog](CHANGELOG.md)

[TimoxVasio](https://github.com/timox/TimoxVasio) relie les logiciels entre eux et à la carte son. [SCMixer 0.2.44](https://github.com/timox/SCMixer/releases/tag/v0.2.44-windows-linux) est une console facultative pour mixer plusieurs sources.

## SC-DSP · dictionnaire partagé (branche de développement)

SC-VST embarque les 41 effets de [SC-DSP 1.4.1](https://github.com/timox/SC-DSP/tree/b84defb88763aaeb477c13e8011ffcda027d2548). Merci à Fredrik Olofsson pour les six effets GFX (GPL), à Mads Kjeldgaard pour les quatre adaptations de Sleet (GPLv3), à Alex McLean et Julian Rohrhuber pour les principes de dirt_tremolo et dirt_vowel de SuperDirt, et à Julius O. Smith III pour ef.cubicnl de Faust (licence STK 4.3). Les autres effets, dont les cinq égaliseurs Mix 3, sont écrits pour SCMixer (GPLv3). [Sources et licences](https://github.com/timox/SC-DSP/blob/b84defb88763aaeb477c13e8011ffcda027d2548/catalog.json)

## Licence

GPLv3. Le relais embarque [cpp-httplib](https://github.com/yhirose/cpp-httplib) et [nlohmann/json](https://github.com/nlohmann/json), sous licence MIT (`third_party/`).
