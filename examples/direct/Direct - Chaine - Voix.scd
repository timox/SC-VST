// Voix : coupe-bas -> compression -> reverberation courte.
// @range coupe 60 180
// @range seuilDb -30 -8
// @range espace 0.02 0.35
{ |input, coupe, seuilDb, espace|
    var propre = HPF.ar(input, coupe);
    // Le compresseur ecoute la voix deja filtree.
    var stable = Compander.ar(propre, propre, seuilDb.dbamp, 1, 0.35, 0.01, 0.12);
    FreeVerb.ar(stable, espace, 0.45, 0.6)
}
