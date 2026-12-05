// Augmentez la saturation en compensant le niveau de sortie.
// @range drive 1 8
{ |input, drive|
    // La borne de drive garantit un facteur de compensation positif.
    (input * drive).tanh / drive.sqrt
}
