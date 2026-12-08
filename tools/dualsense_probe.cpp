#include "core.h"
#include "workshop_dualsense.hpp"
namespace util {
void log(const char* fmt,...) {
    va_list args;va_start(args,fmt);vprintf(fmt,args);va_end(args);puts("");
}
}
int main() {
    puts("DualSense shared read-only probe; no output/feature reports, no drivers. Polling for 5 seconds.");
    bool seen=false;uint16_t last=0;
    for(int i=0;i<500;++i) {
        dualsense::State state;
        if(dualsense::poll(state)) {
            if(!seen || state.buttons!=last)printf("Buttons: %04X\n",state.buttons);
            last=state.buttons;seen=true;
        }
        Sleep(10);
    }
    dualsense::shutdown();
    puts(seen ? "DualSense HID reports received and decoded." : "No readable DualSense reports. Check connection or exclusive device access/HidHide.");
    return seen ? 0 : 1;
}
