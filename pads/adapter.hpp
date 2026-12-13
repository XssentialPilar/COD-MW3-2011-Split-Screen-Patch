#pragma once
#include <winioctl.h>
#include <usbioctl.h>
#include <usbiodef.h>

// Some PS2 adapters borrow the Sony PS3 hardware ID. Inspect only the hub
// port above that HID interface, and only accept an exact descriptor match.
namespace adapter {
static bool classicDescriptor(const USB_DEVICE_DESCRIPTOR& d) {
    return d.idVendor==0x054c && d.idProduct==0x0268 && d.bMaxPacketSize0==8;
}
static bool isClassic(const char* path) {
    DEVINST node;
    if (!nodeFor(path,node)) return false;
    wchar_t id[MAX_DEVICE_ID_LEN];
    for (int depth=0;depth<6;depth++) {
        DEVINST parent;
        if (CM_Get_Parent(&parent,node,0)!=CR_SUCCESS ||
            CM_Get_Device_IDW(node,id,MAX_DEVICE_ID_LEN,0)!=CR_SUCCESS) return false;
        const wchar_t prefix[]=L"USB\\VID_054C&PID_0268\\";
        if (_wcsnicmp(id,prefix,ARRAYSIZE(prefix)-1)) { node=parent; continue; }
        ULONG port=0,len=sizeof(port);
        DEVPROPTYPE type=0;
        if (CM_Get_DevNode_PropertyW(node,&DEVPKEY_Device_Address,&type,(BYTE*)&port,&len,0)!=CR_SUCCESS ||
            type!=DEVPROP_TYPE_UINT32 || !port || port>255 ||
            CM_Get_Device_IDW(parent,id,MAX_DEVICE_ID_LEN,0)!=CR_SUCCESS) return false;
        wchar_t hub[1024];
        GUID guid=GUID_DEVINTERFACE_USB_HUB;
        if (CM_Get_Device_Interface_ListW(&guid,id,hub,ARRAYSIZE(hub),CM_GET_DEVICE_INTERFACE_LIST_PRESENT)!=CR_SUCCESS ||
            !*hub) return false;
        HANDLE h=CreateFileW(hub,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if (h==INVALID_HANDLE_VALUE) return false;
        USB_NODE_CONNECTION_INFORMATION_EX info{};
        info.ConnectionIndex=port;
        DWORD bytes=0;
        bool read=DeviceIoControl(h,IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX,&info,sizeof(info),
            &info,sizeof(info),&bytes,nullptr);
        CloseHandle(h);
        return read && info.ConnectionIndex==port && info.ConnectionStatus==DeviceConnected &&
            classicDescriptor(info.DeviceDescriptor);
    }
    return false;
}
}
