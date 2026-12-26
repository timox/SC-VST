// Diffusion spectrale pulsée. Augmentez etendue pour transformer une note en souffle.
// @range bpm 60 220
// @range sync 0 1
// @range etendue 4 70
// @range minimum 1 12
// @range cycles 1 8
// @range courbe 0.3 4
// @range drive 2 40
// @range niveau 0 0.8
// @values 140 1 40 2 4 1.5 16 0.42
{ |input, bpm, sync, etendue, minimum, cycles, courbe, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var wave = ((phase * cycles.round * 2pi).sin + 1) * 0.5;
    var bins = minimum + (etendue * wave.pow(courbe));

    var y = input.collect { |channel|
        var chain = FFT(LocalBuf(1024), channel);
        IFFT(PV_MagSmear(chain, bins.round)) * drive
    };
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
