#ifndef LAUNCHER_XBOX_H
#define LAUNCHER_XBOX_H
#include <tamtypes.h>
void launcherXboxStart(int moduleLoaded);
void launcherXboxStop(void);
u32 launcherXboxPoll(void);
void launcherXboxGetAnalogs(float *lx, float *ly, float *rx, float *ry);
int launcherXboxConnected(void);
int launcherXboxDevice(int slot,unsigned short *vid,unsigned short *pid,u32 *buttons);
void launcherXboxDiagnosticText(char *buffer, int size);
int launcherXboxDeviceSnapshot(int slot,unsigned short *vid,unsigned short *pid,u32 *buttons);
#endif
