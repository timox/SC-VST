// Passez du mono à une stéréo élargie.
// @range largeur 0 1.5
{ |input, largeur|
    // La somme forme le centre et la différence forme les côtés.
    var centre = (input[0] + input[1]) * 0.5;
    var cote = (input[0] - input[1]) * 0.5 * largeur;
    [centre + cote, centre - cote]
}
