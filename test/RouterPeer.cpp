#include "audio_transport.h"
#include <array>
#include <chrono>
#include <cstdio>

int main() {
    using Mapping = AudioClientMapping;
    auto map=Mapping::CreateClient(1,GetCurrentProcessId(),48000,512);
    if (!map) return 1;
    Mapping::ChannelMask stereo{};
    stereo[0]=3;
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(70);
    while (!map->EngineAttached() && std::chrono::steady_clock::now()<deadline) Sleep(50);
    if (map->SampleRate()!=48000 || map->BlockFrames()!=512 || !map->SetActiveChannels(stereo,stereo)) return 2;
    map->PublishClientRequestedFormat(48000,512);
    map->PublishClientState(Mapping::ClientState::BuffersReady);
    std::array<float,1024> send{},receive{};
    for (size_t i=0;i<send.size();i+=2) {send[i]=0.125f;send[i+1]=-0.25f;}
    unsigned matches=0;
    auto lastHit=std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now()<deadline) {
        map->WaitForClientSignal(25);
        if (!map->AudioGenerationAcknowledged()) continue;
        map->PublishClientState(Mapping::ClientState::Running);
        if (map->ClientOutputAvailable()<1024) map->WriteClientOutput(send.data(),512);
        auto n=map->ReadClientInput(receive.data(),512);
        for (size_t i=0;i<n;++i)
            if (receive[2*i]==-0.375f && receive[2*i+1]==0.25f) {++matches; lastHit=std::chrono::steady_clock::now();}
        if (matches>=5120 && std::chrono::steady_clock::now()-lastHit>std::chrono::seconds(3)) break;
        map->PublishClientExchange(n);
    }
    map->PublishClientState(Mapping::ClientState::Detached);
    std::printf("Peer received %u expected stereo frames.\n",matches);
    return matches>=5120?0:3;
}
