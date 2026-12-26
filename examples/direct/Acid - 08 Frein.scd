// Arrêt de bande périodique. Augmentez chute pour aller jusqu’au ralenti complet.
// @range bpm 60 220
// @range sync 0 1
// @range cycles 2 8
// @range chute 0.2 1
// @range debut 0 0.75
// @range ombre 0 1
// @range drive 1 12
// @range niveau 0 0.8
// @values 140 1 4 1 0.25 0.8 5 0.42
{ |input, bpm, sync, cycles, chute, debut, ombre, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pos = (phase * cycles.round).frac;
    var ramp = (pos - debut).max(0) / (1 - debut);
    var tap = 0.004 + (ramp.squared * (1 - debut) * chute * 120 / cycles.round / tempo);
    var env = (pos.min(1 - pos) * 19).clip(0, 1);
    var y = LPF.ar(DelayC.ar(input, 1.6, tap), 12000 - (11500 * ombre * ramp)) * env * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
