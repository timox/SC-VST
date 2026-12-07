# Changelog

## 1.2.2

- En phase avec TimoxVasio 1.3.3 (pilote ASIO 1.2.8) : l'installeur propose TimoxVasio 1.3.3 et vérifie la somme SHA-256 de son Setup.
- TimoxVasio voit de nouveau le relais : le transport du plug-in signale le moteur comme le pilote 1.2.8, et le plug-in s'annonce dès la création de son transport. Sans cela, le relais s'arrêtait sur « Moteur TimoxVasio injoignable » et la liste IN/OUT restait vide.
- Les listes IN et OUT affichent les nouveaux processus dès leur première ouverture.
- Relais : publie le rattachement minimal (`pluginInsert`, `vst3`, nom de la piste) ; TimoxVasio trouve lui-même le processus du plug-in et l'hôte. Plus de réveil toutes les secondes : le relais et le plug-in n'agissent que sur une action de l'utilisateur ou un événement.

- Intégration de `feature/ui-tabs` dans `main` :
  - journal de diagnostic du plug-in et des relais (`session/Log.h`) : démarrage, emplacement réservé, routes appliquées ou refusées, état, arrêt et son motif ;
  - noms des ports publiés selon la sélection IN et OUT, qui indiquent quand un côté reste sur la piste ;
  - paires stéréo nommées par leurs deux canaux, sans répéter le nom du pilote ;
  - demande de modification TimoxVasio (`docs/demande-timoxvasio-relais.md`) et son patch.
- Relais : publie `displayName`, `attachment` (`pluginInsert`, `vst3`, processus du plug-in identifié par son PID et sa date de création) et `active` pour IN et OUT. TimoxVasio dessine le relais comme une carte RELAI dans la zone qui entoure le bloc du DAW et le retire dès que le relais, le processus du plug-in ou le DAW disparaît. Nécessite un moteur TimoxVasio qui accepte `attachment.pluginProcess` ; avec un moteur plus ancien, les noms de ports ne sont pas publiés.
