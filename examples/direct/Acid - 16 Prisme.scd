// Transposition granulaire par paliers. Montez dispersion pour éclater les grains.
// @range bpm 60 220
// @range sync 0 1
// @range grave 0.35 1
// @range aigu 1 2.8
// @range dispersion 0 0.25
// @range cycles 1 8
// @range drive 1 18
// @range niveau 0 0.8
// @values 140 1 0.5 1.75 0.055 2 7 0.42
{ |input, bpm, sync, grave, aigu, dispersion, cycles, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pos = (phase * cycles.round).frac;
    var ratio = Select.kr(pos * 4, [grave, aigu, grave, 1]).lag(0.009);
    var y = PitchShift.ar(input, 0.075, ratio, dispersion, dispersion * 0.24) * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
