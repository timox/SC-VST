// Écoutez les harmoniques créées par un écrêtage symétrique.
// @range seuil 0.1 1
{ |input, seuil|
    // clip borne directement chaque échantillon entre deux valeurs opposées.
    input.clip(seuil.neg, seuil)
}
