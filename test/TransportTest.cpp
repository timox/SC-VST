#include "../direct/Transport.h"
#include <limits>
using namespace timox::scfx;
int main() {
    float bus[3];
    Transport{}.write(bus,0,48000);
    if (bus[0] || bus[1] || bus[2]) return 1;
    Transport{140}.write(bus,0,48000);
    if (bus[0]!=140 || bus[1] || bus[2]) return 2;
    Transport{120,-1,true}.write(bus,0,48000);
    if (bus[1]!=0.75f || bus[2]!=1) return 3;
    Transport{120,3.5,true}.write(bus,12000,48000);
    if (bus[1]!=0 || bus[2]!=1) return 4;
    Transport{std::numeric_limits<double>::quiet_NaN(),1,true}.write(bus,0,48000);
    if (bus[0] || bus[1] || bus[2]) return 5;
    Transport{120,0,true}.write(bus,64,48000);
    if (std::abs(bus[1]-64./96000)>1e-8) return 6;
}
