// Wavefolding pulsé. Montez plis pour transformer une basse en timbre métallique.
// @range bpm 60 220
// @range sync 0 1
// @range plis 1 35
// @range pulses 1 16
// @range modulation 0 1
// @range resonance 0.1 0.9
// @range filtre 300 8000
// @range niveau 0 0.8
// @values 140 1 13 8 0.85 0.62 2600 0.42
{ |input, bpm, sync, plis, pulses, modulation, resonance, filtre, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var wave = ((phase * pulses.round * 2pi).cos + 1) * 0.5;
    var amount = (plis * (1 - (wave * modulation))).lag(0.003);
    var folded = (input * amount).fold2(0.65);
    var y = RLPF.ar(folded, filtre.lag(0.01), (1 - resonance).lag(0.01)) * 2;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
