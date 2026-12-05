// Réglez la durée de l’écho en millisecondes et sa présence.
// @range dureeMs 10 300
// @range melange 0 0.6
{ |input, dureeMs, melange|
    // DelayC attend des secondes et réserve au maximum 0,3 seconde.
    var secondes = dureeMs / 1000;
    var echo = DelayC.ar(input, 0.3, secondes);
    // À gauche, seul le son original passe.
    (input * (1 - melange)) + (echo * melange)
}
