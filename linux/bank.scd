(
var root = thisProcess.argv[0];
try {
    thisProcess.argv[1].asInteger.do { |i|
        var fx = thisProcess.interpreter.executeFile(root +/+ (i.asString ++ ".scd"));
        if(fx.isKindOf(Function).not) { Error("Invalid formula " ++ i).throw };
        SynthDef(("fx" ++ i).asSymbol, {
            var input = In.ar(2, 2);
            Out.ar(0, fx.valueArray([input] ++ In.kr(0, 16)).asArray.wrapExtend(2).keep(2));
        }).writeDefFile(root);
    };
    0.exit;
} { |err| err.reportError; 1.exit };
)
