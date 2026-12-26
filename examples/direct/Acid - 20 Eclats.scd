// Redistribution aléatoire des bandes à chaque pas. Augmentez distance pour disperser les aigus.
// @range bpm 60 220
// @range sync 0 1
// @range pulses 1 16
// @range quantite 0.1 1
// @range distance 0.01 0.8
// @range flou 0 8
// @range drive 1 28
// @range niveau 0 0.8
// @values 140 1 8 0.9 0.16 1 10 0.42
{ |input, bpm, sync, pulses, quantite, distance, flou, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var trigger = HPZ1.kr((phase * pulses.round).floor).abs > 0;

    var y = input.collect { |channel|
        var chain = FFT(LocalBuf(1024), channel);
        IFFT(PV_MagSmear(PV_BinScramble(chain, quantite, distance, trigger), flou.round)) * drive
    };
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
