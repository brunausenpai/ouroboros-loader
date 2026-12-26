#ifndef USB_PLAYERS_H
#define USB_PLAYERS_H
#include <tamtypes.h>
typedef struct {unsigned short vid,pid;u32 buttons;int preference,source,slot;} usb_player_info;
extern int gUsbPlayerPreference;
extern unsigned gUsbPlayerLaunchPreference;
unsigned usbPlayersResolveForLaunch(void);
unsigned usbPlayersAutoPreference(void);
unsigned usbPlayersAutoMask(void);
int usbPlayersCollect(usb_player_info *out);
int modernUIUSBPlayers(int initial);
#define USB_PLAYERS_BUTTON 3001
#endif
