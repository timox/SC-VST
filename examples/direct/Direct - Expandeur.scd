// Atténuez les sons faibles sous le seuil.
// @range seuilDb -60 -15
// @range pente 1 4
{ |input, seuilDb, pente|
    // La pente agit sous le seuil, les sons forts restent à gain unitaire.
    Compander.ar(input, input, seuilDb.dbamp, pente, 1, 0.005, 0.1)
}
