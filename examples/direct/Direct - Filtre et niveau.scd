// Balayez la fréquence puis ajustez le niveau du filtre.
// @range frequence 100 12000
// @range gain 0 1
{ |input, frequence, gain|
    // Déclarez les variables locales au début de la fonction.
    var filtre = LPF.ar(input, frequence);
    // La dernière expression renvoie le signal stéréo.
    filtre * gain
}
