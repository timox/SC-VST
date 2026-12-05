// Isolez les médiums pour obtenir une couleur de téléphone.
// @range centre 500 3200
// @range largeur 0.2 1
{ |input, centre, largeur|
    // La fréquence centrale choisit la bande que laisse passer le filtre.
    BPF.ar(input, centre, largeur)
}
