// Décalage fréquentiel en hertz. Écartez les deux canaux avec stereo.
// @range bpm 60 220
// @range sync 0 1
// @range centre -500 500
// @range excursion 30 1600
// @range cycles 1 12
// @range stereo 0 1
// @range drive 1 15
// @range niveau 0 0.8
// @values 140 1 87 320 3 0.72 6 0.42
{ |input, bpm, sync, centre, excursion, cycles, stereo, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var wave = (phase * cycles.round * 2pi).sin;
    var shift = (centre + (wave * excursion * [1, 1 - (2 * stereo)])).lag(0.005);
    var y = FreqShift.ar(input, shift) * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
