# Guide utilisateur de Timox SC FX Direct

Direct applique une formule SuperCollider au son d’une piste stéréo. Les arguments de la formule deviennent les curseurs que vous pouvez manipuler ou automatiser dans votre logiciel audio.

## Installer et entendre le premier effet

Avec l’[installateur Direct pour Windows x64](https://github.com/timox/SC-VST/releases/download/direct-v1.1.4/Timox-SC-FX-Direct-1.1.4-Setup-x64.exe), le VST3 et les presets sont copiés automatiquement. Lancez l’installateur Direct. Si SuperCollider manque, acceptez son installation et gardez le dossier proposé, puis passez à l’étape 4. Vous pouvez aussi différer cette installation. En mode silencieux, installez SuperCollider séparément. La désinstallation depuis les applications Windows conserve votre bibliothèque de presets.

1. Installez SuperCollider **3.14.1 x64** dans `C:\Program Files\SuperCollider-3.14.1`.
2. Décompressez le ZIP Direct. Copiez le dossier entier **Timox SC FX Direct.vst3** dans `C:\Program Files\Common Files\VST3`. Si Windows refuse de remplacer la version précédente, fermez l’hôte qui l’utilise.
3. Copiez le contenu du dossier **Presets** dans `%LOCALAPPDATA%\TimoxVasio\SC FX\Presets`. Vous pouvez coller ce chemin dans l’Explorateur et créer le dossier s’il manque.
4. Dans Renoise ou votre hôte VST3, actualisez la liste des plug-ins, insérez **Timox SC FX Direct** sur une piste stéréo et lancez la lecture d’une boucle de batterie.
5. Ouvrez l’éditeur, choisissez **Direct - Division douce**, cliquez sur **Charger**, puis sur **Start SC**. Placez **Dry/Wet** à 100 %. En déplaçant **diviseur** de gauche à droite, vous entendez le niveau baisser. À droite, l’amplitude vaut le quart de l’original.

![Égaliseur paramétrique dans Direct, avec trois curseurs et une toile incluant Dry/Wet.](images/direct.png)

**État du moteur.** L’indication au-dessus du code distingue SC arrêté, une session ouverte en attente de son premier effet valide, et SC actif. La sortie du compilateur apparaît juste sous la fonction. Si une nouvelle évaluation échoue, le dernier effet compilé continue de traiter le son. Vérifiez aussi Dry/Wet pour entendre le signal traité.

## Lire la toile et la fiche DSP

Dans l’éditeur sombre, déplacez **centre**, **largeur** ou **gainDb** du preset **Direct - Egaliseur parametrique**. Chaque sommet suit un curseur. Le centre correspond à son minimum et le contour à son maximum. La valeur dans la formule et ses bornes figurent au-dessus du curseur. **Dry/Wet** a son propre axe. L’automation de l’hôte actualise aussi le profil. La toile montre les positions simultanées ; une corrélation statistique demanderait un historique de mesures.

La **Fiche DSP** organise les arguments dans un tableau avec leur appel, leur nom et leur accès. Sélectionnez une ligne pour voir son expression, ses commandes liées et sa contrainte éventuelle. **Lire la page SC** affiche la documentation de la classe sélectionnée.

![Fiche DSP avec tableau d’arguments et détail de la fréquence sélectionnée.](images/dsp-sheet.png)

Dans **Fiche DSP**, ouvrez la liste **Aide SC** et choisissez **Documentation · DelayN** si votre formule appelle `DelayN.ar`. La description, les arguments et les exemples proviennent de la page en anglais installée avec SuperCollider 3.14.1. **Analyse de la fonction** revient à la fiche de votre code.

**Fiche DSP** analyse la fonction affichée sans lancer le son. Pour `LPF.ar(input, 1800)`, elle identifie le signal `input` et la constante de fréquence `1800` que vous pouvez exposer comme curseur. Les arguments déjà réglables, les expressions calculées et les durées fixées à la création sont distingués. Les annotations **SCMixer** reprennent les descriptions du catalogue de modèles pour les filtres et la dynamique. Les appels inconnus conservent leurs arguments positionnels. **Syntaxe du VST**, à côté de **Fonction**, ouvre un exemple stéréo commenté et le mémo des arguments, variables locales et bornes. Revenez dans **Fonction** pour éditer. Les erreurs de déclaration @range apparaissent sous la saisie avec le numéro de ligne. **Ctrl+Entrée** évalue la fonction avec SuperCollider et affiche le diagnostic du compilateur.

**CPU DSP** indique la part du temps disponible consommée par le rendu de cette instance. La moyenne porte sur environ 250 ms de son. À 100 %, le rendu prend toute la durée du bloc audio. Un tiret indique qu’aucune mesure récente n’est disponible. **UGens** compte les unités du graphe compilé, y compris les unités ajoutées par SuperCollider et celles issues de l’expansion stéréo. L’affichage donne le coût global du FX.

## Écrire plusieurs lignes et nommer les curseurs

Collez cette fonction dans **Fonction SuperCollider**. Appuyez sur **Entrée** pour ajouter une ligne. Lorsque le moteur tourne, cliquez sur **Évaluer le code** pour entendre la nouvelle formule.

```supercollider
// @range diviseur 1 4
{ |input, diviseur|
    // Le dénominateur vaut au minimum 1, même tout à gauche.
    var sortie = input / diviseur;
    sortie
}
```

- **`input`** reçoit les deux canaux de la piste. **`diviseur`** est le nom que vous avez donné au premier curseur. Avec `|input, frequence, gain|`, vous obtenez deux curseurs, **frequence** et **gain**. Direct accepte jusqu’à seize arguments après l’entrée. L’éditeur montre quatre curseurs à la fois : au-delà, les flèches ◀ ▶ sous les curseurs affichent les suivants. Un dix-septième argument est signalé comme une erreur.
- **`var sortie`** est une variable locale. Déclarez les variables locales au début de la fonction. Terminez les instructions intermédiaires par un point-virgule. La dernière expression, ici `sortie`, fournit le signal de sortie.
- Une ligne commençant par **`//`** permet d’annoter le code. Direct reconnaît spécialement **`// @range nom minimum maximum`** sur sa propre ligne. Utilisez exactement le nom de l’argument, deux nombres finis, un minimum strictement inférieur au maximum et un point pour les décimales. Sans déclaration de bornes, le curseur parcourt 0 à 1.

## Déclarer une paire de valeurs stéréo

Dans le preset **Stereo delay**, `var temps = [0.12, 0.185];` donne un nom aux deux durées : 120 ms à gauche et 185 ms à droite. Placez la déclaration au début de la fonction, puis passez `temps` à `DelayN.ar(input, 0.25, temps)`.

Pour automatiser chaque côté, exposez deux arguments numériques et construisez le tableau dans la fonction. Réglez **gaucheMs** sur **120** et **droiteMs** sur **185** pour retrouver le son du preset.

```supercollider
// @range gaucheMs 0 250
// @range droiteMs 0 250
{ |input, gaucheMs, droiteMs|
    // DelayN attend des secondes, le curseur affiche des millisecondes.
    var temps = [gaucheMs, droiteMs] / 1000;
    DelayN.ar(input, 0.25, temps) * 0.7
}
```

Le deuxième argument de `DelayN`, 0.25, réserve 250 ms par canal. Les deux curseurs respectent cette limite. L'indicateur **CPU DSP** mesure le coût de calcul du FX ; les valeurs du tableau règlent le retard appliqué au son.

## Trois façons d’obtenir un délai de 4 à 10 ms

SuperCollider exprime les durées de délai en secondes. **4 ms = 0.004 s** et **10 ms = 0.010 s**. Les trois presets suivants permettent de comparer le comportement du curseur sur la même boucle.

| Preset après « Direct - 4-10 ms - » | Ligne à observer | Ce que vous obtenez |
|---|---|---|
| **Curseur en secondes** | `// @range duree 0.004 0.010` | L’argument `duree` reçoit directement la durée. À gauche, au milieu et à droite, il vaut 4, 7 et 10 ms. |
| **Curseur normalise** | `commande.linlin(0, 1, 0.004, 0.010)` | Le curseur parcourt 0 à 1. La formule convertit toute sa course en 4 à 10 ms. |
| **Clip du retard** | `demande.clip(0.004, 0.010)` | La formule demande 0 à 14 ms. Les valeurs sous 4 ms restent à 4 ms et celles au-dessus de 10 ms restent à 10 ms. |

Voici la formule du troisième exercice. Sur une boucle riche en aigus, écoutez le timbre pendant que vous déplacez lentement **commande**. Les deux plateaux aux extrémités sont audibles parce que le délai y reste fixe.

```supercollider
{ |input, commande|
    var demande = commande * 0.014;           // De 0 à 14 ms
    var secondes = demande.clip(0.004, 0.010); // 2 → 4 ms, 7 → 7 ms, 12 → 10 ms
    var retard = DelayC.ar(input, 0.010, secondes);
    (input + retard) * 0.5                    // Mélange du son original et du retard
}
```

Pour borner une durée **après modulation**, chargez **Direct - 4-10 ms - Clip de modulation**. La formule additionne un oscillateur à une durée de 7 ms puis applique `clip` au résultat. C’est la valeur finale envoyée au délai qui reste entre 4 et 10 ms.

## Automatiser puis sauvegarder

Dans la liste d’automation de l’hôte, choisissez le paramètre qui porte le nom de votre argument, par exemple **diviseur**. Tracez une montée et relisez la piste. L’automation suit la position de l’argument dans la déclaration. Renommer le premier argument conserve son affectation. Permuter deux arguments change le réglage que leur automation pilote.

Pour conserver une variante, saisissez un nouveau nom dans **Preset**, écrivez une courte note d’écoute dans **Notes**, puis cliquez sur **Sauver**. Vous retrouverez le fichier `fx-<nom>.scfx` dans le dossier des presets. Pour le partager, copiez ce fichier. Pour revenir au son de la piste, cliquez sur **Stop**.

## Quel exemple ouvrir ensuite ?

| Pour essayer… | Choisissez dans la liste des presets |
|---|---|
| Deux curseurs avec des unités différentes | **Direct - Filtre et niveau**, pour la fréquence en hertz et le gain |
| Une division après multiplication du curseur | **Direct - Clip apres calcul**, pour borner le dénominateur |
| Un contrôle exprimé en décibels et un ratio | **Direct - Compression par ratio** |
| La conversion de millisecondes en secondes | **Direct - Echo court** |
| Un effet stéréo avec une variable locale par composante | **Direct - Largeur mid side** |

Si les exemples manquent dans la liste après leur copie, fermez et rouvrez l’éditeur. Si vous voyez encore des curseurs intitulés « Macro » après avoir chargé et démarré **Division douce**, vérifiez que l’hôte a rechargé le VST3 de cette publication.
