#ifndef ULTIMATE2C_H
#define ULTIMATE2C_H
#include <tamtypes.h>
void ultimate2cStart(int moduleLoaded);
void ultimate2cStop(void);
u32 ultimate2cPoll(void);
int ultimate2cConnected(void);
int ultimate2cDevice(int slot,unsigned short *vid,unsigned short *pid,u32 *buttons);
void ultimate2cDiagnosticText(char *buffer, int size);
int ultimate2cDeviceSnapshot(int slot,unsigned short *vid,unsigned short *pid,u32 *buttons);
void ultimate2cGetAnalogs(float *lx, float *ly, float *rx, float *ry);
#endif
