# Représenter un relais attaché à un DAW

## Contexte

TimoxVasio SC FX (dépôt SC-VST) est un plug-in VST3. Pour chaque instance, il lance un relais (`scfx-relay.exe`), client TimoxVasio de la piste qui l'héberge. Le relais n'est pas une source audio autonome. Il sert à accrocher à une piste du DAW des canaux TimoxVasio :

- **IN** : ce que TimoxVasio envoie au relais entre dans le plug-in, à la place du son de la piste.
- **OUT** : le résultat du plug-in sort du relais vers TimoxVasio, et la piste devient muette.
- Quand IN ou OUT est sur **Piste**, le son ne passe pas par TimoxVasio. Les canaux correspondants du relais restent vides.

Entre le plug-in et le relais, le son passe par une mémoire partagée, pas par une route TimoxVasio. Dans Renoise, le plug-in tourne dans `AudioPluginServer64`, le processus qui gère les entrées-sorties audio des plug-ins.

Ce schéma n'est pas propre à SuperCollider : n'importe quel plug-in client de TimoxVasio aurait le même relais.

## Ce qu'affiche le patchbay aujourd'hui (1.3.2)

- Un bloc ordinaire « `scfx-relay.exe · PID…` », avec des entrées nommées et des sorties « Out 1 / Out 2 ».
- Aucun lien entre ce bloc et `AudioPluginServer64`. On ne voit pas que ces canaux appartiennent à une piste du DAW.
- Quand OUT est sur Piste, « Out 0/2 used » est exact mais ne dit pas que le résultat retourne à la piste.
- Le bridge WASAPI créé pour une capture de processus affiche son identifiant (`scfx_e7bbe39…`) au lieu du nom du processus.

Causes relevées dans le code :

- `clientRoutingGraph` (`gui/src/RoutingPatchbay.js`) applique les noms publiés aux entrées seulement. Pour les sorties, il passe une table vide, donc les noms des `outputs` publiés sont ignorés.
- `clientRoutingReport` n'a pas de champ pour un nom affiché, un rôle de client ou un processus hôte. Comme il est déclaré avec `additionalProperties: false`, un client ne peut pas en ajouter.
- `wasapiBridgeConfiguration` n'a pas de champ nom. L'interface affiche donc l'`id`, alors qu'elle a `processName`.

## Demande

### 1. API : décrire un rattachement à un hôte (champs optionnels, compatibles 1.x)

Dans `clientRoutingReport` :

```json
{
  "displayName": "AudioPluginServer64 · Track 1",
  "attachment": {
    "kind": "pluginInsert",
    "hostProcessId": 20044,
    "hostProcessName": "AudioPluginServer64.exe",
    "label": "Track 1",
    "transport": "sharedMemory"
  },
  "sources": [ { "id": "in", "name": "…", "inputChannels": [1, 2], "gain": 1, "mute": false, "hostSide": "replacesTrackInput", "active": true } ],
  "outputs": [ { "id": "out", "name": "…", "outputChannels": [1, 2], "gain": 1, "hostSide": "replacesTrackOutput", "active": false } ]
}
```

- `displayName` : titre du bloc, à la place de `processName · PID`.
- `attachment` : le client est le représentant d'un plug-in inséré dans un hôte. `hostProcessId` désigne le processus qui charge le plug-in, `label` la piste ou l'emplacement.
- `hostSide` / `active` : sur quel signal de la piste ce canal agit, et s'il est utilisé en ce moment. `active: false` correspond à IN ou OUT sur Piste.

Le moteur les recopie tels quels dans `state.clientRoutings`. Aucune incidence sur l'audio.

### 2. Patchbay : montrer le rattachement

- Un **lien de rattachement** entre le bloc du relais et le bloc du processus hôte (`AudioPluginServer64`), distinct d'un câble audio : trait pointillé ou accolade, libellé « insert VST · Track 1 ». Il n'est ni sélectionnable ni supprimable comme une route.
- Le bloc du relais présenté comme une **prise de la piste** : badge « INSERT » (comme « COPY » pour les bridges), titre `displayName`, entrées libellées « vers la piste » et sorties « depuis la piste ».
- Quand un canal est `active: false`, le libellé dit où passe le son, par exemple « OUT : reste sur la piste du DAW », au lieu de ports vides.
- Si l'hôte n'apparaît pas encore comme bloc (il n'utilise pas le pilote TimoxVasio), un bloc hôte minimal, en lecture seule, porteur du rattachement.

### 3. Routes temporaires appartenant à un client

Aujourd'hui, toute configuration appliquée est écrite dans `%LOCALAPPDATA%\TimoxVasio\configuration.json` (`AudioController` → `configurationStore_.Save`), et les endpoints y sont réécrits par nom d'exécutable (`PersistentRoutes::Encode` : `virtual:TimoxVasio:app:scfx-relay.exe:slotN:…`). Les routes d'un relais survivent donc à son processus. Si le DAW plante, elles restent et produisent un bloc « scfx-relay.exe · Process not open ».

Demande : pouvoir marquer des routes comme **temporaires, rattachées au client qui les a créées**, par exemple `"owner": {"processId": …, "processStart": …}` ou `"persist": false` dans `configuration.apply`.

- Elles ne sont jamais écrites dans `configuration.json`.
- Le moteur les retire de lui-même quand ce client disparaît : processus terminé ou client détaché. C'est déjà le comportement des noms publiés par `client.routing.publish` à la fermeture du WebSocket.
- Comme le moteur sait quel processus a créé chaque route, plusieurs relais coexistent sans risque : aucun client n'a besoin de nettoyer les routes des autres.

### 4. Identité d'un processus

Les routes enregistrées désignent une application par son nom d'exécutable, avec l'emplacement (`slotN`) s'il y en a un. Un autre processus du même nom hérite donc de ces routes, par exemple un `scsynth.exe` lancé par une autre application que celle qui les a créées. Il faudrait distinguer deux processus du même nom, par exemple par le chemin de l'exécutable, par le processus parent, ou par un emplacement déclaré par le client.

### 5. Journaliser l'arrivée et le départ des clients

Le journal du moteur (`%LOCALAPPDATA%\TimoxVasio\logs\engine.log`) n'indique pas quand un client virtuel apparaît ou disparaît. `VasioClientManager` (`engine/src/vasio_client_manager.cpp`) ajoute et retire les clients sans rien écrire. Un bloc qui apparaît puis disparaît du patchbay ne laisse donc aucune trace.

Demande : une ligne `info` (composant `clients`) à chaque ajout et à chaque retrait, avec le PID, le nom du processus, l'emplacement (`routingInstance`) et le motif du retrait. Les trois motifs possibles dans le code actuel :

- processus terminé ;
- PID réutilisé : la date de création du processus ne correspond plus à celle de la mapping (vers la ligne 143) ;
- `TimoxVasio.dll` absente du dernier inventaire des modules (vers la ligne 237).

Pour le troisième motif, préciser si l'inventaire a réussi : une liste de modules vide ou incomplète ne devrait pas suffire à retirer un client qui a encore une mapping valide.

### 6. Retirer un bloc depuis le patchbay

Un bloc « Process not open » (`savedGroups`, `gui/src/App.js`) ou « Saved profile » (`profileGroups`) ne disparaît qu'une fois ses routes ou son profil retirés. Le seul chemin aujourd'hui est caché : clic droit → Configure process… → Remove this configuration….

Demande :

- dans le menu contextuel du bloc (`gui/src/RoutingPatchbay.js`, construction des `items` de `contextNode`), pour les types `saved` et `profile`, une entrée **« Retirer ce bloc… »** qui ouvre la même confirmation et appelle `onRemoveProcessConfiguration` ;
- en option, une action « Retirer les blocs inactifs » dans la barre d'outils.

### 7. Corrections indépendantes

- Appliquer aux sorties d'un client les noms publiés dans `outputs` (`clientRoutingGraph`), comme pour les entrées.
- Bridge `processLoopback` : afficher `processName` + L/R plutôt que l'`id`.

## Côté SC-VST

Dès que l'API accepte ces champs, le relais publiera `displayName`, `attachment` (PID et nom du processus hôte, nom de piste donné par le DAW) et `active` selon IN et OUT. Il publie déjà `sources` et `outputs` avec des noms qui indiquent quand IN ou OUT reste sur la piste.

## Questions ouvertes

- Le moteur doit-il vérifier `hostProcessId` (processus vivant, même session), ou le prendre tel quel ?
- Plusieurs instances dans le même hôte : un bloc hôte avec plusieurs rattachements, ou un rattachement par piste ?
- Faut-il aussi indiquer dans `attachment` le format échangé avec l'hôte (fréquence, taille de bloc), par exemple pour expliquer une latence ?
