// The flight recorder (runtime/host/flight_recorder.h): the ring keeps the newest fields oldest first, the pictures
// and the in-between outcome go to the field they came in, the text's lines, and the file with only the newest kept.
#include "host/flight_recorder.h"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <source_location>
#include <sstream>

namespace {
void check(bool ok,std::source_location at=std::source_location::current()) {
    if(!ok) {std::cerr<<"flight recorder: check failed at line "<<at.line()<<'\n';std::exit(1);}
}
bool has(const std::string& text,const std::string& part) {return text.find(part)!=std::string::npos;}
std::size_t lines(const std::string& text) {std::size_t n=0;for(const char c:text)n+=c=='\n';return n;}
using Clock=std::chrono::steady_clock;
FlightRecorder::Field at(std::uint64_t field) {
    FlightRecorder::Field f;f.field=field;f.flip=unsigned(field/2);f.calls=40000;f.what=FlightRecorder::What::Fight;
    f.one={true,0x0040,{0x80,0x80,0x7F,0x80}};
    return f;
}
}

int main() {
    const auto t0=Clock::now();
    const auto ms=[t0](double m){return t0+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double,std::milli>(m));};
    {
        auto r=std::make_unique<FlightRecorder>();
        check(r->fields()==0 && r->entries().empty());
        check(has(r->text("test."),"No field was recorded."));
        // Pictures and an in-between outcome belong to the field that ends after them.
        r->picture(4.5);r->picture(7.25);r->inBetween(FlightRecorder::InBetween::NotReady);
        r->field(at(100),ms(0));
        r->field(at(101),ms(16.7));
        const auto e=r->entries();
        check(e.size()==2 && e[0].f.field==100 && e[1].f.field==101);
        check(e[0].pictures==2 && e[0].slowest_gpu_ms==7.25f && e[0].in_between==FlightRecorder::InBetween::NotReady);
        check(e[1].pictures==0 && e[1].slowest_gpu_ms==0 && e[1].in_between==FlightRecorder::InBetween::None);
        check(e[0].at_ms==0 && e[1].at_ms>16.6 && e[1].at_ms<16.8);
    }
    {
        // Past its capacity the ring holds the newest fields, oldest first.
        auto r=std::make_unique<FlightRecorder>();
        const std::size_t total=FlightRecorder::capacity+250;
        for(std::size_t n=0;n<total;++n)r->field(at(1000+n),ms(double(n)*16.7));
        const auto e=r->entries();
        check(r->fields()==total && e.size()==FlightRecorder::capacity);
        check(e.front().f.field==1000+250 && e.back().f.field==1000+total-1);
        for(std::size_t n=1;n<e.size();++n)check(e[n].f.field==e[n-1].f.field+1);
        // The text: the reason, the span, the columns, one line per field; times from the oldest field shown.
        const auto text=r->text("the player pressed F8.");
        check(text.rfind("BT2 Recomp flight record: the player pressed F8.\n",0)==0);
        check(has(text,"The last 1200 fields (20.0 s), fields 1250 to 2449."));
        check(lines(text)==4+FlightRecorder::capacity);
        check(has(text,"\n1250 625 0.0 0.0 40000 fight 0040:80807F80 - - 0 0.0\n"));
    }
    {
        // A line's other columns: lateness, a free run, port 2, a shown in-between picture, a film.
        auto r=std::make_unique<FlightRecorder>();
        auto f=at(7);f.late_ms=18.25;f.free_run=true;f.what=FlightRecorder::What::Film;f.two={true,0,{0x80,0x80,0x80,0x80}};
        r->picture(12.0);r->inBetween(FlightRecorder::InBetween::Shown);
        r->field(f,ms(0));
        check(has(r->text("x"),"\n7 3 0.0 18.2 40000 film+fast 0040:80807F80 0000:80808080 shown 1 12.0\n")
              || has(r->text("x"),"\n7 3 0.0 18.3 40000 film+fast 0040:80807F80 0000:80808080 shown 1 12.0\n"));
    }
    {
        // The file: written to the folder, only the newest few kept.
        namespace fs=std::filesystem;
        const fs::path folder=fs::temp_directory_path()/"bt2-flight-recorder-test";
        std::error_code error;fs::remove_all(folder,error);fs::create_directories(folder);
        for(int n=0;n<7;++n)std::ofstream(folder/("record-2026-01-0"+std::to_string(n+1)+"-120000.txt"))<<"old";
        std::ofstream(folder/"settings")<<"kept";
        auto r=std::make_unique<FlightRecorder>();
        r->field(at(5),ms(0));
        const auto path=r->write(folder,"a test.");
        check(!path.empty() && fs::exists(path) && FlightRecorder::isRecord(path));
        std::ifstream in(path,std::ios::binary);const std::string written(std::istreambuf_iterator<char>(in),{});in.close();
        check(written==r->text("a test."));
        std::size_t records=0;
        for(const auto& entry:fs::directory_iterator(folder))records+=FlightRecorder::isRecord(entry.path());
        check(records==FlightRecorder::kept_files);
        check(fs::exists(path) && fs::exists(folder/"settings") && !fs::exists(folder/"record-2026-01-01-120000.txt"));
        fs::remove_all(folder,error);
    }
    std::cout<<"flight recorder: all checks passed\n";
    return 0;
}
