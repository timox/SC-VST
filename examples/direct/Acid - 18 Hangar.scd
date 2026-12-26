// Réverbération stéréo pompée à chaque temps. Allongez remontee pour accentuer le creux.
// @range bpm 60 220
// @range sync 0 1
// @range taille 0.2 1
// @range sombre 0 1
// @range cycles 1 12
// @range remontee 0.05 0.95
// @range drive 1 24
// @range niveau 0 0.8
// @values 140 1 0.93 0.28 4 0.66 10 0.42
{ |input, bpm, sync, taille, sombre, cycles, remontee, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var room = FreeVerb2.ar(input[0], input[1], 1, taille, sombre);
    var pump = ((phase * cycles.round).frac / remontee).min(1).squared.lag(0.01);
    var y = room * pump * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
