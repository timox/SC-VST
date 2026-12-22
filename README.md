# SC-VST

[Installer et utiliser](docs/utilisation.md) · [Renoise](docs/guide-renoise.md) · [SCMixer](docs/guide-scmixer.md) · [Fonctions de Direct](docs/guide-direct.md) · [Compiler](docs/developpement.md)

**SC-VST permet de créer un effet audio dans SuperCollider et de l’utiliser sur une piste de votre logiciel de musique.** Il existe en deux plug-ins VST3 pour Windows x64, qui partagent le même éditeur.

## À quoi ça sert

- **Mettre son propre écho sur une guitare** : une formule SuperCollider remplace l’effet de la piste, dans Renoise ou Ableton Live.
- **Partir d’un effet existant** : les presets d’écrêtage ou de désaccord s’ouvrent avec leur code, modifiable pendant la lecture.
- **Traiter le son du navigateur** : Firefox entre dans l’effet, et le résultat ressort dans Ableton Live.

## Deux éditions, deux trajets

**Timox SC FX Direct** traite la piste sur laquelle il est inséré.

![Direct : la piste passe par une fonction SuperCollider calculée dans le plug-in, puis revient sur la piste.](docs/images/schema-usage-direct.png)

**TimoxVasio SC FX** peut aussi prendre le son d’un autre logiciel, ou lui envoyer le résultat.

![TimoxVasio SC FX : la fonction SuperCollider prend sa source (IN) et envoie son résultat (OUT) soit sur la piste, soit vers un port TimoxVasio.](docs/images/schema-usage-timoxvasio.png)

| Édition | Routage | Téléchargement Windows x64 |
|---|---|---|
| **Timox SC FX Direct** | Sur la piste, sans TimoxVasio. | [Installer Direct](https://github.com/timox/SC-VST/releases/download/v1.2.4/Timox-SC-FX-Direct-1.2.4-Setup-x64.exe) |
| **TimoxVasio SC FX** | Entre logiciels, avec [TimoxVasio 1.16.4](https://github.com/timox/TimoxVasio/releases/tag/v1.16.4) (minimum 1.3.5). | [Installer TimoxVasio SC FX](https://github.com/timox/SC-VST/releases/download/v1.2.4/TimoxVasio-SC-FX-1.2.4-Setup-x64.exe) |

Les deux éditions nécessitent **SuperCollider 3.14.1 x64**, que les installeurs proposent d’ajouter. Celui de SCMixer ne le remplace pas. [Installation](docs/utilisation.md) · [Release 1.2.4](https://github.com/timox/SC-VST/releases/tag/v1.2.4) · [Changelog](CHANGELOG.md)

## Effets SC-DSP

*Branche de développement.* SC-VST embarque les dix effets de [SC-DSP 1.0.0](https://github.com/timox/SC-DSP/tree/dfbefdbc1cd2872016701985e5111492c05662d3). Merci à Fredrik Olofsson pour les six effets GFX (GPL) et à Mads Kjeldgaard pour les quatre adaptations de Sleet (GPLv3). [Sources et licences](https://github.com/timox/SC-DSP/blob/dfbefdbc1cd2872016701985e5111492c05662d3/catalog.json)

## Projets liés

[TimoxVasio](https://github.com/timox/TimoxVasio) relie les logiciels entre eux et à la carte son. [SCMixer 0.2.28](https://github.com/timox/SCMixer/releases/tag/v0.2.28-windows) est une console facultative pour mixer plusieurs sources.

## Licence

GPLv3. Le relais embarque [cpp-httplib](https://github.com/yhirose/cpp-httplib) et [nlohmann/json](https://github.com/nlohmann/json), sous licence MIT (`third_party/`).
