# Déformations rythmiques pour les deux éditions

Sur une piste stéréo en lecture, sélectionnez **Acid - 03 Trance Gate** dans la liste de **Principal** et cliquez sur **Charger et jouer**. Les flèches parcourent les presets sans modifier le son. Enregistrez vos éditions avant de charger un autre preset. Le bouton remplace la formule et lance sa compilation. Utilisez des fichiers de confiance. L’onglet **Presets** conserve la commande **Charger** pour examiner le code sans le lancer.

Dans la version publique 1.2.4, utilisez **Presets → Charger**, puis **Start SC** la première fois ou **Évaluer le code** à chaque changement. Si la compilation échoue, l’effet précédent reste actif. Pour tester l’insert à 100 % Dry/Wet, évaluez `{ |input| input * 0 }`. Le silence doit être complet sur cette piste.

| Preset | Geste à essayer |
|---|---|
| Morsure | Balayez la fréquence de base sur une basse tenue pour faire ressortir les accents des seize pas. |
| Rafale | Passez de deux à huit répétitions par noire sur une batterie. |
| Trance Gate | Réduisez la largeur des impulsions et augmentez le décalage stéréo sur une nappe. |
| Repli | Montez le nombre de plis sur une basse ronde. |
| Dub acide | Passez de trois à deux doubles croches pour faire glisser la hauteur des échos. |
| Robot | Baissez la fréquence d’échantillonnage interne avec grain sur une voix. |

Les huit curseurs se répartissent sur deux pages. Avec **sync** à 0, **bpm** règle la vitesse. À partir de 0,5, le tempo VST3 prend la main si disponible. La position musicale en lecture recale le cycle de quatre noires après un saut. Sans position, le cycle tourne librement au tempo reçu. Sans tempo, le BPM manuel reste actif. La version 1.2.4 utilise toujours le BPM manuel.

## Écrire ses propres effets

Dans le moteur modifié, `In.kr(16, 3)` lit trois bus de contrôle après les seize macros. Le premier indique le BPM ou zéro, le deuxième la phase de la grille de quatre noires entre 0 et 1, le troisième la validité de cette phase (0 ou 1). La phase est relative au temps musical zéro du projet, indépendamment de la signature rythmique. La résolution est de 64 échantillons. Les formules Acid bornent le tempo à 40–300 BPM.

Dans les exemples de cette banque, chaque argument a une ligne `// @range` dans l’ordre de la signature. Le générateur `install-examples.py` convertit les valeurs physiques de la ligne `// @values` en positions de curseurs enregistrées dans le preset. Coller la formule seule dans l’éditeur ne règle pas les curseurs.
