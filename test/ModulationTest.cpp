#include "../dsp/Preset.h"
#include <iostream>
using namespace timox::scfx;
#define CHECK(v) do { if(!(v)) {std::cerr<<"Failure at "<<__LINE__<<std::endl;return 1;} } while(false)
int main(){
    Preset p,q;
    const auto legacy=p.encode();
    p.modulation.routes[16]={Envelope,200,0,0,0};
    p.modulation.routes[0]={Sequence,0,0,0,0};
    p.modulation.steps[0]=4;
    p.macros[15]=0.5f;
    auto bytes=p.encode();
    CHECK(q.decode(bytes) && q.encode()==bytes);
    bytes[bytes.find("MOD1")+4]=static_cast<char>(SourceCount);
    CHECK(!q.decode(bytes));
    CHECK(q.decode(legacy) && q.encode()==legacy);
    ModExchange bus;
    Modulation mod;
    unsigned revision=0;
    bus.publish(p.modulation);bus.read(revision,mod);
    Modulator dsp;
    ModValues base{};
    base.fill(0.5f);
    float clock[]={120,0,1};
    std::array<std::array<float,64>,2> dry{};
    dry[1].fill(-0.2f);
    auto result=dsp.process(mod,dry,48000,clock,base);
    CHECK(result[0]==0 && result[16]==1 && result[1]==base[1]);
    clock[1]=1.f/16;
    CHECK(dsp.process(mod,dry,48000,clock,base)[0]==base[0]);
    CHECK(dsp.process({},dry,48000,clock,base)==base);
    for(unsigned i=0;i<targetCount;++i) mod.routes[i]={Sine,150,0,0,0};
    clock[1]=0.5f;
    for(float v:dsp.process(mod,dry,48000,clock,base)) CHECK(v==1);
    for(unsigned s=1;s<SourceCount;++s) {
        mod.routes[3]={uint8_t(s),0,1,1,2};
        float minimum=1;
        clock[2]=0;
        for(int i=0;i<800;++i) {
            for(int j=0;j<64;++j) dry[0][j]=i<100 ? 0.f : 0.4f*std::sin((i*64+j)*0.057596f);
            float v=dsp.process(mod,dry,48000,clock,base)[3];
            CHECK(v>=0 && v<=0.5f);
            minimum=std::min(v,minimum);
        }
        CHECK(minimum<0.49f);
    }
}
