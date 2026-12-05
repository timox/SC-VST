// Dub : saturation -> echo -> filtre passe-bas.
// @range drive 1 5
// @range retard 0.08 0.48
// @range coupure 700 8500
{ |input, drive, retard, coupure|
    var grain = (input * drive).tanh / drive.sqrt;
    var echo = CombL.ar(grain, 0.5, retard, 1.2);
    // Le passe-bas colore le son direct et ses repetitions.
    LPF.ar((grain * 0.7) + (echo * 0.3), coupure)
}
