// Ouvrez le filtre à chaque attaque.
// @range baseHz 120 1500
// @range excursionHz 0 7000
{ |input, baseHz, excursionHz|
    // L’enveloppe est bornée avant d’être convertie en hertz.
    var enveloppe = Amplitude.kr(input, 0.01, 0.18).clip(0, 1);
    LPF.ar(input, baseHz + (enveloppe * excursionHz))
}
