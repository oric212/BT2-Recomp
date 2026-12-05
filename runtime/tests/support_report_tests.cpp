// The player's report (runtime/host/support_report.h): the names left out, the online address left out, the parts in it.
#include "host/support_report.h"
#include <cstdlib>
#include <iostream>
#include <source_location>

namespace {
void check(bool ok,std::source_location at=std::source_location::current()) {
    if(!ok) {std::cerr<<"support report: check failed at line "<<at.line()<<'\n';std::exit(1);}
}
bool has(const std::string& text,std::string_view part) {return text.find(part)!=std::string::npos;}
}

int main() {
    using namespace support_report;
    namespace fs=std::filesystem;
    // Every occurrence, case ignored; the longer name first, so the home folder is not cut by the user's name in it.
    check(redact("C:\\Users\\Ana\\BT2 and c:\\users\\ana\\x; ana on ANA-PC",{{"Ana","<user>"},{"C:\\Users\\Ana","<home>"},{"ANA-PC","<pc>"}})
          =="<home>\\BT2 and <home>\\x; <user> on <pc>");
    check(redact("a b c",{{"a","<user>"}})=="a b c"); // A one-letter name is not replaced.
    check(redact("",{{"Ana","<user>"}}).empty());
    check(settingsWithoutAddress("disc = x.iso\nonline_address = 10.0.0.5:3000\nfullscreen = on\n")=="disc = x.iso\nonline_address = (left out)\nfullscreen = on\n");
    check(lastLines("1\n2\n3\n4\n",2)=="3\n4\n");
    check(lastLines("1\n2\n",5)=="1\n2\n");

    // A whole report in a folder of its own: the settings, the log's end, the dumps' names; the names replaced.
    const fs::path root=fs::temp_directory_path()/"bt2-support-report-test";
    std::error_code error;fs::remove_all(root,error);
    fs::create_directories(root/"user");
    std::ofstream(root/"user"/"settings",std::ios::binary)<<"disc = game.iso\nonline_address = 192.168.1.7\n";
    std::string log;
    for(int n=0;n<500;++n)log+="line "+std::to_string(n)+"\n";
#ifdef _WIN32
    const std::string home=detail::environment(L"USERPROFILE"),pc=detail::environment(L"COMPUTERNAME"),system="Windows ";
#else
    setenv("HOME","/home/ana",1);setenv("USER","ana",1);
    const std::string home="/home/ana",pc=detail::personalNames()[2].first,system="Linux ";
#endif
    log+="opened "+home+"\\game.iso\n";
    std::ofstream(root/"user"/"last-run.log",std::ios::binary)<<log;
    std::ofstream(root/"user"/"crash-2026-12-08-120000.dmp")<<"x";
    // Two flight records: the newest goes in whole.
    std::ofstream(root/"user"/"record-2026-12-08-110000.txt",std::ios::binary)<<"older record\n";
    std::ofstream(root/"user"/"record-2026-12-08-120000.txt",std::ios::binary)<<"BT2 Recomp flight record: test.\n1 0 0.0 0.0 5 fight - - - 0 0.0\n";
    const fs::path report=write(root,root,"game.iso");
    check(report.parent_path()==root/"user" && report.filename().string().starts_with("report-") && report.extension()==".txt");
    std::ifstream in(report,std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)),{});
    check(has(text,"BT2 Recomp report") && has(text,system) && has(text,"Processor: ") && has(text,"Graphics cards:\n  "));
    check(has(text,"Disc image: game.iso"));
    check(has(text,"crash-2026-12-08-120000.dmp"));
    check(has(text,"online_address = (left out)") && !has(text,"192.168.1.7"));
    check(has(text,"line 499\n") && !has(text,"line 50\n")); // The last 400 lines only.
    check(has(text,"opened <home>\\game.iso"));
    check(has(text,"== The newest flight record (user\\record-2026-12-08-120000.txt)\nBT2 Recomp flight record: test.\n1 0 0.0 0.0 5 fight - - - 0 0.0\n"));
    check(!has(text,"older record"));
    if(!home.empty())check(!has(text,home));
    if(pc.size()>1)check(!has(text,pc));
    fs::remove_all(root,error);
    std::cout<<"support report: ok\n";
}
