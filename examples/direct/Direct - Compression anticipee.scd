// Comparez la compression avec une entrée audio légèrement retardée.
// @range seuilDb -36 -3
// @range attaqueMs 1 40
{ |input, seuilDb, attaqueMs|
    // Le détecteur écoute la piste directe pendant que le signal à traiter est retardé.
    var attaque = attaqueMs / 1000;
    var retard = DelayN.ar(input, 0.04, attaque);
    Compander.ar(retard, input, seuilDb.dbamp, 1, 0.25, attaque, 0.12)
}
