(
var dir = thisProcess.argv[0];
try {
    var fx = thisProcess.interpreter.executeFile(dir +/+ "effect.scd");
    if(fx.isKindOf(Function).not, { Error("Expected { |input| ... }").throw });
    SynthDef(\timoxDirect, {
        var input = In.ar(2, 2);
        Out.ar(0, fx.valueArray([input] ++ In.kr(0, 4)).asArray.wrapExtend(2).keep(2));
    }).writeDefFile(dir);
    0.exit;
} { |err|
    File.use(dir +/+ "error.txt", "w", { |file| file.write(err.errorString) });
    1.exit;
};
)
