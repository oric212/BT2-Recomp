// When the 60 fps fights' in-between pictures rest (gs/gpu/in_between_pace.h).
#include "gs/gpu/in_between_pace.h"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool ok,const std::string& what) {if(!ok)throw std::runtime_error(what);}
}

int main() {
    try {
        {
            // Steady pictures within a frame and no waits: never rests.
            InBetweenPace pace;
            for(int n=0;n<2000;++n) {pace.picture(0.012);check(!pace.flip(false),"no rest without a sign");}
            check(pace.rests==0 && !pace.tooSlow(),"no rests counted");
        }
        {
            // One wait over 2 ms rests at once, for rest_flips flips, then the pictures resume.
            InBetweenPace pace;
            check(pace.flip(true),"the first wait rests");
            for(unsigned n=1;n<InBetweenPace::rest_flips;++n)check(pace.flip(false),"resting through the stretch");
            check(!pace.flip(false),"the pictures resume after it");
            check(pace.rests==1,"one rest");
        }
        {
            // One slow picture is absorbed by the thread's frame of slack; two in a row rest before the game waits.
            InBetweenPace pace;
            pace.picture(0.040);check(!pace.flip(false),"one slow picture alone");
            pace.picture(0.012);check(!pace.flip(false),"a quick one in between resets the run");
            pace.picture(0.040);pace.picture(0.045);check(pace.flip(false),"two slow pictures in a row rest");
        }
        {
            // Unpaced runs outrun the thread by design: neither their waits (passed as not long) nor slow pictures rest.
            InBetweenPace pace;
            pace.picture(0.040);pace.picture(0.045);check(!pace.flip(false,false),"slow pictures in an unpaced run");
        }
        {
            // Resting at over half of the last 1,024 flips: too slow for the pictures.
            InBetweenPace pace;
            for(std::size_t n=0;n<InBetweenPace::window;++n)pace.flip(true);
            check(pace.tooSlow(),"too slow when resting most of the time");
        }
    } catch(const std::exception& e) {
        std::cerr<<"In-between pace: "<<e.what()<<'\n';
        return 1;
    }
    std::cout<<"In-between pace: rests at the first wait or two slow pictures in a row, resumes after its stretch, never in unpaced runs\n";
    return 0;
}
