#include "include/usb_players.h"
#include "include/pad.h"
#include "include/launcher_xbox.h"
#ifdef ULTIMATE2C
#include "include/ultimate2c.h"
#endif
#include "modules/pademu/usb_player_order.h"
int gUsbPlayerPreference;
unsigned gUsbPlayerLaunchPreference;
static int usbPlayersCollectInternal(usb_player_info *out,int cached)
{
    int n=0,occurrences[6]={0};
#ifdef PADEMU
    for(int source=0;source<2;source++)for(int slot=0;slot<2;slot++) {
        unsigned short vid=0,pid=0;u32 buttons=0;int present=0;
#ifdef ULTIMATE2C
        if(!source)present=(cached?ultimate2cDeviceSnapshot(slot,&vid,&pid,&buttons):ultimate2cDevice(slot,&vid,&pid,&buttons));
#endif
        if(source)present=(cached?launcherXboxDeviceSnapshot(slot,&vid,&pid,&buttons):launcherXboxDevice(slot,&vid,&pid,&buttons));
        if(!present)continue;
        unsigned kind=usbPlayerKind(vid,pid);
        out[n].vid=vid;out[n].pid=pid;out[n].buttons=buttons;
        out[n].preference=kind|(occurrences[kind]++?8:0);
        out[n].source=source;out[n].slot=slot;n++;
    }
#endif
    for(int port=0;port<2;port++){
        unsigned int pressed=0;
        if(!padNativeDevice(port,&pressed))continue;
        out[n].vid=0;out[n].pid=port+1;out[n].buttons=pressed;
        out[n].preference=5+port;out[n].source=2;out[n].slot=port;n++;
    }
    return n;
}

int usbPlayersCollect(usb_player_info *out){return usbPlayersCollectInternal(out,0);}
unsigned usbPlayersAutoPreference(void)
{
    usb_player_info devices[6];int n=usbPlayersCollectInternal(devices,1);
    unsigned first=0,second=0;
    /* USB receivers take the first player positions in automatic mode. */
    for(int i=0;i<n;i++)if(devices[i].source!=2){
        if(!first)first=devices[i].preference;
        else if(!second && devices[i].preference!=first)second=devices[i].preference;
    }
    if(first) {
        for(int i=0;i<n && !second;i++)if(devices[i].source==2)second=devices[i].preference;
    } else {
        /* With only native pads connected, retain their physical-port mapping. */
        for(int i=0;i<n;i++){if(devices[i].preference==5)first=5;if(devices[i].preference==6)second=6;}
    }
    if(!first)first=second==1?2:1;
    if(!second)second=first==2?1:2;
    return usbPlayerProfile(first,second);
}
unsigned usbPlayersResolveForLaunch(void)
{
    unsigned manual=usbPlayerValid(gUsbPlayerPreference);
    if(manual)return manual;
    usb_player_info devices[6];int n=usbPlayersCollectInternal(devices,1);
    for(int i=0;i<n;i++)if(devices[i].source!=2)return usbPlayersAutoPreference();
    /* Keep the native PADEMU allocator for receivers not exposed by menu drivers. */
    return 0;
}
unsigned usbPlayersAutoMask(void)
{
    unsigned mask=3,buttons;
    for(int port=0;port<2;port++)if(padNativeDevice(port,&buttons))mask&=~(1u<<port);
    return mask;
}
