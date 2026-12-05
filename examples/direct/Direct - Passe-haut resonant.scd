// Amincissez une boucle de batterie en remontant la coupure.
// @range hz 30 1800
// @range largeur 0.35 1
{ |input, hz, largeur|
    // Une largeur plus petite accentue la zone de coupure.
    RHPF.ar(input, hz, largeur)
}
