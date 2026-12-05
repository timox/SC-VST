// Repliez les crêtes au lieu de les aplatir.
// @range drive 1 5
// @range seuil 0.2 1
{ |input, drive, seuil|
    // fold renvoie le signal dans la plage par réflexion.
    (input * drive).fold2(seuil)
}
