// Étirement spectral et décalage des bandes. Balayez facteur pour changer la taille du son.
// @range bpm 60 220
// @range sync 0 1
// @range facteur 0.5 2
// @range decalage 0 28
// @range cycles 1 12
// @range excursion 0.05 0.9
// @range drive 1 24
// @range niveau 0 0.8
// @values 140 1 1.35 5 3 0.48 9 0.42
{ |input, bpm, sync, facteur, decalage, cycles, excursion, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var wave = (phase * cycles.round * 2pi).sin;
    var ratio = (facteur + (wave * excursion)).clip(0.35, 3);

    var y = input.collect { |channel|
        var chain = FFT(LocalBuf(1024), channel);
        IFFT(PV_BinShift(chain, ratio, decalage)) * drive
    };
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
