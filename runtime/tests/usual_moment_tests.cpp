#include "host/usual_moment.h"
#include <cstdlib>
#include <iostream>

// The usual moment: 20 ms before any picture, then the 99th percentile of the last 120 plus a millisecond; with 120 counted
// the single latest does not move it, two late ones raise it at once, old pictures leave the window and the moment then
// falls by a quarter millisecond a picture.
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
    check(usual.note(ms(6))==ms(16)-UsualMoment::fall_per_picture,"it falls a quarter millisecond a picture");
    check(usual.note(ms(6))==ms(16)-2*UsualMoment::fall_per_picture,"and again");
    for(int i=0;i<120;++i)usual.note(ms(6));
    check(usual.now()==ms(7),"pictures older than the last 120 are forgotten");
    check(usual.note(ms(30))==ms(7),"one late picture does not move it");
    check(usual.note(ms(30))==ms(31),"two raise it at once");
    check(usual.count()==120,"at most 120 counted");
    check(usual.percentile(50)==ms(6),"percentile");
    UsualMoment half(std::chrono::microseconds(500));
    check(half.note(ms(4))==ms(4)+std::chrono::microseconds(500),"a margin of its own");
    std::cout<<"usual moment tests passed\n";
}
