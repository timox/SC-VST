# Prise en main rapide

Trois essais dans Renoise, du plus simple au plus complet :

1. Direct : traiter la piste.
2. TimoxVasio SC FX : traiter le son de Firefox.
3. TimoxVasio SC FX : envoyer ce son traité dans Ableton Live.

Les captures historiques ont été faites avec Renoise, Ableton Live 12, Firefox et une carte SSL, sous TimoxVasio 1.3.3. Elles illustrent les trajets ; leurs anciens numéros de version ne sont pas les prérequis de SC-VST 1.2.4. Voir aussi les guides [Renoise](guide-renoise.md) et [SCMixer](guide-scmixer.md).

## Prérequis

- Windows x64 et SuperCollider 3.14.1 x64 dans `C:\Program Files\SuperCollider-3.14.1`.
- Pour les essais 2 et 3 avec SC-VST 1.2.4 : TimoxVasio 1.3.5 minimum, API 2.0 et transport v10 ; la version publiée de référence est 1.3.12. Son moteur doit être lancé à la fréquence du projet. Renoise et Live doivent utiliser le pilote ASIO **TimoxVasio**.
- Les plug-ins installés comme indiqué dans le [README](../README.md#installation-dans-renoise), puis la liste des effets actualisée dans Renoise.

## 1. Direct : traiter la piste

1. Faites jouer une boucle sur une piste stéréo et insérez **Timox SC FX Direct**.
2. Onglet **Presets** : choisissez un preset, par exemple **Direct - 4-10 ms - Clip du retard**, puis cliquez sur **Charger**.
3. Onglet **SC** : cliquez sur **Start SC**. Le voyant de l'onglet passe au vert quand la fonction est compilée et traite le son.
4. Onglet **Principal** : réglez **Dry/Wet** à 100 % et déplacez les curseurs. Modifiez la fonction, puis cliquez sur **Évaluer le code** (ou Ctrl+Entrée).

Direct n'utilise pas TimoxVasio. Si Renoise sort par le pilote TimoxVasio, le patchbay ne montre que Renoise et la carte : le traitement a lieu dans Renoise, sur la piste.

![Patchbay TimoxVasio avec Direct : seul Renoise.exe apparaît, Out 1/2 vers la carte SSL.](images/capture-direct-timoxvasio.png)

## 2. Traiter le son de Firefox (IN = Firefox, OUT = Piste)

1. Lancez la lecture d'un son dans Firefox.
2. Sur une piste Renoise, insérez **TimoxVasio SC FX**. Onglet **SC** : **Start SC**.
3. Onglet **Principal**, en bas :
   - **IN** : `Windows - firefox (PID …) - 1/2` ;
   - **OUT** : `Piste (le résultat sort sur la piste)` ;
   - cliquez sur **Appliquer IN/OUT**.

   La ligne d'état indique `IN on, OUT off`.
4. Le son de Firefox, traité par la fonction, sort sur la piste Renoise. Avec **Dry/Wet** à 0, on entend Firefox sans traitement.

Dans le patchbay de TimoxVasio, le plug-in apparaît dans la zone de Renoise.exe, sous le nom de son processus (AudioPluginServer64.exe). La copie WASAPI de Firefox arrive sur **RELAI-IN**. **RELAI-OUT** est en pointillés : le résultat reste sur la piste.

![Patchbay, essai 2 : firefox.exe vers RELAI-IN ; RELAI-OUT inutilisé.](images/capture-cas-2-firefox-in.png)

Firefox ne figure dans la liste IN que s'il joue du son. Si vous lancez la lecture après avoir ouvert l'éditeur, rouvrez la liste : son ouverture fait relister les ports.

## 3. Envoyer le résultat dans Ableton Live (IN = Firefox, OUT = Live)

1. Ouvrez Ableton Live avec le pilote ASIO TimoxVasio. Préparez une piste audio qui écoute **In 1/2**, avec le monitoring sur **In**.
2. Dans le plug-in, gardez **IN** sur Firefox, choisissez pour **OUT** l'entrée 1/2 de Live, puis cliquez sur **Appliquer IN/OUT**. La ligne d'état indique `IN on, OUT on`.
3. Le son de Firefox passe par la fonction SuperCollider dans Renoise, puis entre dans Live, qui le sort sur la carte. La piste Renoise est muette : elle ne sert qu'au routage. Avec **Dry/Wet** à 0, Live reçoit le son de Firefox non traité.

![Patchbay, essai 3 : firefox.exe vers RELAI-IN, RELAI-OUT vers In 1/2 d'Ableton Live.](images/capture-cas-4-firefox-vers-live.png)

## 4. Vérifier dans le plug-in

L'onglet **TimoxVasio** donne, sans ouvrir TimoxVasio :
- en haut, le moteur détecté et son format ;
- au milieu, les routes déployées, celles du plug-in marquées `[SC FX]` ;
- en bas, l'état du client de la piste.

**Actualiser** relit l'état une fois. **Ouvrir TimoxVasio** lance l'interface de TimoxVasio.

![Onglet TimoxVasio pendant l'essai 3 : moteur 1.3.3, 10 routes dont 4 demandées par SC FX, client IN on, OUT on.](images/capture-onglet-timoxvasio.png)

## En cas de problème

- **IN et OUT ne proposent que « Piste »** : le moteur TimoxVasio ne répond pas, ou il est plus ancien que 1.3.3. La ligne d'état sous les sélecteurs le dit. Après avoir lancé ou mis à jour le moteur, cliquez sur **Appliquer IN/OUT**, ouvrez une liste ou cliquez sur **Actualiser** (onglet TimoxVasio) : le plug-in ne réessaie pas de lui-même.
- **Le voyant SC reste orange** : l'onglet **SC** affiche l'état de la compilation, l'installation de SuperCollider et le dernier message. **Signal de test 440 Hz** vérifie la chaîne SuperCollider sans toucher au preset.
- **Comprendre ce qui s'est passé** : **Ouvrir le journal** (onglet SC) ouvre `%LOCALAPPDATA%\TimoxVasio\SC FX\logs\scfx.log`. Le plug-in et ses relais y écrivent une ligne par événement.
- **Un ancien bloc « Process not open » reste dans le patchbay** : clic droit sur le bloc, puis **Remove this block…**.

Pour aller plus loin : les cinq cas d'usage IN/OUT et le fonctionnement du relais dans le [README](../README.md#timoxvasio-sc-fx--in-et-out), et l'écriture des fonctions dans le [guide de Direct](guide-direct.md).
