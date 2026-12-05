// Abaissez la coupure pour retirer progressivement les aigus.
// @range hz 60 12000
// @range largeur 0.4 1
{ |input, hz, largeur|
    // Le filtre à quatre pôles coupe plus fortement au-dessus de la fréquence choisie.
    BLowPass4.ar(input, hz, largeur)
}
