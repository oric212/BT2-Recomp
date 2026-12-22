// The frame-drop log (runtime/host/drop_log.h): which fields count as drops, their context, the worst kept,
// the 60 fps pictures and the slow pictures, and the summary's lines.
#include "host/drop_log.h"
#include <cstdlib>
#include <iostream>
#include <source_location>

namespace {
void check(bool ok,std::source_location at=std::source_location::current()) {
    if(!ok) {std::cerr<<"drop log: check failed at line "<<at.line()<<'\n';std::exit(1);}
}
bool has(const std::string& text,const std::string& part) {return text.find(part)!=std::string::npos;}
}

int main() {
    {
        DropLog log;
        check(log.summary().empty()); // Nothing paced: nothing said.
        // Contexts: a film wins over a load, a load over a fight.
        check(DropLog::context({.loading=true,.film=true})==DropLog::Context::Film);
        check(DropLog::context({.fight=true,.loading=true})==DropLog::Context::Loading);
        check(DropLog::context({.fight=true})==DropLog::Context::Fight);
        check(DropLog::context({})==DropLog::Context::Other);
    }
    {
        DropLog log;
        for(unsigned n=0;n<3600;++n)log.field({.field=n,.flip=n/2,.late_ms=0.5,.calls=3000,.fight=true}); // A minute on time (within 1 ms).
        log.field({.field=4000,.flip=2000,.late_ms=4.0,.calls=90000,.loading=true});
        log.field({.field=4001,.flip=2000,.late_ms=20.0,.calls=120000,.loading=true}); // A whole field.
        log.field({.field=4002,.flip=2001,.late_ms=2.0,.calls=3100,.fight=true});
        check(log.pacedFields()==3603 && log.lateFields()==3);
        const auto text=log.summary();
        check(has(text,"3 of 3603 paced fields late"));
        check(has(text,"1 of them by a whole field"));
        check(has(text,"fight 1 of 3601"));
        check(has(text,"loading 2 of 2"));
        check(!has(text,"60 fps fights")); // No 60 fps pictures: no line for them.
        // The worst first.
        const auto first=text.find("worst: field 4001"),second=text.find("worst: field 4000"),third=text.find("worst: field 4002");
        check(first!=std::string::npos && second!=std::string::npos && third!=std::string::npos && first<second && second<third);
        check(has(text,"120000 game calls) 20.0 ms late"));
    }
    {
        DropLog log;
        for(unsigned n=0;n<30;++n)log.field({.field=n,.late_ms=2.0+n}); // Only the ten worst are listed.
        const auto text=log.summary();
        std::size_t worst=0;for(auto at=text.find("worst:");at!=std::string::npos;at=text.find("worst:",at+1))++worst;
        check(worst==DropLog::worst_kept);
        check(has(text,"field 29 ") && !has(text,"field 19 "));
    }
    {
        DropLog log;
        log.field({.field=1});
        for(unsigned n=0;n<84;++n)log.inBetween(DropLog::InBetween::Shown);
        log.inBetween(DropLog::InBetween::NotReady);
        for(unsigned n=0;n<15;++n)log.inBetween(DropLog::InBetween::LeftOut);
        for(unsigned n=0;n<3;++n)log.inBetween(DropLog::InBetween::NotMade);
        log.picture(5.0);log.picture(30.0);
        const auto text=log.summary();
        check(has(text,"84 in-between pictures shown, 1 not ready in time, 15 ready but left out to keep a steady 30, 3 not made"));
        check(has(text,"1 of 2 pictures took it longer than a field (the slowest 30.0 ms)"));
    }
    {
        DropLog log;
        log.field({.field=1});
        check(!has(log.summary(),"on screen")); // No 60 fps pictures: no line.
        for(unsigned n=0;n<3596;++n)log.gap(DropLog::field_ms+(n%2?0.9:-0.9),n%2?'M':'E',n%2?'E':'M',5); // Even within 1 ms.
        log.gap(DropLog::field_ms-3,'E','M',5);log.gap(DropLog::field_ms+3,'M','E',5);log.gap(26.0,'M','E',21.5);
        log.field({.field=70,.flip=35});
        log.gap(33.4,'M','M',5); // A camera cut: two frames' own pictures in a row.
        log.gap(30.3,'F','E',5);log.gap(24.0,'M','F',5);log.gap(500.0,'F','F',5); // A fight's start, its end; a menu's pictures are not counted.
        check(has(log.summary(),"3600 gaps, 4 more than 2 ms off a field (4.0 a minute), 2 longer than 1.5 fields, the longest 33.4 ms"));
        check(has(log.summary(),"beginning or ending: 2 times, the longest gap there 30.3 ms"));
        check(has(log.summary(),"uneven gap: 33.4 ms near field 70 (flip 35), a frame's own picture then a frame's own picture, the graphics card took 5.0 ms"));
        check(has(log.summary(),"uneven gap: 26.0 ms near field 1 (flip 0), a frame's own picture then an in-between picture, the graphics card took 21.5 ms"));
    }
    std::cout<<"Drop log checks passed\n";
}
