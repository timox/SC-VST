// Déplacez toutes les fréquences du même nombre de hertz.
// @range decalageHz -300 300
{ |input, decalageHz|
    // Contrairement à la transposition, ce décalage modifie les rapports harmoniques.
    FreqShift.ar(input, decalageHz)
}
