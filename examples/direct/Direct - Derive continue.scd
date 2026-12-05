// Retirez les composantes très lentes après une saturation asymétrique.
// @range decalage 0 0.5
// @range drive 1 4
{ |input, decalage, drive|
    // Le décalage introduit une asymétrie. LeakDC élimine ensuite la composante continue.
    var sature = ((input + decalage) * drive).tanh;
    LeakDC.ar(sature)
}
