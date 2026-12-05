// Dosez une pièce courte ou une ambiance plus ample.
// @range melange 0 0.65
// @range taille 0.1 0.95
// @range absorption 0 1
{ |input, melange, taille, absorption|
    // L’absorption amortit les aigus de la réverbération.
    FreeVerb.ar(input, melange, taille, absorption)
}
