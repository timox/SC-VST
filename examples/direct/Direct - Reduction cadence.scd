// Maintenez les échantillons entre deux impulsions.
// @range cadenceHz 500 16000
{ |input, cadenceHz|
    // Latch conserve la dernière valeur reçue au moment de chaque impulsion.
    Latch.ar(input, Impulse.ar(cadenceHz))
}
