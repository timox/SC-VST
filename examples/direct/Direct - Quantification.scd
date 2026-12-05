// Réduisez la précision des amplitudes pour obtenir un grain numérique.
// @range niveaux 4 256
{ |input, niveaux|
    // Le nombre de niveaux reste supérieur à zéro avant le calcul du pas.
    var pas = 1 / niveaux.round(1);
    input.round(pas)
}
