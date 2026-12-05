// Retirez une bande étroite de la piste.
// @range centre 120 4000
// @range largeur 0.05 0.6
{ |input, centre, largeur|
    // Le signal autour de centre est atténué, le reste passe.
    BRF.ar(input, centre, largeur)
}
