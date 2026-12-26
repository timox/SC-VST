// Filtre acid à seize pas. Montez resonance puis balayez base sur une basse.
// @range bpm 60 220
// @range sync 0 1
// @range base 70 1500
// @range resonance 0.1 0.95
// @range drive 1 24
// @range octaves 1 5
// @range decay 1 12
// @range niveau 0 0.8
// @values 140 1 180 0.82 7 4 5 0.42
{ |input, bpm, sync, base, resonance, drive, octaves, decay, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var step = phase * 16;
    var accent = Select.kr(step.floor, [1,0.2,0.6,0.9, 0.3,0.8,0.2,0.5, 1,0.1,0.7,0.4, 0.85,0.3,0.5,0.9]);
    var env = (step.frac.neg * decay).exp * accent;
    var freq = (base * (2 ** (env * octaves))).clip(60, 12000).lag(0.006);
    var grain = (input * drive.lag(0.02)).tanh;
    var y = RLPF.ar(grain, freq, (1 - resonance).lag(0.02)) * 1.6;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
