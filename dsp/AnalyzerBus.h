#pragma once
#include "SoundChange.h"
#include <array>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace timox::scfx {
// One page per login, shared by separate VST3 modules, including bridged hosts.
// The data word holds all seven measures atomically. No audio is stored here.
class AnalyzerBus {
    using Word=std::atomic<uint64_t>;
    static_assert(Word::is_always_lock_free && sizeof(Word)==8);
    struct alignas(64) Channel {
        Word lease, sequence, data, changes;
        std::atomic<float> bands[12], rms, peak, width;
    };
    static_assert(std::atomic<float>::is_always_lock_free);
    struct Page { Word serial; Channel channels[analyzerCount]; };
    Page* page=nullptr;
    uint32_t token=0;
    unsigned current=0;
#ifdef _WIN32
    HANDLE file=nullptr;
#endif
    static uint32_t now() noexcept {
        using namespace std::chrono;
        return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }
    static bool fresh(uint64_t lease,uint32_t time) noexcept {
        return lease && uint32_t(time-uint32_t(lease))<=300;
    }
public:
    AnalyzerBus(const AnalyzerBus&)=delete;
    AnalyzerBus& operator=(const AnalyzerBus&)=delete;
    AnalyzerBus() {
#ifdef _WIN32
        file=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Page),
                                L"Local\\Timox-SC-Analyzer-v2");
        if(file) page=static_cast<Page*>(MapViewOfFile(file,FILE_MAP_ALL_ACCESS,0,0,sizeof(Page)));
#else
        auto name="/tmp/timox-sc-analyzer-v2-"+std::to_string(geteuid());
        int fd=open(name.c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0) return;
        struct stat st{};
        if(fstat(fd,&st)==0 && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
           !(st.st_mode&0077) && st.st_nlink==1 &&
           (st.st_size==sizeof(Page) || (st.st_size==0 && ftruncate(fd,sizeof(Page))==0))) {
            void* ptr=mmap(nullptr,sizeof(Page),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
            if(ptr!=MAP_FAILED) page=static_cast<Page*>(ptr);
        }
        close(fd);
#endif
        if(page) token=uint32_t(page->serial.fetch_add(1)%0xfffffffeu)+1;
    }
    ~AnalyzerBus() {
        release();
#ifdef _WIN32
        if(page) UnmapViewOfFile(page);
        if(file) CloseHandle(file);
#else
        if(page) munmap(page,sizeof(Page));
#endif
    }
    bool ready() const noexcept {return page!=nullptr;}
    void release() noexcept {
        if(!current) return;
        auto& ch=page->channels[current-1];
        auto prev=ch.lease.load();
        if((prev>>32)==token) ch.lease.compare_exchange_strong(prev,0);
        current=0;
    }
    bool publish(unsigned bus,const Features& v,const Spectrum& spec={}) noexcept {
        if(current!=bus) release();
        if(!page || !bus || bus>analyzerCount) return false;
        auto& ch=page->channels[bus-1];
        auto prev=ch.lease.load();
        const auto time=now();
        if((prev>>32)!=token && fresh(prev,time)) return false;
        uint64_t bits=uint64_t(token&255)<<56;
        for(unsigned i=1;i<=7;++i) {
            const float x=std::isfinite(v[i])?std::clamp(v[i],0.f,1.f):0.f;
            bits|=uint64_t(x*255.f+0.5f)<<(8*(i-1));
        }
        if(!ch.lease.compare_exchange_strong(prev,(uint64_t(token)<<32)|time)) return false;
        uint64_t changes=0;
        for(unsigned i=11;i<19;++i) {
            float x=std::isfinite(v[i])?std::clamp(v[i],0.f,1.f):0.f;
            changes|=uint64_t(x*255.f+0.5f)<<(8*(i-11));
        }
        const auto seq=ch.sequence.load()|1;
        ch.sequence.store(seq);
        ch.data.store(bits);
        ch.changes.store(changes);
        for(unsigned i=0;i<12;++i) ch.bands[i].store(spec.bands[i],std::memory_order_relaxed);
        ch.rms.store(spec.rms,std::memory_order_relaxed);
        ch.peak.store(spec.peak,std::memory_order_relaxed);
        ch.width.store(spec.width,std::memory_order_relaxed);
        ch.sequence.store(seq+1);
        current=bus;
        return true;
    }
    bool read(unsigned bus,Features& v,Spectrum* spectrum=nullptr) const noexcept {
        v={};
        if(!page || !bus || bus>analyzerCount) return false;
        const auto& ch=page->channels[bus-1];
        auto lease=ch.lease.load();
        const auto seq=ch.sequence.load();
        if(seq&1) return false;
        auto bits=ch.data.load();
        auto changes=ch.changes.load();
        if(!fresh(lease,now()) || ((lease>>32)&255)!=(bits>>56) || (ch.lease.load()>>32)!=(lease>>32)) return false;
        if(spectrum) {
            for(unsigned i=0;i<12;++i) spectrum->bands[i]=ch.bands[i].load(std::memory_order_relaxed);
            spectrum->rms=ch.rms.load(std::memory_order_relaxed);
            spectrum->peak=ch.peak.load(std::memory_order_relaxed);
            spectrum->width=ch.width.load(std::memory_order_relaxed);
        }
        if(ch.sequence.load()!=seq) return false;
        for(unsigned i=11;i<19;++i) v[i]=float((changes>>(8*(i-11)))&255)/255.f;
        for(unsigned i=1;i<=7;++i) v[i]=float((bits>>(8*(i-1)))&255)/255.f;
        return true;
    }
};
}
