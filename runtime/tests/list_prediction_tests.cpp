// A fight frame's list read a frame before it is sent: when the pattern allows it (host/list_prediction.h).
#include "host/list_prediction.h"
#include <cstdio>
#include <cstdlib>

namespace {
int failures=0;
void check(bool ok,const char* what) {if(!ok){std::printf("FAIL: %s\n",what);++failures;}}
constexpr std::uint32_t a=0x430600,b=0x530680;
// A fight: kicks every two fields, alternating starts; the pointer at the end of each kick's field names the next
// kick's last tag, end(n + 1).
std::uint32_t end(unsigned n) {return (n%2?b:a)+0x1000+n*16;}
}

int main() {
    {
        ListPrediction p;
        std::optional<ListPrediction::List> got;unsigned first=0;
        for(unsigned n=0;n<8;++n) {
            p.kicked(2*n,n%2?b:a,end(n));
            const auto r=p.fieldEnded(2*n,end(n+1));
            check(!p.fieldEnded(2*n+1,0) && p.kickIn(2*n) && !p.kickIn(2*n+1),"only the kick's field predicts");
            if(r && !first)first=n;
            if(r)got=r;
        }
        // Kicks 2, 3, 4 follow the pattern (kicks 0 and 1 have nothing before them): the first prediction after kick 4.
        check(first==ListPrediction::needed+1,"predicted after `needed` kicks in the pattern");
        check(got && got->start==a && got->end_tag==end(8),"the next list: the start before last, the pointer's tag");
    }
    {
        // A kick that does not end where the pointer said: the count starts again.
        ListPrediction p;
        for(unsigned n=0;n<6;++n) {p.kicked(2*n,n%2?b:a,end(n));p.fieldEnded(2*n,end(n+1));}
        p.kicked(12,a,0x999990);
        check(!p.fieldEnded(12,end(7)),"a kick out of the pattern: no prediction");
        for(unsigned n=7;n<6+ListPrediction::needed;++n) {p.kicked(2*n,n%2?b:a,end(n));check(!p.fieldEnded(2*n,end(n+1)),"not yet again");}
        p.kicked(18,b,end(9));
        check(p.fieldEnded(18,end(10)).has_value(),"the pattern held again");
        p.broken();
        p.kicked(20,a,end(10));
        check(!p.fieldEnded(20,end(11)),"a failed check: none until the pattern has held again");
    }
    {
        // Menus: a kick every field (one field apart), or the same start twice: never predicted.
        ListPrediction p;
        for(unsigned n=0;n<10;++n) {p.kicked(n,n%2?b:a,end(n));check(!p.fieldEnded(n,end(n+1)),"one field apart: no prediction");}
        ListPrediction q;
        for(unsigned n=0;n<10;++n) {q.kicked(2*n,a,end(n));check(!q.fieldEnded(2*n,end(n+1)),"one start only: no prediction");}
    }
    {
        // No pointer read in the kick's field (the field's end came after the next kick): no prediction from it.
        ListPrediction p;
        for(unsigned n=0;n<6;++n) {p.kicked(2*n,n%2?b:a,end(n));p.fieldEnded(2*n,end(n+1));}
        p.kicked(12,a,end(6));
        p.kicked(14,b,end(7));
        check(!p.fieldEnded(14,end(8)),"a kick without the pointer before it breaks the pattern");
    }
    std::printf(failures?"list prediction tests failed\n":"list prediction tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
