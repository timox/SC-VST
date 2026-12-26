// Écho pointé saturé. Temps en doubles croches, queue en secondes.
// @range bpm 60 220
// @range sync 0 1
// @range temps 1 8
// @range queue 0.2 6
// @range drive 1 15
// @range balayage 1 8
// @range base 120 2500
// @range niveau 0 0.8
// @values 140 1 3 2.4 6 2 450 0.42
{ |input, bpm, sync, temps, queue, drive, balayage, base, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var duration = (temps.round * 15 / tempo).lag(0.04);
    var sweep = ((phase * balayage.round * 2pi).sin + 1) * 0.5;
    var freq = (base * (1 + (sweep * 6))).min(12000).lag(0.01);
    var echo = CombC.ar((input * drive.lag(0.01)).tanh, 3.1, duration, queue.lag(0.04));
    var y = RLPF.ar((input * 0.6) + echo, freq, 0.21);
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
