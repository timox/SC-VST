// Le curseur diviseur va de 1 à 4. À gauche, le niveau est inchangé.
// @range diviseur 1 4
{ |input, diviseur|
    // Le dénominateur est toujours positif, même au minimum du curseur.
    var sortie = input / diviseur;
    sortie
}
