# Utiliser SC-VST dans Renoise

Le résultat recherché est de traiter une piste stéréo avec une fonction SuperCollider, puis de régler ses paramètres depuis Renoise. Les deux plug-ins installés sur le poste de cette campagne déclarent la version **1.2.4** dans leurs métadonnées. Renoise 3.5.5 est installé séparément. Aucune insertion nouvelle n’a été effectuée dans le morceau en cours pendant cette campagne.

## Choisir l’édition

| Édition Timox | Trajet du son |
|---|---|
| **Timox SC FX Direct** | Son de la piste → fonction SuperCollider → même piste. TimoxVasio n’est pas requis pour cet effet. |
| **TimoxVasio SC FX** | La source IN et la destination OUT peuvent être la piste ou des ports TimoxVasio. Cette édition sert aussi au routage entre applications. |

Les deux éditions nécessitent SuperCollider 3.14.1 x64 installé séparément. Le SuperCollider embarqué dans SCMixer ne remplace pas ce prérequis. Pour le routage externe de la 1.2.4, il faut TimoxVasio ≥ 1.3.5, API 2.0 et transport v10. La version publiée de référence est [1.3.12](https://github.com/timox/TimoxVasio/releases/tag/v1.3.12).

```mermaid
flowchart LR
    P[Piste Renoise] --> D[Timox SC FX Direct]
    D --> R[Sortie de piste Renoise]
    R --> H[Pilote audio de l’hôte]
```

## Premier essai avec Direct

1. Utilisez un morceau de démonstration ou une copie de travail. Réglez un niveau d’écoute faible.
2. Dans la liste des effets de la piste stéréo, cherchez **Timox SC FX Direct**, insérez-le et ouvrez son éditeur.
3. Dans **Presets**, choisissez un exemple et cliquez sur **Charger**. Dans **SC**, lancez **Start SC** et attendez la confirmation de compilation.
4. Revenez dans **Principal**, observez la fonction et les paramètres, puis comparez progressivement le son avec **Dry/Wet**.
5. Pour saisir du code dans Renoise, activez **Enable Keyboard** dans la fenêtre du plug-in. Désactivez-le ensuite pour retrouver les raccourcis de jeu de Renoise.
6. Sauvegardez sous un nouveau nom si vous souhaitez conserver votre travail ; ne remplacez pas un preset ou un morceau existant pour un simple essai.

[![Capture existante de Direct dans Renoise, fonction PitchShift et paramètres gauche/droite](images/direct-renoise-detune.png)](images/direct-renoise-detune.png)

*Illustration déjà présente dans le dépôt, antérieure à cette campagne : preset Hauteur - Detune v2, compilation réussie et paramètres stéréo. Elle n’est pas présentée comme une nouvelle capture de la version 1.2.4.*

## Vérifier et dépanner

Si le voyant SC ne confirme pas le traitement, consultez le message de compilation et le chemin de SuperCollider. Si le code ne reçoit pas les frappes, vérifiez **Enable Keyboard**. Si aucun son ne passe, vérifiez d’abord la lecture et la piste avant les choix de routage externe.

Pour TimoxVasio SC FX, les sélecteurs IN/OUT et **Appliquer IN/OUT** règlent le trajet. Ne créez pas de boucle entre la sortie de l’instance et sa propre source. Les [essais illustrés historiques](quickstart.md) expliquent les cas Firefox et Live ; leurs captures indiquent leur version d’origine.

[Personnaliser Direct](guide-direct.md) · [Utiliser SCMixer comme hôte](guide-scmixer.md)
