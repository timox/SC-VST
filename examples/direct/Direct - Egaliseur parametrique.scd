// Balayez le médium pour trouver une zone à corriger.
// @range centre 250 5000
// @range largeur 0.15 1.5
// @range gainDb -12 12
{ |input, centre, largeur, gainDb|
    // La largeur règle la portion du spectre affectée par le gain.
    BPeakEQ.ar(input, centre, largeur, gainDb)
}
