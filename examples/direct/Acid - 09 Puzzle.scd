// Découpe huit tranches et permute les fragments de la piste. Essayez sur des percussions.
// @range bpm 60 220
// @range sync 0 1
// @range cycles 2 6
// @range ordre 0 2
// @range largeur 0.2 1
// @range accent 0 1
// @range drive 1 12
// @range niveau 0 0.8
// @values 140 1 2 1 0.89 0.6 6 0.42
{ |input, bpm, sync, cycles, ordre, largeur, accent, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var pos = (phase * cycles.round).frac * 8;
    var index = pos.floor;
    var offset = Select.kr(ordre.round, [Select.kr(index,[0,1,2,1,0,3,2,5]), Select.kr(index,[0,0,2,3,1,4,0,6]), Select.kr(index,[1,3,0,1,5,0,4,7])]);
    var tap = (offset + 1) * 30 / cycles.round / tempo;
    var gate = (pos.frac < largeur).lagud(0.001, 0.004) * (pos.frac.min(1 - pos.frac) * 22).min(1);
    var y = DelayC.ar(input, 3.1, tap) * gate * (1 - (accent * (index % 2))) * drive;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
