#include "call_focus.hpp"
using namespace callfocus;

// A nonzero exit code identifies the first failed case.
int main() {
    if (decide(true,false,false,false,false,false,true,0,5000,5000)!=Direct) return 1;
    if (decide(true,false,false,true,false,false,true,0,5000,5000)!=Wait) return 2;
    if (decide(true,false,false,false,false,false,false,999,5000,999)!=Wait) return 3;
    if (decide(true,false,false,false,false,false,false,1000,5000,1000)!=Menu) return 4;
    if (decide(true,false,false,false,false,false,false,1500,5000,750)!=Wait) return 5;
    if (decide(true,false,false,false,true,false,false,1200,200,1200)!=Wait) return 6;
    if (decide(true,false,false,false,true,true,false,1450,450,1450)!=Restore) return 7;
    if (decide(true,false,false,true,true,true,false,1450,450,1450)!=Wait) return 8;
    if (decide(true,true,false,false,true,true,false,1450,450,1450)!=Cancel) return 9;
    if (decide(true,false,true,false,true,true,false,1450,450,1450)!=Cancel) return 10;
    if (decide(false,false,false,false,false,false,true,0,5000,5000)!=Cancel) return 11;
    if (decide(true,false,true,false,false,false,true,0,5000,5000)!=Cancel) return 12;
    if (decide(true,false,false,false,false,false,false,3000,1499,3000)!=Wait) return 13;
    if (decide(true,false,false,false,false,false,false,3000,1500,3000)!=Menu) return 14;
    return 0;
}
