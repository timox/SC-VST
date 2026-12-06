# Protocole client TimoxVasio : rattachements sans scrutation

## Priorités

1. **Le son d'abord.** Rien de ce qui suit ne touche le thread audio. Le travail de suivi tourne sur des threads de basse priorité.
2. **Pas de temps réel dans le graphe.** L'interface doit avoir l'information au bon moment, pas à la milliseconde.
3. **Une sollicitation de l'API efficace, minimale et asynchrone.** Le moteur signale un changement quand il a lieu, une fois. On ne scrute pas.

## Constat dans le code actuel (TimoxVasio `main`, `2dfdb63`)

- Chaque connexion WebSocket a une boucle qui se réveille toutes les 100 ms (`set_read_timeout(100 ms)`, `src/control_api_server.cpp`). À chaque réveil, elle reconstruit `clientRoutingsJson()` et la compare, sérialisée, à la précédente. Elle refait aussi `driversJson()`.
- Depuis `2dfdb63`, `clientRoutingsJson()` interroge le système pour chaque rapport rattaché : `OpenProcess`, `GetExitCodeProcess` et `GetProcessTimes`, pour le relais, le processus du plug-in et l'hôte.
- Toutes les connexions comptent, y compris celle que chaque relais garde ouverte pour publier ses noms. Avec l'interface et 3 relais, on a 4 connexions × 10 réveils/s × 3 rapports × 3 processus, soit environ 360 ouvertures de processus par seconde pour un graphe qui ne change pas.
- Les relais reçoivent aussi les mesures de niveau et les autres événements, qu'ils ne lisent que pour les jeter.
- L'interface relit en plus l'état complet toutes les 5 s (`EngineClientProvider.js`).

Ces syscalls ne bloquent pas le son, qui a son propre thread. Mais c'est du travail inutile, et la mauvaise direction : c'est le lecteur qui découvre les changements, au lieu que le moteur les annonce.

## Retrouver le parent d'un processus : simple, et fait une seule fois

Un instantané `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS)` donne pour chaque processus `th32ParentProcessID`. Il faut un contrôle de plus : un parent doit avoir été créé **avant** son enfant. Sinon, son PID a été réutilisé par un autre processus.

On le fait **une fois, quand le client publie son rattachement** :

```
relais (PID du client, déjà connu et vérifié)
  └─ parent  = processus du plug-in   (date de création antérieure à celle du relais)
       └─ parent = processus hôte     (date de création antérieure à celle du plug-in)
```

On ne recommence jamais à la lecture.

## Savoir qu'un processus est mort : laisser Windows prévenir

À l'acceptation du rattachement, le moteur ouvre **une fois** chaque processus suivi (relais, plug-in, hôte) avec le droit `SYNCHRONIZE`, et confie le handle à `RegisterWaitForSingleObject` (pool de threads, `WT_EXECUTEONLYONCE`). Windows appelle le rappel quand le processus se termine. Le rappel :

1. retire le rapport du registre ;
2. incrémente la révision des rattachements ;
3. réveille le diffuseur (section suivante).

Tant que le handle est ouvert, Windows conserve l'objet du processus, et son PID ne peut pas être réutilisé. Il n'y a donc plus besoin de revérifier la date de création ensuite. Le handle est fermé (`UnregisterWaitEx` puis `CloseHandle`) quand le rapport est retiré, quelle qu'en soit la cause : processus terminé, connexion fermée ou nouvelle publication.

Cas d'un accès refusé (par exemple un hôte lancé en administrateur alors que le moteur ne l'est pas) : `OpenProcess` échoue avec `ERROR_ACCESS_DENIED`. Le moteur accepte alors le rattachement en le marquant `verified: false`, sans suivi de fin. Il ne le refuse pas.

## Diffuser un changement une fois, à ceux qui l'ont demandé

- **Un registre unique** des rapports publiés, avec un compteur `clientRoutingsRevision`. Seuls trois événements le modifient : une publication, la fermeture d'une connexion et la fin d'un processus suivi.
- **Le diffuseur** envoie `client.routing.changed` (avec la révision et la liste) aux connexions abonnées, une fois par changement. La boucle de chaque connexion compare une révision entière au lieu de reconstruire et sérialiser un JSON.
- **Abonnements** : une connexion choisit ses événements à l'ouverture, par exemple `?events=client.routing,devices` ou une commande `events.subscribe`. Par défaut, une connexion qui sert à publier, comme celle d'un relais, ne reçoit **aucun** événement. Elle n'envoie que ses publications et lit les réponses.
- **L'interface** relit l'état sur événement. La relecture périodique de 5 s peut s'espacer (30 s), comme filet de sécurité.

## Ce que le client envoie

Le minimum, ce qu'il est seul à savoir :

```json
"attachment": { "kind": "pluginInsert", "label": "Track 1", "transport": "sharedMemory" }
```

Le moteur en déduit `pluginProcess` (le parent du client) et `hostApplication` (le parent du parent). Il les vérifie comme décrit plus haut et les ajoute dans l'état.

Un client qui n'est pas lancé directement par le processus du plug-in peut nommer ce processus explicitement : `pluginProcess: {processId, processStart}`, c'est-à-dire la forme publiée par le relais actuel (`9ba529a`). Le moteur vérifie alors qu'il s'agit bien d'un **ancêtre** du client. Cette forme reste donc compatible avec le relais déjà poussé.

La forme à 5 champs (`hostProcessId`, `hostProcessName`), qui n'est jamais vérifiée, est retirée. La version 1.3.3-alpha.1 n'est pas modifiée.

## Ce qui change dans le code de TimoxVasio

| Fichier | Changement |
|---|---|
| `src/control_api_server.cpp` | Supprimer la vérification à la lecture dans `clientRoutingsJson()`. À la publication : remonter les parents, vérifier les dates de création, ouvrir les handles et `RegisterWaitForSingleObject`. Ajouter un registre avec révision, et un diffuseur réveillé par condition. Gérer les abonnements par connexion. Accepter la forme minimale et retirer la forme à 5 champs. |
| `api/schemas/api-v1.json` et `gui/api/…`, `docs/API*.md` | `attachment` minimal, `pluginProcess` facultatif (ancêtre vérifié), `verified`, `clientRoutingsRevision`, abonnement aux événements. |
| `gui/src/EngineClientProvider.js` | S'abonner à `client.routing` et `devices`. Espacer la relecture périodique. |
| `tests/…` | Rattachement retiré à la fin du processus du plug-in sans lecture de l'état. Connexion d'un publieur sans événements reçus. `pluginProcess` qui n'est pas un ancêtre : refusé. |

## Côté SC-VST (relais)

- Rien n'est obligatoire : la forme `pluginProcess` explicite reste acceptée.
- Le relais pourra passer à la forme minimale, et ouvrir sa connexion de publication sans événements (`?events=`). Il n'aura alors plus de mesures de niveau à lire puis jeter.
