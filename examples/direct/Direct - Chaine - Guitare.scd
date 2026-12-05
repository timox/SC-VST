// Guitare : saturation -> tremolo -> retard stereo.
// @range drive 1 6
// @range vitesse 1 9
// @range profondeur 0.1 0.9
// @range retard 0.004 0.010
{ |input, drive, vitesse, profondeur, retard|
    var grain = (input * drive).tanh / drive.sqrt;
    var pulse = grain * SinOsc.kr(vitesse).range(1 - profondeur, 1);
    // Canal gauche fixe a 4 ms, canal droit reglable entre 4 et 10 ms.
    var double = DelayL.ar(pulse, 0.010, [0.004, retard.clip(0.004, 0.010)]);
    (pulse * 0.65) + (double * 0.35)
}
