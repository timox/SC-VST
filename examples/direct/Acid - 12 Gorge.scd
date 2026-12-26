// Deux formants glissent en opposition. Modifiez bouche pour changer la voyelle.
// @range bpm 60 220
// @range sync 0 1
// @range bouche 0.5 2
// @range cycles 1 12
// @range largeur 0.04 0.55
// @range glisse 0.002 0.1
// @range drive 2 32
// @range niveau 0 0.8
// @values 140 1 1 4 0.2 0.02 14 0.42
{ |input, bpm, sync, bouche, cycles, largeur, glisse, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var v = Select.kr((phase * cycles.round * 2).frac * 4, [0.1,1,0,0.65]).lag(glisse);
    var src = (input * drive).tanh;
    var a = BPF.ar(src, ((300 + (v * 560)) * bouche).lag(0.01), largeur);
    var b = BPF.ar(src, ((2400 - (v * 1450)) * bouche).lag(0.01), largeur);
    var y = (a + b) * 4;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
