// Comprimez les crêtes en réglant le seuil et le ratio.
// @range seuilDb -40 -3
// @range ratio 1 12
{ |input, seuilDb, ratio|
    // Le seuil est converti en amplitude. Le ratio, au minimum de 1, sert de diviseur.
    Compander.ar(input, input, seuilDb.dbamp, 1, 1 / ratio, 0.01, 0.15)
}
