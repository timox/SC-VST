// Déplacez la hauteur en demi-tons.
// @range demiTons -12 12
// @range melange 0 1
{ |input, demiTons, melange|
    // midiratio convertit les demi-tons en rapport positif. La fenêtre reste fixe.
    var traite = PitchShift.ar(input, 0.1, demiTons.midiratio);
    (input * (1 - melange)) + (traite * melange)
}
