// Multipliez le réglage avant de borner le résultat.
// @range commande 0 2
{ |input, commande|
    // Sans clip, le calcul pourrait donner zéro. Ici le dénominateur reste entre 1 et 4.
    var diviseur = (commande * 3).clip(1, 4);
    input / diviseur
}
