// Fixez le plafond en décibels.
// @range plafondDb -18 -0.5
{ |input, plafondDb|
    // La fenêtre du limiteur est fixée à la création. Elle ajoute du retard au signal.
    Limiter.ar(input, plafondDb.dbamp, 0.01)
}
