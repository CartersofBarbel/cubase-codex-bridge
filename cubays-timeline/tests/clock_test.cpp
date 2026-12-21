#include "../src/score_time.h"
#include <iostream>
int main(){
    timeline::Clock c;
    c.tempo={{0.,120.},{4.,60.}};
    c.sig={{0.,4,4},{4.,3,4}};
    c.finish(false);
    if(!c.bars || !c.ticks || c.seconds(480,1)!=0.5 || c.seconds((3u<<17)|(1u<<11),2)!=4.)return 1;
    timeline::Clock ramp;
    ramp.tempo={{0.,120.}};ramp.sig={{0.,4,4}};ramp.finish(true);
    if(ramp.ticks||ramp.bars)return 2;
    std::cout<<"Offline clock test passed\n";
}
