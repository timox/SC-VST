// Balayez un délai court avec un oscillateur lent.
// @range vitesseHz 0.05 2
// @range profondeurMs 0.1 8
{ |input, vitesseHz, profondeurMs|
    // Le retard modulé reste sous le maximum réservé de 10 ms.
    var temps = SinOsc.kr(vitesseHz).range(0.0001, profondeurMs / 1000);
    (input + DelayC.ar(input, 0.01, temps)) * 0.5
}
