# Changelog

## Non publié

- Intégration de `feature/ui-tabs` dans `main` :
  - journal de diagnostic du plug-in et des relais (`session/Log.h`) : démarrage, emplacement réservé, routes appliquées ou refusées, état, arrêt et son motif ;
  - noms des ports publiés selon la sélection IN et OUT, qui indiquent quand un côté reste sur la piste ;
  - paires stéréo nommées par leurs deux canaux, sans répéter le nom du pilote ;
  - demande de modification TimoxVasio (`docs/demande-timoxvasio-relais.md`) et son patch.
- Relais : publie `displayName`, `attachment` (`pluginInsert`, `vst3`, processus du plug-in identifié par son PID et sa date de création) et `active` pour IN et OUT. TimoxVasio dessine le relais comme un cercle sur le bandeau du DAW et le retire dès que le relais, le processus du plug-in ou le DAW disparaît. Nécessite un moteur TimoxVasio qui accepte `attachment.pluginProcess` ; avec un moteur plus ancien, les noms de ports ne sont pas publiés.
