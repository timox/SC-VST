// Étalez les transitoires avec un filtre passe-tout.
// @range tempsMs 3 55
// @range decroissance 0.03 0.6
{ |input, tempsMs, decroissance|
    // Le filtre passe-tout transforme la phase tout en conservant le contenu spectral.
    AllpassC.ar(input, 0.06, tempsMs / 1000, decroissance)
}
