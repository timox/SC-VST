// Ouvrez le filtre et écoutez la résonance sur une basse.
// @range hz 80 6000
// @range resonance 0 2.8
{ |input, hz, resonance|
    // La borne haute limite la résonance accessible depuis le curseur.
    MoogFF.ar(input, hz, resonance)
}
