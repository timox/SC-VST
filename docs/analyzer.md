# Timox SC Analyzer


Sur la piste source, insérez **Analyzer A → effet à étudier → Analyzer B** dans cet ordre. Sur le second Analyzer, choisissez **A** à la ligne **Avant / ref.** Laissez le premier sur **Off** pour la référence. Le signal mono ou stéréo traverse chaque Analyzer sans traitement.

Sur la piste cible, ouvrez **Modulation** dans SC FX Direct (Windows ou Linux) ou TimoxVasio SC FX (Windows). Choisissez le curseur, le bus **B** et une mesure. Sous Linux, cliquez sur **Écarts** pour les comparaisons. Pour essayer, mettez le filtre de la piste cible au quart de sa course, sélectionnez **Écart spectral**, profondeur +70 %, attaque 5 ms, relâchement 150 ms. Faites varier la distorsion de la piste source. Pour suivre simplement la grosse caisse, un seul Analyzer A et la source Graves suffisent.

## Lire les écarts

- Le graphique montre comment se répartit la puissance entre 12 bandes de 50 Hz à 11 kHz. Vert pour les bandes qui prennent du poids, orange pour celles qui en perdent. La hauteur suit une échelle racine carrée pour rendre visibles les petits écarts.
- **Écart spectral** mesure la part redistribuée entre bandes (demi-somme des écarts absolus). Une baisse de gain uniforme laisse ce score à zéro. **Aigus ajoutés** suit l'augmentation nette de la part des quatre bandes supérieures, dès 2,5 kHz.
- **Gain +** et **Perte** mesurent la différence de niveau RMS, avec modulation maximale à 18 dB. **Crêtes +** et **Crêtes −** suivent la variation du rapport crête/RMS, avec un maximum à 12 dB. Cela aide à repérer un écrêtage ou une compression.
- **Plus large** et **Plus étroit** suivent la variation de la proportion stéréo latérale (racine du rapport entre énergie latérale et énergie totale). La largeur inclut les oppositions de phase.
- Pour rendre un écart subtil plus audible, montez la **sensibilité de B à +12 dB**. Un écart de 6,7 % produit alors environ 27 % de modulation avant réglage de la profondeur. La sensibilité amplifie aussi l’entrée des détecteurs simples. Le graphique comparatif et le son restent inchangés. Les mesures de timbre, de largeur et de crête sont neutralisées si un côté est sous −100 dB RMS.

Les mesures sont lissées sur environ 50 ms, avec une décroissance de crête de 150 ms. Les sondes comparent les derniers blocs disponibles sans compensation de latence. Un délai ou un effet avec anticipation peut donc produire un écart sur les attaques. Ce système ne détecte pas toutes les transformations de phase, ne fait pas de soustraction échantillon par échantillon et ne déduit pas le réglage exact du plug-in.

Les huit bus sont partagés entre les projets de la session locale. Utilisez une lettre libre pour chaque émetteur. Seules des mesures circulent. Si la source s'arrête, le bus expire après 300 ms et la modulation revient à sa base selon le relâchement. L'ordre des pistes et le rendu accéléré dépendent de l'hôte. Les processus isolés doivent pouvoir partager la même mémoire locale.

## Paramètres VST3 publics en laboratoire

Le standard VST3 ne donne pas accès aux réglages d'une instance voisine. L'utilitaire facultatif **sc-probe** charge une nouvelle instance du premier effet d'un bundle de confiance (une entrée et une sortie stéréo, 32 bits flottants). Il affiche les paramètres publics sur la sortie d'erreur et écrit en CSV les commandes envoyées, les événements renvoyés par le processeur s'il en fournit, et les écarts de niveau et de timbre toutes les 20 ms. Le test utilise deux secondes de signal fixe à 110 et 1 300 Hz, 48 kHz. Il ne lit pas l'automation du projet.

    sc-probe "Timox SC Analyzer.vst3" 1=0.25 48000:1=0.75 > mesures.csv

Utilisez le chemin du dossier .vst3. Sous PowerShell lancez .\sc-probe.exe, sous Linux ./sc-probe. Remplacez 1 par un identifiant affiché lors d'un premier lancement sans commandes. Les valeurs sont normalisées entre 0 et 1. Le nombre avant les deux-points est la position en échantillons.
