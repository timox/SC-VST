// Réduction rythmique de résolution et de fréquence. Baissez bits pour un effet de console cassée.
// @range bpm 60 220
// @range sync 0 1
// @range bits 2 9
// @range horloge 350 7000
// @range cycles 1 12
// @range profondeur 0.1 1
// @range drive 2 24
// @range niveau 0 0.8
// @values 140 1 4 1100 4 0.95 8 0.42
{ |input, bpm, sync, bits, horloge, cycles, profondeur, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var wave = ((phase * cycles.round * 2pi).cos + 1) * 0.5;
    var step = 2 ** (1 - bits.round);
    var rate = (horloge * (1 + (wave * profondeur * 4))).min(19000);
    var src = (input * drive).tanh.round(step);
    var y = Latch.ar(src, Impulse.ar(rate)) * 1.6;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
