// Montez la profondeur pour entendre un retard balaye qui reste entre 4 et 10 ms.
{ |input, profondeur|
    // Un oscillateur lent déplace le retard autour de 7 ms.
    var demande = 0.007 + (SinOsc.kr(0.5) * profondeur * 0.006);
    // La borne s'applique après la modulation, à chaque calcul.
    var secondes = demande.clip(0.004, 0.010);
    var retard = DelayC.ar(input, 0.010, secondes);
    (input + retard) * 0.5
}
