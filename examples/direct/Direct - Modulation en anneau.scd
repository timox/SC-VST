// Ajoutez des bandes latérales métalliques.
// @range porteuseHz 20 900
// @range melange 0 1
{ |input, porteuseHz, melange|
    // L’oscillateur multiplie le signal audio puis le mélange dose l’effet.
    var module = input * SinOsc.ar(porteuseHz);
    (input * (1 - melange)) + (module * melange)
}
