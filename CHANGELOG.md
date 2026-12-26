# Changelog

## 1.2.7 · non publié

- **TimoxVasio SC Loader** pose un effet VST3 stéréo sur un flux TimoxVasio, sans logiciel de musique. Chaque effet a son processus, son nom dans TimoxVasio, sa fenêtre et un Bypass aligné. Il ajoute un bloc de retard. [Guide](docs/loader.md)
- CI : **Tests portables (Linux)** (dix tests) et **Plug-ins Windows (compilation et tests)** contrôlent chaque PR et `main`. Les deux se lancent aussi à la main. Le formulaire **Installeurs Windows (manuel)** rappelle la dernière version construite.
- Les 41 effets de [SC-DSP 1.4.1](https://github.com/timox/SC-DSP/tree/b84defb88763aaeb477c13e8011ffcda027d2548) sont intégrés aux presets des deux éditions, avec les fiches de leurs paramètres. Cela inclut les cinq égaliseurs Mix 3, qui lissent leurs réglages sur 12 ms (auparavant : dix effets de SC-DSP 1.0.0).
- SDK client TimoxVasio 1.3.0. Le relais vérifie les noms publiés par identifiant, PID, date de création et révision, sans dépendre de l’activité audio. Un échec de cette vérification ne coupe plus la connexion.
- L’installeur de TimoxVasio SC FX propose TimoxVasio 1.16.4 si le prérequis manque.

## [1.2.4](https://github.com/timox/SC-VST/releases/tag/v1.2.4)

- Le relais utilise le SDK client TimoxVasio épinglé, l’API 2.0 et le transport audio v10. TimoxVasio 1.3.5 ou plus récent est requis pour le routage.
- L’installeur de TimoxVasio SC FX propose TimoxVasio 1.3.5 si le prérequis manque.
- CI : workflow GitHub Actions manuel **Installeurs Windows (manuel)**. Il fixe la version de SC-VST et la release TimoxVasio proposée par l’installeur (SHA-256 lu dans le `SHA256SUMS.txt` de TimoxVasio, `scripts/set-versions.py`), compile SuperCollider 3.14.1, le SDK VST3 et les deux plug-ins, passe les tests et produit les ZIP, les installeurs et `SHA256SUMS.txt`, avec release brouillon en option.
- Les ZIP ne sont plus versionnés dans `dist/` : ils sont joints aux releases.

## 1.2.3

- Inactive saved routes from closed applications no longer prevent a VST output from connecting. Active destination conflicts are still rejected and saved routes are preserved.

- English is now the default interface language in both VST editions.
- The English / Français menu switches the interface immediately and remembers the choice per Windows user.
- Translated controls, built-in help, DSP analysis, validation and status messages. Preset names, code, notes and external compiler diagnostics are preserved.
- Bilingual UI regression tests cover the default language, switching, persistence and preservation of editable text.
- Windows x64 installers include both updated VST editions and their 92 presets. The installation wizard remains in French.

## 1.2.2

- En phase avec TimoxVasio 1.3.3 (pilote ASIO 1.2.8) : l'installeur propose TimoxVasio 1.3.3 et vérifie la somme SHA-256 de son Setup.
- TimoxVasio voit de nouveau le relais : le transport du plug-in signale le moteur comme le pilote 1.2.8, et le plug-in s'annonce dès la création de son transport. Sans cela, le relais s'arrêtait sur « Moteur TimoxVasio injoignable » et la liste IN/OUT restait vide.
- Les listes IN et OUT affichent les nouveaux processus dès leur première ouverture.
- Relais : publie le rattachement minimal (`pluginInsert`, `vst3`, nom de la piste) ; TimoxVasio trouve lui-même le processus du plug-in et l'hôte. Plus de réveil toutes les secondes : le relais et le plug-in n'agissent que sur une action de l'utilisateur ou un événement.

## 1.2.1

- Intégration de `feature/ui-tabs` dans `main` :
  - journal de diagnostic du plug-in et des relais (`session/Log.h`) : démarrage, emplacement réservé, routes appliquées ou refusées, état, arrêt et son motif ;
  - noms des ports publiés selon la sélection IN et OUT, qui indiquent quand un côté reste sur la piste ;
  - paires stéréo nommées par leurs deux canaux, sans répéter le nom du pilote ;
  - demande de modification TimoxVasio (`docs/demande-timoxvasio-relais.md`) et son patch.
- Relais : publie `displayName`, `attachment` (`pluginInsert`, `vst3`, processus du plug-in identifié par son PID et sa date de création) et `active` pour IN et OUT. TimoxVasio dessine le relais comme un cercle sur le bandeau du DAW et le retire dès que le relais, le processus du plug-in ou le DAW disparaît. Nécessite un moteur TimoxVasio qui accepte `attachment.pluginProcess` ; avec un moteur plus ancien, les noms de ports ne sont pas publiés.
