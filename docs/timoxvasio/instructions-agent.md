# Instructions pour l'agent : plug-ins rattachés dans le patchbay

À placer dans le dépôt TimoxVasio, par exemple `docs/agent/rattachements.md`, et à donner à l'agent au début de la session.

---

## Règles de travail (obligatoires)

1. **Lis d'abord, sans rien modifier :** ce fichier, `consigne-agent-rattachements.md` (le cahier des charges) et `maquette-relais.png` (la maquette validée). La maquette fait foi : en cas de doute, ce qu'elle montre l'emporte sur ce que tu juges habituel.
2. **Avant toute ligne de code**, réponds en 5 à 10 lignes, puis attends ma validation :
   - ce que tu vas dessiner ;
   - ce que tu vas supprimer ;
   - les fichiers que tu vas modifier ;
   - les données que tu utilises pour chaque élément (section « Données » ci-dessous).
3. **Travaille par étapes.** Après chaque étape, arrête-toi et montre :
   - le diff (`git diff --stat`, puis les passages modifiés) ;
   - le résultat des tests ;
   - une capture du patchbay si l'étape touche l'affichage.

   Ne commence pas l'étape suivante sans mon accord.
4. **N'improvise pas.** Si un point est ambigu, si une donnée manque ou si deux consignes se contredisent : pose la question, ne choisis pas toi-même.
5. **Ne touche pas au reste.** Pas de refactorisation, de renommage, de reformatage ni de « petites améliorations » hors du périmètre. Ne modifie pas l'apparence des blocs existants (processus, physiques, WASAPI).
6. **Aucun nom en dur.** Le code ne doit contenir ni « Renoise », ni « AudioPluginServer », ni « SC FX », ni « scfx » : tout vient des données publiées.
7. **Ne déclare pas une étape finie** tant que les critères correspondants (fin de fichier) ne sont pas vérifiés et prouvés.

---

## Ce qu'on représente (rappel en une phrase)

Un processus audio (n'importe lequel) charge des plug-ins dans des processus séparés. Chaque plug-in client de TimoxVasio a un IN et un OUT routables. On le montre comme **une carte posée dans une zone translucide sous le bloc du processus audio**, sans aucun trait de liaison.

---

## Données

Elles viennent de `state.clientRoutings` : un rapport par client, déjà accepté par le moteur (`src/control_api_server.cpp`, commande `client.routing.publish`).

| Élément | Source |
|---|---|
| Carte : un rapport avec `attachment.kind === "pluginInsert"` | `report.attachment` |
| Ligne 1 de la carte | `report.attachment.label` (nom de la piste) |
| Ligne 2 de la carte | `attachment.pluginProcess.processName` · PID `attachment.pluginProcess.processId` (ajouté et vérifié par le moteur) |
| Bloc sous lequel se place la zone | `attachment.hostApplication` (parent du processus du plug-in, calculé une fois par le moteur) |
| Points IN (L, R) | entrées du client `report.processId` : endpoints `virtual:TimoxVasio:<processId>:input:1` et `:2` |
| Points OUT (L, R) | sorties du même client : `…:output:1` et `:2` |
| Côté actif ou resté sur la piste | `report.sources[].active` pour IN, `report.outputs[].active` pour OUT. `false` = reste sur la piste. Absent = actif |
| Survol de la carte | `report.processName` et `report.processId` (le relais) |

**Pas de scrutation.** L'interface ne vérifie jamais elle-même qu'un processus vit, et ne relit pas l'état pour le découvrir. Elle réagit à l'événement `client.routing.changed` envoyé par le moteur. Le protocole est décrit dans `protocole-client.md` : à faire **avant** l'étape 2.

---

## Étapes

### Étape 1 : retirer la représentation actuelle

Dans `gui/src/RoutingPatchbay.js` :
- supprime la construction de `attachmentEdges` (boucle `for (const report of clientRoutings)`, autour de la ligne 706) et son ajout dans `edges={[...flowEdges, ...attachmentEdges]}` ;
- supprime les poignées invisibles `host-attachment` et `insert-attachment` de `PatchbayFlowNode` (vers la ligne 42), ainsi que les marqueurs `data.host`, `data.insert` et les préfixes `host:` / `insert:` de `handleLayoutKey`.

Dans `gui/src/PatchbayNode.js` :
- retire les en-têtes « Vers la piste » / « Depuis la piste » liés à `insert` : le client relais n'aura plus de bloc du tout (étape 3).

Résultat attendu : plus de trait pointillé « insert VST ». Le bloc du relais s'affiche provisoirement comme un bloc ordinaire. **Stop : diff + tests.**

### Étape 2 : la zone translucide

- Nouveau type de nœud React Flow, `attachment-zone`, non sélectionnable, non connectable, non déplaçable seul.
- Une zone par processus parent qui a au moins une carte. Elle se place juste sous le bloc de ce processus (même X, Y = bas du bloc + 4 px), avec une largeur égale à celle du bloc moins 40 px, centrée.
- Fond : la couleur d'accent du bloc à environ 15 % d'opacité, avec une bordure en tirets à environ 35 %.
- La zone suit le bloc quand on le déplace. Sa hauteur dépend du nombre de cartes : 58 px par carte, 18 px d'écart, 20 px de marge en haut et en bas.
- Si le processus parent n'a pas de bloc (il n'utilise pas le pilote TimoxVasio), crée l'en-tête minimal décrit plus haut.

**Stop : capture avec une zone vide de démonstration + tests.**

### Étape 3 : les cartes

- Nouveau type de nœud, `plugin-insert`, placé dans la zone. Il est empilé, non déplaçable seul.
- Contenu : 2 lignes (voir Données), et une infobulle avec le relais.
- Poignées : IN L et IN R sur le bord gauche, OUT L et OUT R sur le bord droit. Les `id` sont les endpoints du client, pour que les routes existantes s'y branchent sans changement.
- Libellés « IN » et « OUT » à l'extérieur, au-dessus des points.
- Côté `active === false` : poignées `isConnectable={false}`, cercles gris en pointillés, libellé « IN · piste » ou « OUT · piste ».
- Dans `clientRoutingGraph` et `patchbayGroups` (`App.js`), les endpoints d'un client `pluginInsert` ne produisent plus de bloc : ils ne servent qu'aux poignées de sa carte.

**Stop : capture avec deux instances (une avec IN routé et OUT sur la piste, l'autre avec IN sur la piste et OUT routé) + tests.**

### Étape 4 : auto-arrangement et nettoyage

- Auto-arrange : zones sous leur bloc, sources à gauche, destinations à droite.
- Retrait d'une carte quand son rapport disparaît, et de la zone quand elle n'a plus de carte.
- Tests : ajoute des cas dans `RoutingPatchbay.test.js` pour les critères 1, 2, 5 et 6 ci-dessous.

**Stop : diff complet, tests, captures.**

---

## Critères d'acceptation (preuve exigée pour chacun)

1. Deux instances dans le même processus : deux cartes empilées dans **une** zone, sous le bloc de ce processus.
2. Une copie WASAPI câblée sur IN de la carte 1 : câble ordinaire jusqu'aux points IN. OUT de la carte 1 est gris, avec « OUT · piste ».
3. OUT de la carte 2 vers l'entrée d'un autre processus ou une sortie physique : câble ordinaire.
4. Un processus parent sans bloc TimoxVasio : en-tête minimal, et la zone en dessous.
5. Fermer une instance retire sa carte. Fermer le processus retire la zone.
6. Aucun bloc ni trait pour un relais qui publie un rapport `pluginInsert`. Les blocs « Process not open » laissés par des routes enregistrées après un plantage sont hors périmètre (« Remove this block… », puis routes temporaires dans une tâche séparée). Aucune détection par nom.
7. `grep -ri "renoise\|audiopluginserver\|scfx" gui/src` ne renvoie rien dans le code (les tests peuvent contenir ces noms comme données d'exemple).
8. Le bloc du processus parent garde tous ses ports IN/OUT et son apparence.

## Format de ton compte rendu final

- les fichiers modifiés, avec une ligne d'explication par fichier ;
- le résultat des tests ;
- pour chaque critère : « OK » et sa preuve (nom du test ou capture), ou « non fait » avec la raison ;
- ce que tu n'as pas pu faire et les questions restées ouvertes.
