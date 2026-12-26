// Découpe stéréo en doubles croches. Ouvrez largeur pour prolonger les impacts.
// @range bpm 60 220
// @range sync 0 1
// @range largeur 0.1 0.95
// @range profondeur 0 1
// @range releaseMs 3 120
// @range stereo 0 1
// @range drive 1 14
// @range niveau 0 0.8
// @values 140 1 0.48 1 18 0.65 5 0.42
{ |input, bpm, sync, largeur, profondeur, releaseMs, stereo, drive, niveau|
    var host = In.kr(16, 3);
    var auto = (sync >= 0.5) * (host[0] > 0);
    var tempo = Select.kr(auto, [bpm, host[0]]).clip(40, 300);
    var free = Phasor.kr(0, ControlDur.ir * tempo / 240, 0, 1);
    var phase = Select.kr(auto * host[2], [free, host[1]]);
    var step = phase * 16;
    var pattern = [1,0,0.8,0.4, 0,1,0.5,0, 1,0.3,0,1, 0.5,0,1,0.7];
    var left = Select.kr(step.floor, pattern);
    var right = Select.kr(step.floor, pattern.rotate(3));
    var rhythm = [left, left + ((right - left) * stereo)] * (step.frac < largeur);
    var gate = (1 - profondeur) + (rhythm * profondeur);
    var y = (input * drive.lag(0.02)).tanh * gate.lagud(0.002, releaseMs * 0.001) * 1.8;
    LeakDC.ar(y).tanh * niveau.lag(0.02)
}
