// Faites varier le niveau avec un oscillateur lent.
// @range vitesseHz 0.1 12
// @range profondeur 0 1
{ |input, vitesseHz, profondeur|
    // À profondeur zéro le multiplicateur reste à 1.
    var modulation = SinOsc.kr(vitesseHz).range(1 - profondeur, 1);
    input * modulation
}
