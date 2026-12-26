// Modulation en anneau par pas avec réduction de fréquence. Essayez sur une voix.
// @range bpm 60 220
// @range sync 0 1
// @range porteuse 25 700
// @range octaves 0 4
// @range grain 600 18000
// @range drive 1 20
// @range stereo 0 15
// @range niveau 0 0.8
// @values 140 1 87 2 3800 8 4 0.42
{ |input, bpm, sync, porteuse, octaves, grain, drive, stereo, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pattern = Select.kr((phase * 8).floor, [0,1,0.5,0.25, 0.75,0,0.5,1]);
    var freq = (porteuse * (2 ** (pattern * octaves))).lag(0.005);
    var ring = SinOsc.ar([freq, freq + stereo]);
    var y = Latch.ar(input * ring, Impulse.ar(grain.lag(0.01))) * drive.lag(0.02);
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
