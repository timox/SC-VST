# SC-VST et les traitements de SCMixer

SCMixer peut héberger des effets VST3 en plus de ses traitements SuperCollider intégrés. Un effet SC-VST peut ainsi être ajouté comme insert dans une chaîne, si sa compatibilité est confirmée par l’hôte. Sa présence sur disque ne prouve pas qu’il a été chargé et traité correctement.

## Trois familles à distinguer

| Traitement | Provenance et rôle |
|---|---|
| Étapes SuperCollider intégrées à SCMixer | Construites et pilotées par le moteur SCMixer : égalisation, dynamique, filtres et autres étapes du catalogue. |
| Timox SC FX Direct et TimoxVasio SC FX | Plug-ins autonomes du projet Timox **SC-VST**, installés séparément. Ils possèdent leur propre éditeur et fonction SuperCollider. |
| Autres VST3 | Produits tiers, installés et licenciés séparément. Leur présence dans une capture ne signifie pas qu’ils sont fournis avec Timox. |

Sur le poste de captures, les métadonnées des deux SC-VST installés indiquent **1.2.4**. Le catalogue SCMixer et un insert tiers kHs Clipper actif ont été observés. L’insertion et le traitement d’un SC-VST dans SCMixer n’ont pas été validés pendant cette campagne.

```mermaid
flowchart LR
    S[Source SCMixer] --> E[Étapes SuperCollider intégrées]
    E --> V[Insert VST3 : SC-VST ou effet tiers]
    V --> M[Mix de la source]
    M --> O[Master / Cue]
```

## Préparer un essai

Prérequis : un hôte SCMixer opérationnel, une source réelle et les plug-ins installés ; pour SC-VST, SuperCollider 3.14.1 x64 installé séparément. Travaillez sur une session de test ou sauvegardez la session courante avant toute modification.

1. Ouvrez **Effets VST3** et cherchez **Timox** dans le catalogue. Si le plug-in manque, vérifiez les dossiers analysés ; évitez de relancer une analyse complète pendant une session importante.
2. Sélectionnez la source et le point d’insertion voulu. Vérifiez le trajet avant d’insérer l’effet.
3. Pour un effet sur la source elle-même, commencez par **Timox SC FX Direct**. L’autre édition ajoute des possibilités IN/OUT externes qui demandent un contrôle supplémentaire du routage.
4. Ouvrez les paramètres puis l’éditeur natif, chargez un exemple et vérifiez l’état SC avant de comparer le son.
5. Utilisez l’onde avant/après de la source et des sondes de part et d’autre de l’insert. Une différence de délai peut décaler les transitoires : une courbe différente ne mesure pas à elle seule une amélioration sonore.
6. Rétablissez la session de départ si l’essai ne doit pas être conservé. Ne remplacez pas les presets utilisateur.

Si l’éditeur ne s’ouvre pas, vérifiez le message d’erreur et l’état de l’instance avant de réinsérer. Si l’effet reste muet, contrôlez d’abord le signal avant l’insert, puis la compilation SuperCollider et le trajet IN/OUT. Ne multipliez pas les connexions vers la même sortie pour essayer de résoudre le silence.

La [galerie SCMixer](https://github.com/timox/SCMixer/blob/docs/scmixer-0.2.14/docs/captures.md) montre le catalogue, les paramètres et l’éditeur natif du **plug-in tiers** déjà présent dans la session. Ces images ne sont pas une preuve d’exécution d’un SC-VST dans cet hôte.

[Renoise](guide-renoise.md) · [Démarrage SCMixer](https://github.com/timox/SCMixer/blob/docs/scmixer-0.2.14/docs/guide-demarrage.md)
