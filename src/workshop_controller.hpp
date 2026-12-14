#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace controller {
constexpr uint16_t Up=0x0001, Down=0x0002, Left=0x0004, Right=0x0008;
constexpr uint16_t Start=0x0010, Back=0x0020, LB=0x0100, RB=0x0200;
constexpr uint16_t A=0x1000, B=0x2000, X=0x4000, Y=0x8000;
struct Frame { uint16_t held=0, pressed=0; bool toggle=false; };

// Polling is authoritative when a pad is available. Callback events are the fallback,
// never a second independent source of presses for the same physical button.
class Input {
    uint16_t events=0, taps=0, previous=0, ignoreButtons=0;
    int sx=0, sy=0;
    bool chord=false, hadPoll=false, chordTap=false, resumed=false;
    bool ignoreX=false, ignoreY=false;
    static int axis(int value, int old) {
        if (value >= 17000) return 1;
        if (value <= -17000) return -1;
        if (old > 0 && value > 10000) return 1;
        if (old < 0 && value < -10000) return -1;
        return 0;
    }
public:
    void event(uint16_t bit, bool down) {
        if (down && !(events & bit)) {
            taps |= bit;
            if ((bit & (RB|Left)) && ((events | bit) & (RB|Left)) == (RB|Left)) chordTap=true;
        }
        if (down) events |= bit; else events &= ~bit;
    }
    Frame update(bool focused, bool available, uint16_t buttons, int lx, int ly, bool menu) {
        if (!focused) {
            *this=Input{};
            resumed=true;
            return {};
        }
        if (hadPoll && !available) { events=taps=previous=0; sx=sy=0; chord=chordTap=false; }
        hadPoll=available;
        // A button already down at focus return is not a new press. Keep other controls usable.
        if (resumed && available) {
            ignoreButtons=buttons;
            ignoreX=axis(lx,0)!=0;
            ignoreY=axis(ly,0)!=0;
        }
        resumed=false;
        ignoreButtons &= available ? buttons : 0;
        if (!available || (lx>=-10000 && lx<=10000)) ignoreX=false;
        if (!available || (ly>=-10000 && ly<=10000)) ignoreY=false;
        const uint16_t physical=available ? uint16_t(buttons & ~ignoreButtons) : events;
        uint16_t held=physical;
        sx=menu && available && !ignoreX ? axis(lx,sx) : 0;
        sy=menu && available && !ignoreY ? axis(ly,sy) : 0;
        if (sx<0) held|=Left; if (sx>0) held|=Right;
        if (sy<0) held|=Down; if (sy>0) held|=Up;
        const bool nextChord=(physical & (RB|Left)) == (RB|Left);
        const bool toggle=(nextChord && !chord) || (!available && chordTap);
        Frame f{held, uint16_t((held & ~previous) | (available ? 0 : taps)), toggle};
        if (toggle) f.pressed &= ~Left;
        previous=held; chord=nextChord; taps=0; chordTap=false;
        return f;
    }
};

inline void eraseUtf8(std::string& value) {
    if (value.empty()) return;
    auto i=value.size()-1;
    while (i && (static_cast<unsigned char>(value[i]) & 0xC0)==0x80) --i;
    value.erase(i);
}
inline std::vector<std::string> characters(const std::string& text) {
    std::vector<std::string> out;
    for (std::size_t i=0;i<text.size();) {
        const auto start=i++;
        while (i<text.size() && (static_cast<unsigned char>(text[i]) & 0xC0)==0x80) ++i;
        out.push_back(text.substr(start,i-start));
    }
    return out;
}
inline bool append(std::string& value, const std::string& key) {
    if (characters(value).size()>=64) return false;
    value+=key; return true;
}
class Keyboard {
    int selected=0, page=0;
public:
    int selection() const { return selected; }
    int language() const { return page; }
    void nextPage() { page=(page+1)%3; }
    void move(int dx,int dy) {
        const int col=(selected%10+dx+10)%10;
        const int row=(selected/10+dy+5)%5;
        selected=row*10+col;
    }
    std::string key(int index) const {
        static const auto en=characters("abcdefghijklmnopqrstuvwxyz0123456789!?/@");
        static const auto ru=characters("абвгдеёжзийклмнопрстуфхцчшщъыьэюя0123456");
        static const auto numbers=characters("0123456789+-.,:/@#%()[]=<>!?_\\'\";*{}$&~^|`");
        static const char* actions[]={"Space","-","_",".",",","Clear","Delete","Page","Done","Cancel"};
        if (index<0 || index>=50) return {};
        if (index>=40) return actions[index-40];
        const auto& keys=page==0 ? en : page==1 ? ru : numbers;
        return index<int(keys.size()) ? keys[index] : " ";
    }
    enum Result { Editing, Submit, Cancelled };
    Result activate(std::string& value) {
        if (selected==48) return Submit;
        if (selected==49) return Cancelled;
        if (selected==45) value.clear();
        else if (selected==46) eraseUtf8(value);
        else if (selected==47) nextPage();
        else append(value, selected==40 ? " " : key(selected));
        return Editing;
    }
};
} // namespace controller
