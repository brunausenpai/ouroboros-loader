/* EE adapter for the unchanged xboxusb IRX in the supplied Launcher ELF.
 * RPC 1: 72-byte raw/status report, RPC 2: 18-byte active-low DS2 report.
 * Both accept a one-byte slot (0/1). Never wait for absent devices/servers.
 */
#include "include/launcher_xbox.h"
#include <kernel.h>
#include <sifrpc.h>
#include <libpad.h>
#include <string.h>
#include <time.h>
#include <stdio.h>

static SifRpcClientData_t client __attribute__((aligned(64)));
static unsigned char request[64] __attribute__((aligned(64)));
static unsigned char response[128] __attribute__((aligned(64)));
static int enabled, pending, bound, retry, slot, command;
static u32 buttons[2];
static unsigned char stickBytes[2][4]; /* RX, RY, LX, LY */
static int connected[2];
static clock_t updated[2];
static unsigned char rawDiagnostics[2][72];
int launcherXboxDevice(int index,unsigned short *vid,unsigned short *pid,u32 *pressed)
{
    if(index<0 || index>1 || !enabled || !connected[index] || clock()-updated[index]>=CLOCKS_PER_SEC/2)return 0;
    unsigned char *r=rawDiagnostics[index];
    *vid=r[0]|r[1]<<8;*pid=r[2]|r[3]<<8;*pressed=buttons[index];return 1;
}
int launcherXboxDeviceSnapshot(int index,unsigned short *vid,unsigned short *pid,u32 *pressed)
{
    if(index<0 || index>1 || !enabled || !connected[index])return 0;
    unsigned char *r=rawDiagnostics[index];
    *vid=r[0]|r[1]<<8;*pid=r[2]|r[3]<<8;*pressed=buttons[index];return 1;
}

void launcherXboxDiagnosticText(char *buffer, int size)
{
    int used = snprintf(buffer, size, "Xbox menu RPC: enabled=%d bound=%d\n", enabled, bound);
    for (int i = 0; i < 2 && used >= 0 && used < size; i++) {
        unsigned char *r = rawDiagnostics[i];
        int n = snprintf(buffer+used, size-used,
            "slot=%d vid=%04x pid=%04x status=%02x len=%d packet=%02x %02x %02x %02x %02x %02x %02x %02x\n",
            i,r[0]|r[1]<<8,r[2]|r[3]<<8,r[4],r[5],r[8],r[9],r[10],r[11],r[12],r[13],r[14],r[15]);
        if (n < 0) break;
        used += n;
    }
}

static u32 decodeButtons(const unsigned char *data)
{
    u32 value = 0xffff ^ (data[0] | (data[1] << 8));
    /* DS2 report: buttons, RX, RY, LX, LY, then pressure values. */
    if (data[4] < 48) value |= PAD_LEFT;
    if (data[4] > 208) value |= PAD_RIGHT;
    if (data[5] < 48) value |= PAD_UP;
    if (data[5] > 208) value |= PAD_DOWN;
    return value;
}

void launcherXboxGetAnalogs(float *lx, float *ly, float *rx, float *ry)
{
    float outLX = 0.0f, outLY = 0.0f, outRX = 0.0f, outRY = 0.0f;
    for (int i = 0; i < 2; i++) {
        if (!enabled || !connected[i]) continue;
        float rxx = ((float)stickBytes[i][0] - 127.5f) / 127.5f;
        float ryy = ((float)stickBytes[i][1] - 127.5f) / 127.5f;
        float lxx = ((float)stickBytes[i][2] - 127.5f) / 127.5f;
        float lyy = ((float)stickBytes[i][3] - 127.5f) / 127.5f;
        if (rxx > -0.15f && rxx < 0.15f) rxx = 0.0f;
        if (ryy > -0.15f && ryy < 0.15f) ryy = 0.0f;
        if (lxx > -0.15f && lxx < 0.15f) lxx = 0.0f;
        if (lyy > -0.15f && lyy < 0.15f) lyy = 0.0f;
        if (lxx != 0.0f) outLX = lxx;
        if (lyy != 0.0f) outLY = lyy;
        if (rxx != 0.0f) outRX = rxx;
        if (ryy != 0.0f) outRY = ryy;
    }
    if (lx) *lx = outLX;
    if (ly) *ly = outLY;
    if (rx) *rx = outRX;
    if (ry) *ry = outRY;
}

void launcherXboxStop(void)
{
    enabled = 0;
    buttons[0] = buttons[1] = 0;
    connected[0] = connected[1] = 0;
    memset(stickBytes, 128, sizeof(stickBytes));
}

/* Called after IOP reset/loading, when the previous RPC context is gone. */
void launcherXboxStart(int moduleLoaded)
{
    launcherXboxStop();
    memset(&client, 0, sizeof(client));
    memset(rawDiagnostics, 0, sizeof(rawDiagnostics));
    pending = bound = retry = slot = 0;
    command = 1;
    enabled = moduleLoaded;
}

int launcherXboxConnected(void)
{
    /* Launch preparation can take longer than the UI polling interval.
     * Use the last device status here; polling expires stale input separately.
     */
    return connected[0] || connected[1];
}

u32 launcherXboxPoll(void)
{
    clock_t now = clock();
    int i;
    if (!enabled) return 0;
    for (i = 0; i < 2; i++) {
        if (now-updated[i] >= CLOCKS_PER_SEC/2) {
            buttons[i] = 0;
            connected[i] = 0;
        }
    }
    if (pending) {
        if (SifCheckStatRpc(&client)) return buttons[0] | buttons[1];
        pending = 0;
        if (!bound) {
            bound = client.server != NULL;
            if (!bound) retry = 60;
        } else if (command == 1) {
            memcpy(rawDiagnostics[slot], response, 72);
            connected[slot] = (response[0] || response[1]) && response[4] && response[5];
            if (!connected[slot]) buttons[slot] = 0;
            updated[slot] = now;
            command = 2;
        } else {
            buttons[slot] = connected[slot] ? decodeButtons(response) : 0;
            if (connected[slot]) {
                stickBytes[slot][0] = response[2];
                stickBytes[slot][1] = response[3];
                stickBytes[slot][2] = response[4];
                stickBytes[slot][3] = response[5];
            } else {
                stickBytes[slot][0] = stickBytes[slot][1] = stickBytes[slot][2] = stickBytes[slot][3] = 128;
            }
            updated[slot] = now;
            slot ^= 1;
            command = 1;
        }
    }
    if (!bound) {
        if (retry > 0) retry--;
        else if (SifBindRpc(&client, 0x18e38791, SIF_RPC_M_NOWAIT) >= 0) pending = 1;
        else retry = 60;
    } else {
        memset(request, 0, sizeof(request));
        memset(response, 0, sizeof(response));
        request[0] = slot;
        if (SifCallRpc(&client, command, SIF_RPC_M_NOWAIT, request, 1,
                       response, command == 1 ? 72 : 18, NULL, NULL) >= 0)
            pending = 1;
        else {
            buttons[slot] = 0;
            connected[slot] = 0;
        }
    }
    return buttons[0] | buttons[1];
}
