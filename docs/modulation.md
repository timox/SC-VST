# Modulation dans Direct et TimoxVasio SC FX

Dans **Principal**, chargez et jouez un preset. Dans **Modulation**, cliquez sur le nom d’un curseur, choisissez sa source et réglez la profondeur. Le trait orange indique la valeur de base, la barre verte la valeur envoyée au moteur. L’automation de l’hôte continue à contrôler la base. Chaque source ajoute entre zéro et la profondeur choisie, exprimée en pourcentage de la course totale. Le résultat reste dans les bornes du curseur. À la borne haute, utilisez une profondeur négative.

- Pour un filtre qui s’ouvre sur le kick, essayez **Morsure → base → Graves**, profondeur +55 %, attaque 4 ms et relâchement 150 ms.
- Pour découper le mélange, choisissez **Dry/Wet → Séquence**, base 100 %, profondeur −100 %, attaque 2 ms et relâchement 10 ms. Cliquez sur les pas pour parcourir cinq niveaux. Les seize pas sont communs aux cibles, la durée du cycle est individuelle.
- Pour retirer une liaison, sélectionnez sa cible et cliquez sur **Retirer la source**. **Presets → Sauver** conserve les réglages. Pour un effet SC-DSP intégré, dupliquez-le au préalable.

Pour suivre une autre piste ou mesurer la transformation produite par un autre effet, choisissez [SC Analyzer](analyzer.md) et un bus A à H.

En mode local, la source audio est l’entrée de la fonction, avant traitement et mélange. Les bandes se séparent autour de 180 Hz et 3,2 kHz. Attaques compare la crête à son évolution lente. Brillance mesure la proportion d’aigus. Hauteur estime les passages par zéro sur un signal filtré, surtout utile sur une source monophonique.

Le LFO sinusoïdal, la séquence et les pas aléatoires suivent le tempo de l’hôte et sa position musicale si disponible. Sinon le cycle tourne librement, avec le BPM de secours en l’absence de tempo. Le motif aléatoire se répète toutes les quatre noires. L’attaque et le relâchement lissent toutes les sources, y compris les pas.

Les 16 arguments et Dry/Wet acceptent chacun une source. Les liaisons suivent les positions des arguments. Si vous réécrivez la signature, vérifiez l’ordre des cibles. Une formule sans argument expose seulement Dry/Wet. Les anciens presets restent lisibles. Un preset contenant les nouveaux réglages de modulation nécessite cette version du plug-in.
