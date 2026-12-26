// Répète une tranche de la piste par temps. Réglez divisions sur 4 ou 8.
// @range bpm 60 220
// @range sync 0 1
// @range divisions 2 8
// @range longueur 0.15 1
// @range accent 0 1
// @range drive 1 12
// @range filtre 500 14000
// @range niveau 0 0.8
// @values 140 1 4 0.86 0.55 4 7300 0.42
{ |input, bpm, sync, divisions, longueur, accent, drive, filtre, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var n = divisions.round;
    var pos = (phase * 4).frac * n;
    var slice = 60 / tempo / n;
    var tap = DelayC.ar(input, 1.6, (pos.floor + 1) * slice);
    var gate = (pos.frac < longueur).lagud(0.002, 0.004);
    var gain = 1 - (accent * pos.floor / n);
    var y = LPF.ar(tap, filtre.lag(0.01)) * gate * gain * drive.lag(0.02);
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
