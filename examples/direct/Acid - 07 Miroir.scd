// Lecture inversée par tranches. Réduisez tranches pour allonger les retours.
// @range bpm 60 220
// @range sync 0 1
// @range tranches 4 16
// @range vitesse 0.3 2
// @range bord 0.02 0.35
// @range filtre 500 15000
// @range drive 1 12
// @range niveau 0 0.8
// @values 140 1 8 1 0.09 8900 5 0.42
{ |input, bpm, sync, tranches, vitesse, bord, filtre, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pos = (phase * tranches.round).frac;
    var delay = 0.005 + (pos * (1 + vitesse) * 240 / tempo / tranches.round);
    var env = (pos.min(1 - pos) / bord).clip(0, 1);
    var y = LPF.ar(DelayC.ar(input, 4.6, delay), filtre.lag(0.01)) * env * drive.lag(0.01);
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
