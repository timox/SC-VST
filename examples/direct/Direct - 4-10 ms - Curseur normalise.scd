// Balayez un délai court avec le premier curseur, même sur les anciennes versions de Direct.
{ |input, commande|
    // Le curseur 0 / 0.5 / 1 devient 4 / 7 / 10 ms.
    var secondes = commande.linlin(0, 1, 0.004, 0.010);
    var retard = DelayC.ar(input, 0.010, secondes);
    // Mélanger les deux signaux rend le changement de timbre audible.
    (input + retard) * 0.5
}
