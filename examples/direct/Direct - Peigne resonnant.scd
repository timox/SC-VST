// Accordez une résonance sur une percussion courte.
// @range noteHz 60 900
// @range decroissance 0.05 1.2
{ |input, noteHz, decroissance|
    // La durée du retard est la période de la note. Sa fréquence minimale exclut zéro.
    var periode = 1 / noteHz;
    (input * 0.7) + (CombL.ar(input, 0.02, periode, decroissance) * 0.2)
}
