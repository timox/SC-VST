# TimoxVasio SC Loader

Le chargeur pose un effet VST3 directement sur un flux TimoxVasio, sans logiciel de musique. Il est installé avec TimoxVasio SC FX (Windows x64).

![Le chargeur avec SC Analyzer : bouton Charger, Bypass, état, puis la fenêtre de l’effet](images/loader.png)

## Utiliser

1. Ouvrez **TimoxVasio SC Loader** depuis le menu Démarrer, puis cliquez sur **Charger**. La liste contient les effets VST3 installés. Vous pouvez aussi déposer un fichier `.vst3` sur la fenêtre.
2. Dans TimoxVasio, le chargeur apparaît sous le nom de l’effet, avec une entrée et une sortie stéréo. Câblez-le comme une autre application.
3. Réglez l’effet dans sa fenêtre. S’il n’en a pas, le chargeur affiche un curseur par paramètre.

**Bypass** fait entendre l’entrée, retardée de la latence déclarée par l’effet : le passage de l’un à l’autre ne décale pas le son.

Pour enchaîner deux effets, ouvrez deux chargeurs. Chacun a son processus : si un effet plante, les autres continuent. Pour ouvrir un effet d’un double-clic, créez un raccourci :

```text
"C:\Program Files\Timox\TimoxVasio SC FX\timoxvasio-sc-loader.exe" "C:\Program Files\Common Files\VST3\Mon effet.vst3"
```

## Lire l’état

La ligne du haut indique la fréquence du moteur, le retard ajouté par le chargeur et l’effet, puis la plus grande part d’un bloc passée à calculer.

| Message | Que faire |
|---|---|
| **En attente du son de TimoxVasio** | Démarrez le moteur audio de TimoxVasio. Le chargeur se connecte dès qu’il répond |
| **format refusé par l’effet** | Changez la fréquence ou la taille de bloc dans TimoxVasio |
| **traitement en échec** | L’effet refuse de calculer. Le chargeur laisse passer l’entrée |
| **échantillons invalides coupés** | L’effet a produit des valeurs impossibles, remplacées par du silence |
| **nom non publié** | Le son passe, mais TimoxVasio affiche le nom du programme |

## Retard

Le chargeur ajoute **un bloc** du moteur : 1,3 ms pour 64 échantillons à 48 kHz, 5,3 ms pour 256. La latence propre de l’effet s’y ajoute. Si un bloc est rendu en retard, le moteur le garde d’avance et le retard affiché augmente d’un bloc.

Sous Linux, le module [filter-chain de PipeWire](https://docs.pipewire.org/page_module_filter_chain.html) rend le même service pour les effets LV2 et LADSPA.

## Limites

- Effets VST3 64 bits avec une entrée et une sortie stéréo. Pas d’instrument, de MIDI ni d’entrée auxiliaire. Si un fichier contient plusieurs effets, le premier est chargé.
- TimoxVasio 1.3.5 ou plus récent.
- Les effets synchronisés reçoivent un tempo fixe de 120 BPM.
- Les réglages sont enregistrés à la fermeture, une fois par effet, dans `%LOCALAPPDATA%\Timox\SC Loader`. Deux chargeurs ouverts sur le même effet partagent donc cet enregistrement : le dernier fermé l’emporte.
- Les câbles se créent et s’enregistrent dans TimoxVasio.

N’ouvrez que des effets de confiance : leur code s’exécute avec vos droits.
