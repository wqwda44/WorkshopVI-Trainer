#include "workshop_dualsense.hpp"
#include <array>
int main() {
    std::array<uint8_t,78> report{};
    dualsense::State s;
    report[0]=1;for(int i=1;i<=4;++i)report[i]=128;
    report[8]=8;
    if(!dualsense::decode(report.data(),64,s) || s.buttons || s.lx || s.ly)return 1;
    report[8]=0x20|6;report[9]=2;
    if(!dualsense::decode(report.data(),64,s) || s.buttons!=(0x1000|0x0200|4))return 2;
    report[8]=0xD0|8;report[9]=0x31;
    if(!dualsense::decode(report.data(),64,s) || s.buttons!=(0x4000|0x2000|0x8000|0x0100|0x10|0x20))return 3;
    report[1]=0;report[2]=255;report[5]=77;report[6]=222;
    if(!dualsense::decode(report.data(),64,s) || s.lx!=-32768 || s.ly!=-32767 || s.leftTrigger!=77 || s.rightTrigger!=222)return 4;
    report={};report[0]=0x31;for(int i=2;i<=5;++i)report[i]=128;
    report[9]=0x20|8;report[10]=0x20;
    if(!dualsense::decode(report.data(),78,s) || s.buttons!=(0x1000|0x10))return 5;
    report={};report[0]=1;for(int i=1;i<=4;++i)report[i]=128;
    report[5]=0x80|2;report[6]=1;report[8]=100;report[9]=200;
    if(!dualsense::decode(report.data(),10,s) || s.buttons!=(0x8000|8|0x100) || s.leftTrigger!=100 || s.rightTrigger!=200)return 6;
    if(!dualsense::decode(report.data(),78,s) || s.buttons!=(0x8000|8|0x100))return 7; // padded BT basic
    report[5]=15;if(dualsense::decode(report.data(),10,s))return 8;
    if(dualsense::decode(report.data(),4,s) || dualsense::decode(nullptr,64,s))return 9;
    report[0]=2;if(dualsense::decode(report.data(),64,s))return 10;
    return 0;
}
