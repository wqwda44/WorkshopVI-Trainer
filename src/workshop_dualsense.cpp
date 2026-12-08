#include "core.h"
#include "workshop_dualsense.hpp"
#include <hidsdi.h>
#include <setupapi.h>
#include <array>

namespace dualsense {
namespace {
HANDLE device=INVALID_HANDLE_VALUE;
OVERLAPPED read{};
std::array<uint8_t,512> report{};
DWORD reportSize=0;
bool pending=false, haveState=false;
State latest;
ULONGLONG nextScan=0,lastReport=0;

void closeDevice() {
    if(device!=INVALID_HANDLE_VALUE) {
        CancelIoEx(device,&read);
        // Do not free the overlapped buffer before the cancellation completes.
        if(pending) { DWORD ignored=0;GetOverlappedResult(device,&read,&ignored,TRUE); }
        CloseHandle(device);device=INVALID_HANDLE_VALUE;
    }
    if(read.hEvent)CloseHandle(read.hEvent);
    read={};pending=haveState=false;latest={};reportSize=0;
}
void findDevice(ULONGLONG now) {
    if(device!=INVALID_HANDLE_VALUE || now<nextScan)return;
    nextScan=now+3000;
    GUID guid;HidD_GetHidGuid(&guid);
    const auto info=SetupDiGetClassDevsW(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(info==INVALID_HANDLE_VALUE)return;
    for(DWORD i=0;i<128;++i) {
        SP_DEVICE_INTERFACE_DATA iface{};iface.cbSize=sizeof iface;
        if(!SetupDiEnumDeviceInterfaces(info,nullptr,&guid,i,&iface))break;
        DWORD required=0;SetupDiGetDeviceInterfaceDetailW(info,&iface,nullptr,0,&required,nullptr);
        if(!required || required>32768)continue;
        std::vector<uint8_t> bytes(required);
        auto detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(bytes.data());
        detail->cbSize=sizeof(*detail);
        if(!SetupDiGetDeviceInterfaceDetailW(info,&iface,detail,required,nullptr,nullptr))continue;
        // First query identity without asking for access to input reports.
        auto handle=CreateFileW(detail->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(handle==INVALID_HANDLE_VALUE)continue;
        HIDD_ATTRIBUTES attr{};attr.Size=sizeof attr;
        const bool sony=HidD_GetAttributes(handle,&attr) && attr.VendorID==0x054C && (attr.ProductID==0x0CE6 || attr.ProductID==0x0DF2);
        HIDP_CAPS caps{};PHIDP_PREPARSED_DATA preparsed=nullptr;
        bool gamepad=false;
        if(sony && HidD_GetPreparsedData(handle,&preparsed)) {
            gamepad=HidP_GetCaps(preparsed,&caps)==HIDP_STATUS_SUCCESS && caps.UsagePage==1 && (caps.Usage==4 || caps.Usage==5);
            HidD_FreePreparsedData(preparsed);
        }
        CloseHandle(handle);
        if(!gamepad || caps.InputReportByteLength<10 || caps.InputReportByteLength>report.size())continue;
        handle=CreateFileW(detail->DevicePath,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if(handle==INVALID_HANDLE_VALUE) {
            util::log("controller: DualSense HID input unavailable (error %lu); check exclusive device access/HidHide",GetLastError());
            continue;
        }
        read={};read.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!read.hEvent) { CloseHandle(handle);continue; }
        device=handle;reportSize=caps.InputReportByteLength;
        HidD_SetNumInputBuffers(device,2); // per-handle queue; never writes controller effects
        util::log("controller: DualSense HID opened (PID %04X, %lu-byte reports); shared read-only fallback",attr.ProductID,reportSize);
        break;
    }
    SetupDiDestroyDeviceInfoList(info);
}
}
bool poll(State& out) {
    out={};const auto now=GetTickCount64();findDevice(now);
    if(device==INVALID_HANDLE_VALUE)return false;
    for(int i=0;i<8;++i) {
        DWORD received=0;
        if(pending) {
            if(!GetOverlappedResult(device,&read,&received,FALSE)) {
                if(GetLastError()==ERROR_IO_INCOMPLETE)break;
                util::log("controller: DualSense HID disconnected/read failed (%lu)",GetLastError());
                closeDevice();nextScan=now+1000;return false;
            }
            pending=false;
        } else {
            ResetEvent(read.hEvent);
            if(!ReadFile(device,report.data(),reportSize,&received,&read)) {
                if(GetLastError()==ERROR_IO_PENDING) { pending=true;break; }
                closeDevice();nextScan=now+1000;return false;
            }
        }
        State decoded;
        if(decode(report.data(),received,decoded)) {
            if(!haveState)util::log("controller: DualSense HID reports decoded (ID %02X); cross=A, circle=B, square=X, triangle=Y",report[0]);
            latest=decoded;haveState=true;lastReport=now;
        }
    }
    if(!haveState || now-lastReport>500)return false;
    out=latest;return true;
}
void shutdown() { closeDevice(); }
}
