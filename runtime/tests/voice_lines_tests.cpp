#include "ee/voice_lines.h"
#include <iostream>
#include <stdexcept>

// The English disc's misplaced win lines (ee/voice_lines.h): which file a fighter's line is played from.
namespace {
void check(bool value,const char* what) {if(!value)throw std::runtime_error(what);}
}

int main() {
    try {
        using voice_lines::file;
        constexpr std::uint32_t goku_ss2=2;
        for(std::uint32_t line=30;line<=37;++line)check(file(goku_ss2,line,true)==line-2,"Super Saiyan 2 Goku's English win lines two files early");
        check(file(goku_ss2,32,true)==30,"against young Gohan (line 32), the line for young Gohan");
        for(std::uint32_t line=0;line<100;++line) {
            if(line<30 || line>37)check(file(goku_ss2,line,true)==line,"its other lines in their places");
            check(file(goku_ss2,line,false)==line,"the Japanese files in their places");
            for(std::uint32_t fighter:{0u,1u,3u,4u,50u,126u})check(file(fighter,line,true)==line,"other fighters' lines in their places");
        }
        std::cout<<"Voice line checks passed.\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
