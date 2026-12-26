// Gel périodique du spectre. Augmentez tenue pour prolonger la capture.
// @range bpm 60 220
// @range sync 0 1
// @range pulses 1 12
// @range tenue 0.1 0.9
// @range flou 0 12
// @range rotation 0 0.95
// @range drive 1 22
// @range niveau 0 0.8
// @values 140 1 4 0.74 2 0.12 8 0.42
{ |input, bpm, sync, pulses, tenue, flou, rotation, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pos = ((phase * pulses.round) + rotation).frac;
    var hold = pos > (1 - tenue);

    var y = input.collect { |channel|
        var chain = FFT(LocalBuf(1024), channel);
        IFFT(PV_MagSmear(PV_MagFreeze(chain, hold), flou.round)) * drive
    };
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
