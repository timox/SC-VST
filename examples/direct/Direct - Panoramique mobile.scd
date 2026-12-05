// Déplacez une source mono entre les enceintes.
// @range vitesseHz 0.05 3
// @range largeur 0 1
{ |input, vitesseHz, largeur|
    // Le signal stéréo est sommé avant le déplacement à puissance constante.
    var mono = (input[0] + input[1]) * 0.5;
    Pan2.ar(mono, SinOsc.kr(vitesseHz) * largeur)
}
