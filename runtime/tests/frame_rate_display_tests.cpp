// The frame rate display's number (host/frame_rate_display.h).
#include "host/frame_rate_display.h"
#include <cstdio>

namespace {
int failures=0;
void check(bool ok,const char* what) {if(!ok){std::printf("FAIL: %s\n",what);++failures;}}
using Clock=FrameRateDisplay::Clock;
Clock::time_point at(double seconds) {return Clock::time_point{}+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));}
}

int main() {
    {
        FrameRateDisplay d;
        bool none=true;
        for(int i=0;i<4;++i)if(d.note(std::uint64_t(i*15),at(0.25*i))!=-1)none=false;
        check(none,"nothing shown before a full second");
        check(d.note(60,at(1))==60,"60 presents in a second");
    }
    {
        // 120 a second, the last present of each quarter second up to a millisecond early or late: the number stays.
        FrameRateDisplay d;bool steady=true;std::uint64_t count=0;
        const double jitter[]={0.001,-0.001,0.0008,-0.0009,0.001,0,-0.001,0.0006};
        for(int i=0;i<80;++i) {
            count+=30;
            const int shown=d.note(count,at(0.25*(i+1)+jitter[i%8]));
            if(i>3 && shown!=120)steady=false;
        }
        check(steady,"a steady 120 with present jitter stays 120");
    }
    {
        // 59.94 (an NTSC rate) shows 60, steadily.
        FrameRateDisplay d;bool steady=true;
        for(int i=1;i<=40;++i)if(d.note(std::uint64_t(i*15),at(i*15/59.94))!=60 && i>4)steady=false;
        check(steady,"59.94 shows 60");
    }
    {
        // A real dip: two missing pictures a quarter second at 120 shows, and the number comes back.
        FrameRateDisplay d;std::uint64_t count=0;int lowest=200,end=0;
        for(int i=0;i<30;++i) {
            count+=(i>=10 && i<14)?28:30;
            const int shown=d.note(count,at(0.25*(i+1)));
            if(i>3 && shown<lowest)lowest=shown;
            end=shown;
        }
        check(lowest==112,"a dip of 8 a second shows");
        check(end==120,"and goes back to 120");
    }
    {
        // From menus at 60 to a fight at 30: the number follows within the second.
        FrameRateDisplay d;std::uint64_t count=0;int shown=0;
        for(int i=0;i<8;++i)shown=d.note(count+=15,at(0.25*(i+1)));
        check(shown==60,"60 in menus");
        for(int i=8;i<12;++i)shown=d.note(count+=8,at(0.25*(i+1)));
        check(shown==32,"32 a second into a fight of 8 pictures a quarter second");
    }
    {
        // A pause of ten seconds (the in-game menu): the number stays, and the presents after it are measured without it.
        FrameRateDisplay d;std::uint64_t count=0;int shown=0;bool kept=true;
        for(int i=0;i<5;++i)shown=d.note(count+=15,at(0.25*(i+1)));
        for(int i=5;i<45;++i)if(d.note(count,at(1.25))!=60)kept=false;
        check(kept && shown==60,"the number stays through a pause");
        for(int i=45;i<50;++i)shown=d.note(count+=15,at(1.25+0.25*(i-44)));
        check(shown==60,"60 again after the pause, not the pause averaged in");
    }
    if(failures)return 1;
    std::printf("frame rate display: all passed\n");
    return 0;
}
