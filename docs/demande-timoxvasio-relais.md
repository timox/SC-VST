# Représenter un relais attaché à un DAW

## Contexte

TimoxVasio SC FX (dépôt SC-VST) est un plug-in VST3. Pour chaque instance, il lance un relais (`scfx-relay.exe`), client TimoxVasio de la piste qui l'héberge. Le relais n'est pas une source audio autonome. Il sert à accrocher à une piste du DAW des canaux TimoxVasio :

- **IN** : ce que TimoxVasio envoie au relais entre dans le plug-in, à la place du son de la piste.
- **OUT** : le résultat du plug-in sort du relais vers TimoxVasio, et la piste devient muette.
- Quand IN ou OUT est sur **Piste**, le son ne passe pas par TimoxVasio. Les canaux correspondants du relais restent vides.

Entre le plug-in et le relais, le son passe par une mémoire partagée, pas par une route TimoxVasio.

Ce schéma n'est pas propre à SuperCollider : n'importe quel plug-in client de TimoxVasio aurait le même relais.

### Processus en jeu

Les DAW isolent les plug-ins dans des processus séparés, pour qu'un plug-in qui plante n'emporte pas tout le DAW. Dans Renoise, `Renoise.exe` lance des processus `AudioPluginServer64`, au moins un par VST ou VSTi. C'est ce processus qui charge le plug-in et gère ses entrées-sorties audio. Le plug-in lance à son tour son relais. On a donc une chaîne :

```
Renoise.exe  ─┬─ AudioPluginServer64 (PID a) ── plug-in piste 1 ── scfx-relay.exe (PID x, slot1)
              └─ AudioPluginServer64 (PID b) ── plug-in piste 2 ── scfx-relay.exe (PID y, slot2)
```

Plusieurs relais tournent en même temps, sous le même nom d'exécutable et avec des PID différents. Un relais ne représente pas des canaux ASIO d'une application. Il représente le **rattachement** d'une piste du DAW à TimoxVasio.

## Ce qu'affiche le patchbay aujourd'hui (1.3.2)

- Un bloc ordinaire « `scfx-relay.exe · PID…` », avec des entrées nommées et des sorties « Out 1 / Out 2 ».
- Rien ne relie ce bloc à `AudioPluginServer64` ni à `Renoise.exe`. On ne voit pas que ces canaux appartiennent à une piste du DAW.
- Le relais est dessiné comme une application avec des canaux ASIO, ce qu'il n'est pas.
- Quand OUT est sur Piste, « Out 0/2 used » est exact mais ne dit pas que le résultat retourne à la piste.
- Le bridge WASAPI créé pour une capture de processus affiche son identifiant (`scfx_e7bbe39…`) au lieu du nom du processus.

Causes relevées dans le code :

- `clientRoutingGraph` (`gui/src/RoutingPatchbay.js`) applique les noms publiés aux entrées seulement. C'est voulu : le test « SCMixer ConAPI annotates scsynth ports » vérifie que les noms des `outputs` (bus internes de SCMixer) n'apparaissent pas. Le relais ne peut donc pas nommer ses sorties par ce moyen : c'est la représentation propre aux rattachements (section 2) qui doit le faire.
- `clientRoutingReport` n'a pas de champ pour un nom affiché, la nature du client, ou les processus auxquels il est rattaché. Comme il est déclaré avec `additionalProperties: false`, un client ne peut pas en ajouter.
- `wasapiBridgeConfiguration` n'a pas de champ nom. L'interface affiche donc l'`id`, alors qu'elle a `processName`.

## Demande

### 1. API : déclarer un rattachement (champs optionnels, compatibles 1.x)

Dans `clientRoutingReport` :

```json
{
  "displayName": "AudioPluginServer64 · Track 1",
  "attachment": {
    "kind": "pluginInsert",
    "pluginFormat": "vst3",
    "pluginProcess":   {"processId": 20044, "processStart": "133795...", "processName": "AudioPluginServer64.exe"},
    "hostApplication": {"processId": 18812, "processStart": "133795...", "processName": "Renoise.exe"},
    "label": "Track 1",
    "transport": "sharedMemory",
    "latency": {"reportedToHostSamples": 512, "transportSamples": 512, "sampleRate": 48000, "hostBlockFrames": 256}
  },
  "sources": [ { "id": "in", "name": "…", "inputChannels": [1, 2], "gain": 1, "mute": false, "hostSide": "replacesTrackInput", "active": true } ],
  "outputs": [ { "id": "out", "name": "…", "outputChannels": [1, 2], "gain": 1, "hostSide": "replacesTrackOutput", "active": false } ]
}
```

- `displayName` : titre du rattachement, à la place de `processName · PID`.
- `attachment.kind` : la nature du client. `pluginInsert` signifie que le client représente un plug-in inséré sur une piste. Ce n'est pas une application qui ouvre des canaux ASIO.
- `pluginProcess` : le processus qui charge le plug-in (`AudioPluginServer64`). `hostApplication` : le processus principal du DAW (`Renoise.exe`), que le relais trouve en remontant au parent de `pluginProcess`.
- `hostSide` / `active` : sur quel signal de la piste agit le canal, et s'il est utilisé en ce moment. `active: false` correspond à IN ou OUT sur Piste.
- `latency` : voir la section 3.

**Le moteur vérifie les processus déclarés.** Pour chacun, il contrôle le couple PID + date de création (`processStart`), comme il le fait déjà pour les clients. Il refuse un rattachement vers un processus absent ou dont le PID a été réutilisé. Il retire le rattachement quand le client, le processus du plug-in ou le DAW disparaît. C'est la seule façon de contrôler plusieurs relais simultanés : même nom de processus, PID différents.

### 2. Patchbay : une représentation propre aux rattachements

Un relais n'est pas un bloc de canaux ASIO. Il faut une représentation distincte :

- **chaque relais est un cercle**, portant `displayName`, avec ses points IN et OUT. Il n'a pas de liste de canaux « In 1 / In 2 / Out 1 / Out 2 » ;
- **un bandeau translucide rattache les cercles au processus principal du DAW** (`hostApplication`, par exemple `Renoise.exe`). Les relais d'un même DAW s'alignent le long de ce bandeau. Le processus intermédiaire (`AudioPluginServer64`, PID) s'affiche comme une étiquette du cercle ou au survol ;
- le bandeau n'est pas une route : on ne peut ni le sélectionner, ni le supprimer, ni lui donner un gain ;
- les câbles TimoxVasio continuent d'arriver sur les points IN et OUT du cercle ;
- quand un côté est `active: false`, le cercle le montre, par exemple « OUT : reste sur la piste » au lieu d'un point vide ;
- si le DAW n'utilise pas lui-même le pilote TimoxVasio, son bandeau s'affiche quand même : il porte les rattachements et ne propose aucun canal.

### 3. Latence d'un rattachement : propre au format de plug-in

La latence entre un hôte et ses plug-ins se calcule selon le format de plug-in. C'est une spécificité du rattachement, distincte de la latence d'un client ASIO :

- **VST3** : le plug-in déclare sa latence par `IAudioProcessor::getLatencySamples()`. Il signale un changement par `IComponentHandler::restartComponent(kLatencyChanged)`. L'hôte compense ce délai sur la piste (compensation de délai, PDC).
- **AU** : propriété `kAudioUnitProperty_Latency`, en secondes. **CLAP** : extension `latency`. Ces deux formats sont à prévoir si d'autres plug-ins adoptent le relais.

Pour un rattachement, la latence vue de TimoxVasio se compose de :

- ce que le plug-in déclare à l'hôte (`reportedToHostSamples`), que le DAW compense sur la piste ;
- le tampon de la mémoire partagée entre le plug-in et le relais (`transportSamples`), que le DAW ne voit pas ;
- le bloc du moteur TimoxVasio.

`pluginFormat` et `latency` dans `attachment` permettent d'afficher ce détail sur le cercle et de signaler un écart, par exemple une latence de transport non compensée.

### 4. Routes temporaires appartenant à un client

Aujourd'hui, toute configuration appliquée est écrite dans `%LOCALAPPDATA%\TimoxVasio\configuration.json` (`AudioController` → `configurationStore_.Save`), et les endpoints y sont réécrits par nom d'exécutable (`PersistentRoutes::Encode` : `virtual:TimoxVasio:app:scfx-relay.exe:slotN:…`). Les routes d'un relais survivent donc à son processus. Si le DAW plante, elles restent et produisent un bloc « scfx-relay.exe · Process not open ».

Demande : pouvoir marquer des routes comme **temporaires, rattachées au client qui les a créées**, par exemple `"owner": {"processId": …, "processStart": …}` ou `"persist": false` dans `configuration.apply`.

- Elles ne sont jamais écrites dans `configuration.json`.
- Le moteur les retire de lui-même quand ce client disparaît : processus terminé ou client détaché. C'est déjà le comportement des noms publiés par `client.routing.publish` à la fermeture du WebSocket.
- Comme le moteur sait quel processus a créé chaque route, plusieurs relais coexistent sans risque : aucun client n'a besoin de nettoyer les routes des autres.

### 5. Identité d'un processus dans les routes enregistrées

Les routes enregistrées désignent une application par son nom d'exécutable, avec l'emplacement (`slotN`) s'il y en a un. Pour une application ordinaire, c'est voulu : les routes survivent à son redémarrage. Pour un rattachement, ça ne convient pas : plusieurs relais portent le même nom, et chacun ne vit qu'avec son processus. Les routes d'un relais doivent donc désigner son PID et sa date de création (section 4) et ne jamais être retrouvées par le nom.

### 6. Journaliser l'arrivée et le départ des clients

*Patch fourni : `docs/timoxvasio/timoxvasio-clients-log-et-retirer-bloc.patch`, voir « Appliquer le patch » en fin de document.*

Le journal du moteur (`%LOCALAPPDATA%\TimoxVasio\logs\engine.log`) n'indique pas quand un client virtuel apparaît ou disparaît. `VasioClientManager` (`engine/src/vasio_client_manager.cpp`) ajoute et retire les clients sans rien écrire. Un bloc qui apparaît puis disparaît du patchbay ne laisse donc aucune trace.

Demande : une ligne `info` (composant `clients`) à chaque ajout et à chaque retrait, avec le PID, le nom du processus, l'emplacement (`routingInstance`) et le motif du retrait. Les trois motifs possibles dans le code actuel :

- processus terminé ;
- PID réutilisé : la date de création du processus ne correspond plus à celle de la mapping (vers la ligne 143) ;
- `TimoxVasio.dll` absente du dernier inventaire des modules (vers la ligne 237).

Pour le troisième motif, préciser si l'inventaire a réussi : une liste de modules vide ou incomplète ne devrait pas suffire à retirer un client qui a encore une mapping valide.

### 7. Retirer un bloc depuis le patchbay

*Patch fourni : même fichier que la section 6.*

Un bloc « Process not open » (`savedGroups`, `gui/src/App.js`) ou « Saved profile » (`profileGroups`) ne disparaît qu'une fois ses routes ou son profil retirés. Le seul chemin aujourd'hui est caché : clic droit → Configure process… → Remove this configuration….

Demande :

- dans le menu contextuel du bloc (`gui/src/RoutingPatchbay.js`, construction des `items` de `contextNode`), pour les types `saved` et `profile`, une entrée **« Retirer ce bloc… »** qui ouvre la même confirmation et appelle `onRemoveProcessConfiguration` ;
- en option, une action « Retirer les blocs inactifs » dans la barre d'outils.

### 8. Correction indépendante

Bridge `processLoopback` : afficher `processName` + L/R plutôt que l'`id` (`scfx_e7bbe39…`).

## Côté SC-VST

Dès que l'API accepte ces champs, le relais publiera :

- `displayName` et `attachment`, avec `pluginFormat: "vst3"`, le PID et la date de création du processus du plug-in et de son parent (le DAW), et le nom de piste donné par l'hôte ;
- la latence déclarée à l'hôte (`getLatencySamples`) et celle du transport ;
- `active` selon IN et OUT.

Il publie déjà `sources` et `outputs` avec des noms qui indiquent quand IN ou OUT reste sur la piste.

## Appliquer le patch des sections 6 et 7

Le fichier `docs/timoxvasio/timoxvasio-clients-log-et-retirer-bloc.patch` a été écrit sur la release 1.3.2 (commit 90351c2). Il modifie 4 fichiers, soit 44 lignes ajoutées et aucune supprimée.

| Fichier | Modification |
|---|---|
| `include/vasio_client_manager.h` | `SetEventSink(fonction)` : le gestionnaire des clients reçoit une fonction à appeler pour chaque événement. Elle est stockée dans le membre `events_`. |
| `src/vasio_client_manager.cpp` | Dans `Scan()`, un objet `Events` accumule les lignes et les écrit à sa destruction, donc une fois tous les verrous relâchés. Une ligne est ajoutée à chaque `clients_.push_back` (« Client added », avec la cause : mapping ou module trouvé) et à chaque retrait (« Client removed », avec le motif : PID réutilisé, processus terminé, ou `TimoxVasio.dll` absente de l'inventaire des modules). `describeClient()` met en forme « nom pid N instance M ». |
| `src/main.cpp` | Branche cette fonction sur le journal du moteur : `diagnostics.Write(Info, "clients", …)`, avant `clients.Start()`. |
| `gui/src/RoutingPatchbay.js` | Dans le menu contextuel d'un bloc de type `saved` ou `profile`, ajoute « Remove this block… ». L'entrée ouvre le panneau du processus avec la confirmation déjà existante (`setConfirmProcessRemoval(true)`), qui appelle `onRemoveProcessConfiguration`. |

Depuis la racine du dépôt TimoxVasio :

```powershell
git apply --3way C:\chemin\vers\timoxvasio-clients-log-et-retirer-bloc.patch
git diff --stat          # 4 fichiers, +44 lignes
```

`--3way` résout les petits décalages si ta branche alpha.4 diffère de la 1.3.2. En cas de conflit, les zones sont marquées dans les fichiers. Ensuite, commit puis build habituel. Les lignes apparaissent dans **Engine logs** (composant `clients`, niveau Standard) et dans `%LOCALAPPDATA%\TimoxVasio\logs\engine.log`.

Le dépôt contient aussi une copie du moteur dans `engine/src` et `engine/include`. Le build racine ne l'utilise pas : le patch ne la modifie pas.

Je n'ai vérifié que la syntaxe de `vasio_client_manager.cpp` (MinGW). Rien n'a tourné sous Windows et l'interface n'a pas été testée.

## Questions ouvertes

- Un DAW qui charge plusieurs plug-ins dans un même processus serveur : un cercle par instance, rattaché au même processus intermédiaire ?
- Quand le DAW se ferme, ses relais disparaissent avec lui : faut-il garder un temps une trace grisée du bandeau, ou le retirer tout de suite ?
