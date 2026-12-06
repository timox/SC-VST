# Consigne : représenter les plug-ins rattachés à un processus audio

Maquette validée : `maquette-relais.png`, à suivre telle quelle. Renoise n'y sert que d'exemple : la règle vaut pour **n'importe quel processus audio**.

## 1. De quoi il s'agit

Un hôte audio (un DAW, par exemple) charge souvent ses plug-ins dans des **processus séparés**, pour qu'un plug-in qui plante ne fasse pas tomber l'hôte. Renoise lance ainsi un `AudioPluginServer64` par plug-in. Quand ce plug-in est un client TimoxVasio (TimoxVasio SC FX), il lance un **relais** (`scfx-relay.exe`) qui le connecte à TimoxVasio.

```
processus audio (ex. Renoise.exe)        ← bloc IN/OUT habituel, s'il utilise TimoxVasio
 ├─ processus de plug-in (AudioPluginServer64, PID a) ── relais scfx-relay.exe (PID x)
 └─ processus de plug-in (AudioPluginServer64, PID b) ── relais scfx-relay.exe (PID y)
```

Ce qu'on veut montrer : **tel processus de plug-in appartient à tel processus audio, et son IN et son OUT vont à tel endroit.** Le relais est un détail technique : il n'est pas dessiné.

## 2. Ce qu'il faut dessiner (voir la maquette)

1. **Le processus audio garde son bloc IN/OUT habituel, ports compris.** On ne crée pas de second bloc pour lui et on ne retire aucun de ses canaux.
2. **Sous ce bloc, une zone translucide**, de la largeur du bloc ou un peu moins. Elle n'apparaît que si au moins un plug-in est rattaché à ce processus. Elle se déplace avec le bloc, et elle s'allonge ou raccourcit avec le nombre de cartes.
3. **Dans la zone, une carte rectangulaire compacte par processus de plug-in** (coins arrondis, environ 58 px de haut), empilées de haut en bas avec un petit espace. Aucun trait ni bandeau ne relie la carte au bloc : être dans la zone suffit.
4. **Contenu de la carte**, en deux lignes : le nom de la piste ou de l'emplacement (« Track 1 »), puis le nom du processus de plug-in et son PID (« AudioPluginServer64 · PID 20812 »). Au survol : le PID et le nom du relais.
5. **IN à gauche, OUT à droite**, chacun avec deux points (L, R) sur le bord de la carte et le libellé « IN » ou « OUT » juste à l'extérieur.
   - IN = ce qui entre dans le plug-in. OUT = ce qui en sort.
   - **Côté routé par TimoxVasio** : points pleins, connectables comme n'importe quel port. IN accepte n'importe quelle source : sortie d'un processus, copie WASAPI, entrée physique. OUT va vers n'importe quelle destination : entrée d'un autre processus audio (un autre DAW, par exemple), sortie physique.
   - **Côté resté sur la piste de l'hôte** : points gris en pointillés, non connectables, avec le libellé « IN · piste » ou « OUT · piste ».
6. **Les câbles sont les routes TimoxVasio habituelles**, du même style qu'ailleurs. Les sources se placent à gauche de la zone, les destinations à droite.

## 3. Ce qu'il ne faut pas faire (erreurs de la première version)

- La carte n'est pas posée à côté de l'hôte dans un cadre en pointillés : elle est **dans la zone, sous le bloc de l'hôte**.
- Pas de texte libre sous la carte : chaque libellé IN ou OUT reste à côté de ses propres points. Les deux libellés ne doivent jamais se chevaucher.
- Le processus hôte ne perd ni son bloc ni ses ports IN/OUT.
- Le processus du relais (`scfx-relay.exe`) n'a ni bloc ni liste de canaux « In 1 / In 2 / Out 1 / Out 2 ».
- Aucun nom de produit n'est codé en dur (Renoise, AudioPluginServer64, SC FX) : tout vient des données (section 4).

## 4. D'où viennent les données

Pour chaque relais, on a besoin de :

| Donnée | Source |
|---|---|
| PID et nom du processus de plug-in | `attachment.pluginProcess`, ajouté par le moteur (parent du relais, vérifié une fois à la publication) |
| PID et nom du processus hôte | `attachment.hostApplication`, ajouté par le moteur (parent du processus de plug-in) |
| Nom de la piste ou de l'emplacement | publié par le relais (`displayName` ou `attachment.label`) |
| Ports IN | entrées du client relais : `virtual:TimoxVasio:<PID relais>:input:1` et `:2` |
| Ports OUT | sorties du client relais : `virtual:TimoxVasio:<PID relais>:output:1` et `:2` |
| Côté actif ou resté sur la piste | `active` publié pour chaque source et chaque sortie (`false` = reste sur la piste) |

**La parenté des processus est déjà calculée par le moteur** : processus de plug-in et processus hôte, pour chaque relais. Elle sert telle quelle. Il reste à accepter dans le schéma de `clientRoutingReport` les champs que le relais publiera : `displayName` ou `attachment.label` (nom de la piste), et `active` sur chaque source et chaque sortie. Indique-moi les noms exacts retenus : le relais de SC-VST les publiera.

Le rattachement s'affiche seulement pour un client qui se déclare comme tel (`attachment.kind = "pluginInsert"`). Un client sans ce champ garde l'affichage actuel.

## 5. Où intervenir dans l'interface

- `gui/src/App.js`, `patchbayGroups` : construire, à partir des clients rattachés, une liste de « rattachements » par processus hôte. Ces groupes ne vont ni dans les sources ni dans les destinations ordinaires.
- `gui/src/RoutingPatchbay.js` :
  - un type de nœud « zone » attaché au nœud du processus hôte (même position X, placée juste sous lui) ;
  - un type de nœud « carte » avec ses quatre poignées : IN L, IN R à gauche, OUT L, OUT R à droite. Les poignées d'un côté resté sur la piste sont désactivées (`isConnectable = false`) et dessinées en gris ;
  - l'auto-arrangement place la zone sous l'hôte, les sources à gauche, les destinations à droite.
- `clientRoutingGraph` : les endpoints du relais ne doivent plus produire de bloc « scfx-relay.exe ». Ils servent de poignées à la carte.

## 6. Critères d'acceptation

1. Avec deux instances du plug-in dans le même hôte, on voit deux cartes empilées dans une seule zone, sous le bloc IN/OUT de l'hôte.
2. Une copie WASAPI de Firefox câblée sur IN de la première instance s'affiche comme un câble normal vers les points IN de la carte. OUT de cette instance est gris, avec « OUT · piste ».
3. OUT de la deuxième instance câblé vers l'entrée d'un autre processus audio ou vers une sortie physique : câble normal depuis les points OUT.
4. Un hôte qui n'utilise pas lui-même le pilote TimoxVasio a quand même un en-tête (son nom et son PID, sans ports), et sa zone en dessous.
5. Fermer une instance retire sa carte. Fermer l'hôte retire la zone entière.
6. Aucun bloc ni trait pour un relais qui publie un rapport `pluginInsert` (les blocs « Process not open » laissés après un plantage sont hors périmètre).
7. Aucune chaîne « Renoise » ou « AudioPluginServer » dans le code : tout vient des données.
