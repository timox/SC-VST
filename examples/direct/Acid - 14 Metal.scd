// Résonances métalliques percussives. Faites varier le rapport inharmonique.
// @range bpm 60 220
// @range sync 0 1
// @range freq 80 1000
// @range rapport 1.1 4
// @range decay 0.015 0.5
// @range pulses 2 16
// @range drive 0.2 8
// @range niveau 0 0.8
// @values 140 1 285 2.71 0.09 8 1.2 0.42
{ |input, bpm, sync, freq, rapport, decay, pulses, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var hit = ((phase * pulses.round).frac * -14).exp.lag(0.002);
    var excite = HPF.ar(input, 80) * hit;
    var a = Ringz.ar(excite, freq.lag(0.01), decay);
    var b = Ringz.ar(excite, (freq * rapport).lag(0.01), decay * 0.6);
    var y = (a + (b * 0.65)) * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
