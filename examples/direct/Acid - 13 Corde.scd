// Déclenche une corde virtuelle avec la piste comme excitation. Essayez sur un beat.
// @range bpm 60 220
// @range sync 0 1
// @range freq 50 600
// @range pulses 2 16
// @range queue 0.05 2
// @range amorti 0.05 0.8
// @range drive 1 32
// @range niveau 0 0.8
// @values 140 1 125 8 0.52 0.25 10 0.42
{ |input, bpm, sync, freq, pulses, queue, amorti, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pos = phase * pulses.round;
    var trigger = HPZ1.kr(pos.floor).abs > 0;
    var period = (1 + (0.5 * (pos.floor % 2))) / freq;
    var y = Pluck.ar(input, trigger, 0.04, period, queue, amorti) * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
