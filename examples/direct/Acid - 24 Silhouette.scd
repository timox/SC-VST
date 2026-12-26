// Isole les pics du spectre et les déplace par sauts. Essayez sur une voix ou un accord.
// @range bpm 60 220
// @range sync 0 1
// @range seuil 0.01 1
// @range cycles 1 8
// @range ecart 1 21
// @range flou 0 6
// @range drive 1 24
// @range niveau 0 0.8
// @values 140 1 0.16 2 9 1 8 0.42
{ |input, bpm, sync, seuil, cycles, ecart, flou, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var shift = Select.kr((phase * cycles.round).frac * 4, [0, ecart, 2, ecart * 0.5]);

    var y = input.collect { |channel|
        var chain = FFT(LocalBuf(1024), channel);
        IFFT(PV_BinShift(PV_MagSmear(PV_LocalMax(chain, seuil), flou.round), 1, shift)) * drive
    };
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
