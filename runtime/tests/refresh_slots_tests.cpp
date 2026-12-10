#include "host/refresh_slots.h"
#include <cstdlib>
#include <iostream>
#include <vector>

// Refresh slots: a picture goes to the middle of the first refresh interval at or after its time, never two in one
// interval, whichever recent refresh the reference is; 60 pictures a second on a 144 Hz display alternate 2 and 3
// refreshes (never 1 or 4), 30 alternate 4 and 5.
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Refresh slots check failed: "<<what<<'\n';std::exit(1);}}
using Clock=std::chrono::steady_clock;using us=std::chrono::microseconds;
Clock::time_point t(long long micro) {return Clock::time_point(us(micro));}
long long micro(Clock::time_point p) {return std::chrono::duration_cast<us>(p.time_since_epoch()).count();}

// Pictures every `field` us on a display of `period` us; the refresh intervals between successive slots.
std::vector<long long> spacing(long long field,long long period,int pictures,long long reference_jitter) {
    RefreshSlots slots;std::vector<long long> refreshes;long long last=-1;
    for(int i=0;i<pictures;++i) {
        const long long at=100000+i*field;
        // The reference: the last refresh before the picture's time, or one a few periods earlier, or a little off.
        const long long reference=(at/period-(i%3))*period+(i%2?reference_jitter:-reference_jitter);
        const long long slot=micro(slots.take(t(at),t(reference),us(period)));
        if(last>=0)refreshes.push_back((slot-last+period/2)/period);
        last=slot;
    }
    return refreshes;
}
}

int main() {
    const long long p=6944; // 144 Hz.
    {
        RefreshSlots slots;
        check(micro(slots.take(t(1000),t(0),us(p)))==p/2,"a picture before the middle goes to the middle");
        check(micro(slots.take(t(p/2+p+1),t(0),us(p)))==p/2+2*p,"one just past the middle goes to the next one");
        check(micro(slots.take(t(p/2+2*p),t(p*7),us(p)))==p/2+3*p,"the slot just taken is not taken again");
        check(micro(slots.take(t(0),t(p*10),us(p)))==p/2+4*p,"a later reference finds the same slots; past the last taken");
        slots.forget();
        check(micro(slots.take(t(0),t(p*10),us(p)))==p/2,"forgotten: from the picture's time again");
    }
    {
        RefreshSlots quarter(0.25);
        check(micro(quarter.take(t(1),t(0),us(1000)))==250,"a phase of its own");
    }
    int two=0,three=0;
    for(const long long r:spacing(16683,p,600,200)) {check(r==2 || r==3,"60 on 144 Hz: 2 or 3 refreshes");(r==2?two:three)++;}
    check(two>three && three>0,"60 on 144 Hz: more 2s than 3s (2.4 a picture)");
    for(const long long r:spacing(33367,p,300,200))check(r==4 || r==5,"30 on 144 Hz: 4 or 5 refreshes");
    for(const long long r:spacing(16683,16667,600,200))check(r==1 || r==2,"59.94 on 60 Hz: one a refresh, a repeat now and then");
    for(const long long r:spacing(16683,8333,600,200))check(r==2 || r==3,"60 on 120 Hz: 2 a picture, 3 now and then");
    std::cout<<"refresh slots tests passed\n";
}
