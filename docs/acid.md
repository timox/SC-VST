# Déformations rythmiques pour les deux éditions

Sur une piste stéréo en lecture, sélectionnez **Acid - 03 Trance Gate** dans la liste de **Principal** et cliquez sur **Charger et jouer**. Les flèches parcourent les presets sans modifier le son. Enregistrez vos éditions avant de charger un autre preset. Le bouton remplace la formule et lance sa compilation. Utilisez des fichiers de confiance. L’onglet **Presets** conserve la commande **Charger** pour examiner le code sans le lancer.

Dans la version publique 1.2.4, utilisez **Presets → Charger**, puis **Start SC** la première fois ou **Évaluer le code** à chaque changement. Si la compilation échoue, l’effet précédent reste actif. Pour tester l’insert à 100 % Dry/Wet, évaluez `{ |input| input * 0 }`. Le silence doit être complet sur cette piste.

| Preset | Geste à essayer | Documentation SuperCollider |
|---|---|---|
| 01 Morsure | Filtre acid à seize pas. Montez resonance puis balayez base sur une basse. | [RLPF](https://doc.sccode.org/Classes/RLPF.html) |
| 02 Rafale | Répète une tranche de la piste par temps. Réglez divisions sur 4 ou 8. | [DelayC](https://doc.sccode.org/Classes/DelayC.html) |
| 03 Trance Gate | Découpe stéréo en doubles croches. Ouvrez largeur pour prolonger les impacts. | [Select](https://doc.sccode.org/Classes/Select.html) |
| 04 Repli | Wavefolding pulsé. Montez plis pour transformer une basse en timbre métallique. | [BinaryOpUGen](https://doc.sccode.org/Classes/BinaryOpUGen.html) |
| 05 Dub acide | Écho pointé saturé. Temps en doubles croches, queue en secondes. | [CombC](https://doc.sccode.org/Classes/CombC.html) |
| 06 Robot | Modulation en anneau par pas avec réduction de fréquence. Essayez sur une voix. | [Latch](https://doc.sccode.org/Classes/Latch.html) |
| 07 Miroir | Lecture inversée par tranches. Réduisez tranches pour allonger les retours. | [DelayC](https://doc.sccode.org/Classes/DelayC.html) |
| 08 Frein | Arrêt de bande périodique. Augmentez chute pour aller jusqu’au ralenti complet. | [DelayC](https://doc.sccode.org/Classes/DelayC.html) |
| 09 Puzzle | Découpe huit tranches et permute les fragments de la piste. Essayez sur des percussions. | [DelayC](https://doc.sccode.org/Classes/DelayC.html) |
| 10 Ricochet | Trois échos croisés. Réglez pas en doubles croches et ouvrez le panoramique. | [DelayC](https://doc.sccode.org/Classes/DelayC.html) |
| 11 Squelch | Filtre en échelle saturé à contretemps. Montez pic progressivement. | [MoogFF](https://doc.sccode.org/Classes/MoogFF.html) |
| 12 Gorge | Deux formants glissent en opposition. Modifiez bouche pour changer la voyelle. | [BPF](https://doc.sccode.org/Classes/BPF.html) |
| 13 Corde | Déclenche une corde virtuelle avec la piste comme excitation. Essayez sur un beat. | [Pluck](https://doc.sccode.org/Classes/Pluck.html) |
| 14 Metal | Résonances métalliques percussives. Faites varier le rapport inharmonique. | [Ringz](https://doc.sccode.org/Classes/Ringz.html) |
| 15 Orbite | Décalage fréquentiel en hertz. Écartez les deux canaux avec stereo. | [FreqShift](https://doc.sccode.org/Classes/FreqShift.html) |
| 16 Prisme | Transposition granulaire par paliers. Montez dispersion pour éclater les grains. | [PitchShift](https://doc.sccode.org/Classes/PitchShift.html) |
| 17 Pixels | Réduction rythmique de résolution et de fréquence. Baissez bits pour un effet de console cassée. | [Latch](https://doc.sccode.org/Classes/Latch.html) |
| 18 Hangar | Réverbération stéréo pompée à chaque temps. Allongez remontee pour accentuer le creux. | [FreeVerb2](https://doc.sccode.org/Classes/FreeVerb2.html) |
| 19 Banquise | Gel périodique du spectre. Augmentez tenue pour prolonger la capture. | [PV_MagFreeze](https://doc.sccode.org/Classes/PV_MagFreeze.html) |
| 20 Eclats | Redistribution aléatoire des bandes à chaque pas. Augmentez distance pour disperser les aigus. | [PV_BinScramble](https://doc.sccode.org/Classes/PV_BinScramble.html) |
| 21 Portail | Étirement spectral et décalage des bandes. Balayez facteur pour changer la taille du son. | [PV_BinShift](https://doc.sccode.org/Classes/PV_BinShift.html) |
| 22 Peigne | Fenêtres spectrales mobiles. Réduisez ouverture pour hacher les fréquences. | [PV_RectComb](https://doc.sccode.org/Classes/PV_RectComb.html) |
| 23 Brume | Diffusion spectrale pulsée. Augmentez etendue pour transformer une note en souffle. | [PV_MagSmear](https://doc.sccode.org/Classes/PV_MagSmear.html) |
| 24 Silhouette | Isole les pics du spectre et les déplace par sauts. Essayez sur une voix ou un accord. | [PV_LocalMax](https://doc.sccode.org/Classes/PV_LocalMax.html) |

Les effets 19 à 24 utilisent une FFT de 1 024 points par canal. Ce traitement ajoute un décalage temporel propre à la formule. Commencez à 100 % Dry/Wet pour éviter les interférences avec le son direct. Miroir, Puzzle et Ricochet ont besoin de remplir leur ligne à retard avant de produire le premier son.

Les huit curseurs se répartissent sur deux pages. Avec **sync** à 0, **bpm** règle la vitesse. À partir de 0,5, le tempo VST3 prend la main si disponible. La position musicale en lecture recale le cycle de quatre noires après un saut. Sans position, le cycle tourne librement au tempo reçu. Sans tempo, le BPM manuel reste actif. La version 1.2.4 utilise toujours le BPM manuel.

## Écrire ses propres effets

Dans le moteur modifié, `In.kr(16, 3)` lit trois bus de contrôle après les seize macros. Le premier indique le BPM ou zéro, le deuxième la phase de la grille de quatre noires entre 0 et 1, le troisième la validité de cette phase (0 ou 1). La phase est relative au temps musical zéro du projet, indépendamment de la signature rythmique. La résolution est de 64 échantillons. Les formules Acid bornent le tempo à 40–300 BPM.

Dans les exemples de cette banque, chaque argument a une ligne `// @range` dans l’ordre de la signature. Le générateur `install-examples.py` convertit les valeurs physiques de la ligne `// @values` en positions de curseurs enregistrées dans le preset. Coller la formule seule dans l’éditeur ne règle pas les curseurs.


## Références consultées

Les liens du tableau renvoient à la documentation et aux exemples des modules SuperCollider. Les [SynthDefs de SuperDirt](https://github.com/musikinformatik/SuperDirt/blob/develop/synths/core-synths.scd) donnent d’autres exemples de traitements par événement (voyelles, réduction de résolution, transposition). Les 24 fonctions de cette banque ont été écrites pour le flux stéréo continu de SC-VST. Elles utilisent les modules standard et ne nécessitent ni SuperDirt ni sc3-plugins.
