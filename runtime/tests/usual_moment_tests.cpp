#include "host/usual_moment.h"
#include <cstdlib>
#include <iostream>

// The usual moment: 20 ms before any picture, then the 99th percentile of the last 120 plus a millisecond; with 120 counted
// the single latest does not move it, two late ones raise it at once, old pictures leave the window and the moment then
// falls by a quarter millisecond a picture, or by an eighth of how far it is more than 4 ms too high.
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Usual moment check failed: "<<what<<'\n';std::exit(1);}}
using ms=std::chrono::milliseconds;
}

int main() {
    UsualMoment usual;
    check(usual.now()==ms(20),"20 ms before any picture");
    check(usual.note(ms(4))==ms(5),"one picture: its time plus a millisecond");
    for(int i=0;i<118;++i)usual.note(ms(4));
    check(usual.note(ms(15))==ms(5),"the latest of 120 is left out");
    check(usual.note(ms(15))==ms(16),"two late ones of 120 set the moment");
    for(int i=0;i<118;++i)usual.note(ms(6));
    check(usual.now()==ms(16),"the moment stays while late ones are in the window");
    using us=std::chrono::microseconds;
    check(usual.note(ms(6))==ms(16)-us(625),"9 ms too high: it falls an eighth of the 5 ms beyond 4 ms");
    check(usual.note(ms(6))==ms(16)-us(625)-us(546)-std::chrono::nanoseconds(875),"and again, by less");
    {   // 3.5 ms too high (a slow picture leaving the window): a quarter millisecond a picture, as before.
        UsualMoment small;
        small.note(ms(4)+us(3500));small.note(ms(4)+us(3500)); // Two slow ones set it ...
        for(int i=0;i<118;++i)small.note(ms(4));             // ... while they are in the last 120.
        check(small.now()==ms(5)+us(3500),"the slow ones set it");
        check(small.note(ms(4))==ms(5)+us(3500)-UsualMoment::fall_per_picture,"3.5 ms above: a quarter millisecond");
    }
    for(int i=0;i<120;++i)usual.note(ms(6));
    check(usual.now()==ms(7),"pictures older than the last 120 are forgotten");
    check(usual.note(ms(30))==ms(7),"one late picture does not move it");
    check(usual.note(ms(30))==ms(31),"two raise it at once");
    check(usual.count()==120,"at most 120 counted");
    check(usual.percentile(50)==ms(6),"percentile");
    {   // The run's first picture took 95 ms: it no longer holds the pictures back for seconds.
        UsualMoment start;start.note(ms(95));
        int pictures=0;
        while(start.note(ms(3))>ms(4) && pictures<1000)++pictures;
        check(pictures<60,"a slow first picture forgotten within 2 s at 30 pictures a second (12 s before)");
    }
    UsualMoment half(std::chrono::microseconds(500));
    check(half.note(ms(4))==ms(4)+std::chrono::microseconds(500),"a margin of its own");
    {   // A gentle rise (fights' pictures): a heavier scene moves the moment over many pictures, not in one uneven gap.
        UsualMoment gentle(ms(7),UsualMoment::Rise::Gentle);
        gentle.note(ms(5));
        check(gentle.note(ms(9))==ms(12) && gentle.note(ms(9))==ms(16),"the first pictures set it at once");
        for(int i=0;i<200;++i)gentle.note(ms(5));
        check(gentle.now()==ms(12),"settled");
        gentle.note(ms(9));
        auto before=gentle.now();
        check(gentle.note(ms(9))==before+us(500),"4 ms to go: an eighth of them");
        for(int i=0;i<60;++i) {const auto now=gentle.note(ms(9));check(now>=before && now-before<=us(1000),"never more than a step");before=now;}
        check(gentle.now()==ms(16),"and it arrives");
    }
    std::cout<<"usual moment tests passed\n";
}
