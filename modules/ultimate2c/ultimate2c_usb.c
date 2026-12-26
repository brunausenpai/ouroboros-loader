/* Menu service for inspected 8BitDo and Machenike XInput receivers.
 * Reuses the proven native transport in a separate IRX. No game SIO2 hooks.
 */
#define ULTIMATE2C_MENU 1
#include "../pademu/ds34usb.c"
#include <sifrpc.h>
#include <thbase.h>

IRX_ID("ultimate2c_usb", 1, 0);
static SifRpcDataQueue_t rpcQueue __attribute__((aligned(16)));
static SifRpcServerData_t rpcServer __attribute__((aligned(16)));
static unsigned char rpcBuffer[128] __attribute__((aligned(16)));

static void *ultimateRpc(int cmd, void *buffer, int size)
{
    unsigned char *out = buffer;
    int port = out[0];
    if (port < 0 || port >= 2) return buffer;
    if (cmd == 1) {
        int state = ds34usb_get_status(port);
        mips_memset(out, 0, 72);
        if (state & DS34USB_STATE_RUNNING) {
            out[0]=menu_receiver_vendor[port]&255;out[1]=menu_receiver_vendor[port]>>8;
            out[2]=menu_receiver_product[port]&255;out[3]=menu_receiver_product[port]>>8;
            out[4]=1;out[5]=20;
            int interrupts;
            CpuSuspendIntr(&interrupts);
            mips_memcpy(out+8,xbox_input[port],32);
            CpuResumeIntr(interrupts);
        }
    } else if (cmd == 2) {
        if (ds34usb_get_status(port) & DS34USB_STATE_RUNNING)
            ds34usb_get_data(out,18,port);
        else {
            mips_memset(out,0,18);out[0]=out[1]=255;
            out[2]=out[3]=out[4]=out[5]=128;
        }
    }
    return buffer;
}

static void ultimateRpcThread(void *arg)
{
    SifInitRpc(0);
    SifSetRpcQueue(&rpcQueue, GetThreadId());
    SifRegisterRpc(&rpcServer,0x18e38792,ultimateRpc,rpcBuffer,NULL,NULL,&rpcQueue);
    SifRpcLoop(&rpcQueue);
}

int _start(int argc, char **argv)
{
    padMacroInit(0);
    if(!ds34usb_init(3,0))return MODULE_NO_RESIDENT_END;
    iop_thread_t thread;
    mips_memset(&thread,0,sizeof(thread));
    thread.attr=TH_C;thread.thread=ultimateRpcThread;
    thread.priority=40;thread.stacksize=0x1000;
    int id=CreateThread(&thread);
    if(id<0)return MODULE_NO_RESIDENT_END;
    if(StartThread(id,NULL)<0)return MODULE_NO_RESIDENT_END;
    return MODULE_RESIDENT_END;
}
