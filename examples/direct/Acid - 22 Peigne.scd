// Fenêtres spectrales mobiles. Réduisez ouverture pour hacher les fréquences.
// @range bpm 60 220
// @range sync 0 1
// @range dents 3 80
// @range ouverture 0.15 0.9
// @range cycles 1 12
// @range flou 0 10
// @range drive 1 30
// @range niveau 0 0.8
// @values 140 1 38 0.46 4 2 12 0.42
{ |input, bpm, sync, dents, ouverture, cycles, flou, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var motion = (phase * cycles.round).frac;

    var y = input.collect { |channel|
        var chain = FFT(LocalBuf(1024), channel);
        IFFT(PV_RectComb(PV_MagSmear(chain, flou.round), dents.round, motion, ouverture)) * drive
    };
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
