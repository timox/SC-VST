// Le curseur duree regle directement le retard en secondes dans Direct avec @range.
// @range duree 0.004 0.010
{ |input, duree|
    var retard = DelayC.ar(input, 0.010, duree);
    (input + retard) * 0.5
}
