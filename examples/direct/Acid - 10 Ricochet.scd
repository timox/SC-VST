// Trois échos croisés. Réglez pas en doubles croches et ouvrez le panoramique.
// @range bpm 60 220
// @range sync 0 1
// @range pas 1 4
// @range panoramique 0 1
// @range retour 0.2 0.95
// @range filtre 400 13000
// @range drive 1 12
// @range niveau 0 0.8
// @values 140 1 1 0.93 0.74 5100 5 0.42
{ |input, bpm, sync, pas, panoramique, retour, filtre, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var beat = (15 * pas.round / tempo).lag(0.03);
    var src = LPF.ar(input, filtre.lag(0.01));
    var a = DelayC.ar(src, 1.6, beat);
    var b = DelayC.ar(src.reverse, 3.1, beat * 2);
    var c = DelayC.ar(src, 4.6, beat * 3);
    var pan = ((phase * 4 * 2pi).sin * panoramique).lag(0.004);
    var y = ((a * [1 + pan, 1 - pan]) + (b * retour * [1 - pan, 1 + pan]) + (c * retour.squared)) * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
