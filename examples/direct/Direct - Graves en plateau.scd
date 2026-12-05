// Renforcez ou atténuez le bas du spectre.
// @range hz 50 350
// @range gainDb -9 9
{ |input, hz, gainDb|
    // Le gain est exprimé en décibels. Zéro donne une réponse plate.
    BLowShelf.ar(input, hz, 1, gainDb)
}
