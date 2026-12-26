#include "../dsp/AnalyzerBus.h"
#include "../dsp/Preset.h"
#include <iostream>
using namespace timox::scfx;
#define CHECK(v) do { if(!(v)) {std::cerr<<"Failure at "<<__LINE__<<std::endl;return 1;} } while(false)
int main(){
    AnalyzerBus a,b,receiver;
    CHECK(a.ready() && b.ready() && receiver.ready());
    Features values{};
    values[Bass]=0.5f;values[Transient]=1;
    CHECK(a.publish(7,values));
    CHECK(!b.publish(7,{}));
    Features other{};other[Envelope]=0.8f;
    CHECK(b.publish(8,other));
    BusValues external{};
    CHECK(receiver.read(7,external[7]) && receiver.read(8,external[8]));
    CHECK(external[7][Transient]==1 && external[8][Bass]==0);
    Preset p,q;
    p.modulation.routes[16]={Bass,200,0,0,0};
    p.modulation.routes[0]={Envelope,0,0,0,0};
    p.modulation.bus[16]=7;p.modulation.bus[0]=8;
    auto bytes=p.encode();
    CHECK(bytes.find("MOD2")!=bytes.npos && q.decode(bytes) && q.encode()==bytes);
    bytes.back()=9;
    CHECK(!q.decode(bytes));
    Modulator dsp;
    ModValues base{};
    base[0]=1;
    float clock[]={120,0,1};
    std::array<std::array<float,64>,2> dry{};
    auto result=dsp.process(q.modulation,dry,48000,clock,base,&external);
    CHECK(std::abs(result[16]-0.5f)<0.004 && std::abs(result[0]-0.2f)<0.004);
    a.release();b.release();
    CHECK(!receiver.read(7,external[7]) && !receiver.read(8,external[8]));
    CHECK(dsp.process(q.modulation,dry,48000,clock,base,&external)==base);
    CHECK(b.publish(7,values));
    CHECK(a.publish(8,values));
}
