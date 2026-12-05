// Éclaircissez une piste avec une étagère dans les aigus.
// @range hz 2500 10000
// @range gainDb -9 9
{ |input, hz, gainDb|
    // Le gain agit au-dessus de la fréquence choisie.
    BHiShelf.ar(input, hz, 1, gainDb)
}
