// Ecoutez les plateaux aux deux extremites du curseur : le retard y reste fixe.
{ |input, commande|
    // Avant clip : de 0 à 14 ms. Au centre, la valeur vaut 7 ms.
    var demande = commande * 0.014;
    // 2 ms devient 4 ms, 7 ms reste 7 ms, 12 ms devient 10 ms.
    var secondes = demande.clip(0.004, 0.010);
    var retard = DelayC.ar(input, 0.010, secondes);
    (input + retard) * 0.5
}
