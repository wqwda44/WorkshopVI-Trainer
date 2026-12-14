#include "workshop_controller.hpp"
int main() {
    using namespace controller;
    Input pad;
    pad.event(A,true);
    auto f=pad.update(true,true,A,0,0,true);
    if (f.pressed!=A || f.held!=A) return 1;
    pad.event(A,true); // callback arriving after the physical poll must not duplicate
    if (pad.update(true,true,A,0,0,true).pressed) return 2;
    pad.event(A,false); pad.update(true,true,0,0,0,true);
    pad.event(A,true); // no 300 ms throttle: the next press is immediately available
    if (pad.update(true,true,A,0,0,true).pressed!=A) return 3;
    pad.event(A,false); pad.update(true,true,0,0,0,true);
    if (pad.update(true,true,Left,0,0,false).toggle) return 4;
    if (!pad.update(true,true,Left|RB,0,0,false).toggle) return 5; // RB pressed second
    if (pad.update(true,true,Left|RB,0,0,false).toggle) return 6;
    pad.update(true,true,0,0,0,false);
    pad.update(true,true,RB,0,0,false);
    if (!pad.update(true,true,Left|RB,0,0,false).toggle) return 7;
    pad.update(true,true,0,0,0,true);
    if (pad.update(true,true,0,18000,0,true).pressed!=Right) return 8;
    if (pad.update(true,true,0,15000,0,true).pressed) return 9;
    if (pad.update(true,true,0,11000,0,true).held!=Right) return 10;
    if (pad.update(true,true,0,9000,0,true).held) return 11;
    if (pad.update(true,true,0,18000,0,true).pressed!=Right) return 12;
    if (pad.update(true,true,RB,-22000,0,true).toggle) return 13; // stick cannot open/close menu
    if (pad.update(false,true,A,0,0,true).held) return 14;
    pad.event(B,true); pad.event(B,false); // short fallback tap between polls
    if (pad.update(true,false,0,0,0,true).pressed!=B) return 15;
    pad.event(B,true);
    if (pad.update(true,false,0,0,0,true).pressed!=B) return 16;
    if (pad.update(true,false,0,0,0,true).pressed) return 17;
    pad.event(B,false);
    if (pad.update(true,false,0,0,0,true).held) return 18;
    Keyboard kb;
    std::string value;
    if (kb.activate(value)!=Keyboard::Editing || value!="a") return 19;
    kb.nextPage(); kb.activate(value);
    if (value!="aа") return 20;
    eraseUtf8(value); if (value!="a") return 21;
    kb.move(-1,-1); if (kb.selection()!=49 || kb.activate(value)!=Keyboard::Cancelled) return 22;
    kb.move(-1,0); if (kb.activate(value)!=Keyboard::Submit) return 23;
    kb.move(-3,0); kb.activate(value); if (!value.empty()) return 24; // clear
    value="ёж"; kb.move(1,0); kb.activate(value); if(value!="ё") return 25;
    kb.move(1,0); kb.activate(value); if (kb.language()!=2) return 26;
    value.clear(); for (int i=0;i<64;++i) if(!append(value,"я")) return 27;
    if (append(value,"a") || characters(value).size()!=64) return 28;
    for (int i=0;i<64;++i) eraseUtf8(value);
    if (!value.empty()) return 29;
    for (int page=0;page<3;++page) {
        Keyboard grid; for(int i=0;i<page;++i)grid.nextPage();
        for(int i=0;i<40;++i)if(characters(grid.key(i)).size()!=1)return 30;
    }
    pad.event(Y,true);
    pad.update(true,true,Y,0,0,true);
    if (pad.update(true,false,0,0,0,true).held) return 31; // disconnect clears stale callback state
    Input focus;
    focus.update(false,true,A,0,0,true);
    auto resumed=focus.update(true,true,A|Left|RB,19000,0,true);
    if (resumed.toggle || resumed.held || resumed.pressed) return 32;
    if (focus.update(true,true,A|Right,19000,0,true).pressed!=Right) return 33;
    focus.update(true,true,0,0,0,true);
    if (focus.update(true,true,A,19000,0,true).pressed!=(A|Right)) return 34;
    Input fallback;
    fallback.event(RB,true); fallback.event(Left,true);
    fallback.event(Left,false); fallback.event(RB,false);
    auto quick=fallback.update(true,false,0,0,0,false);
    if (!quick.toggle || quick.held || (quick.pressed & Left)) return 35;
    if (fallback.update(true,false,0,0,0,false).toggle) return 36;
    fallback.event(Left,true); fallback.event(Left,false);
    fallback.event(RB,true); fallback.event(RB,false);
    if (fallback.update(true,false,0,0,0,false).toggle) return 37;
    Input poll;
    poll.event(RB,true); poll.event(Left,true);
    if (poll.update(true,true,0,0,0,false).toggle) return 38;
    return 0;
}
