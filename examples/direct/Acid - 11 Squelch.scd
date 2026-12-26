// Filtre en échelle saturé à contretemps. Montez pic progressivement.
// @range bpm 60 220
// @range sync 0 1
// @range base 80 1400
// @range pic 0.4 3.85
// @range balayage 1 5
// @range pulses 1 16
// @range drive 2 30
// @range niveau 0 0.8
// @values 140 1 240 3.35 4 8 12 0.42
{ |input, bpm, sync, base, pic, balayage, pulses, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var motion = ((phase * pulses.round * 2pi).sin * 0.5 + 0.5).squared;
    var freq = (base * (2 ** (motion * balayage))).min(11000).lag(0.006);
    var y = MoogFF.ar((input * drive).tanh, freq, pic.lag(0.02)) * 4;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
