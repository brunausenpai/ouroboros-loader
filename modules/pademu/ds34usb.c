#include "types.h"
#include "loadcore.h"
#include "stdio.h"
#include "sifrpc.h"
#include "sysclib.h"
#include "usbd.h"
#include "usbd_macro.h"
#include "thbase.h"
#include "thsemap.h"
#include "ds34usb.h"
#include "sys_utils.h"
#include "padmacro.h"
#include "xbox360.h"
#include "intrman.h"
#ifndef ULTIMATE2C_MENU
#include "usb_player_order.h"
static unsigned int player_preference;
static unsigned short player_vendor[4],player_product[4];
static unsigned char player_identity[4];
void ds34usb_set_player_order(unsigned int preference)
{
    player_preference=usbPlayerValid(preference);
}
#endif

// #define DPRINTF(x...) printf(x)
#define DPRINTF(x...)

#define REQ_USB_OUT (USB_DIR_OUT | USB_TYPE_CLASS | USB_RECIP_INTERFACE)
#define REQ_USB_IN  (USB_DIR_IN | USB_TYPE_CLASS | USB_RECIP_INTERFACE)

#define MAX_PADS 4

static u8 output_01_report[] =
    {
        0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x02,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00};

static u8 led_patterns[][2] =
    {
        {0x1C, 0x02},
        {0x1A, 0x04},
        {0x16, 0x08},
        {0x0E, 0x10},
};

static u8 power_level[] =
    {
        0x00, 0x00, 0x02, 0x06, 0x0E, 0x1E};

static u8 rgbled_patterns[][2][3] =
    {
        {{0x00, 0x00, 0x10}, {0x00, 0x00, 0x7F}}, // light blue/blue
        {{0x00, 0x10, 0x00}, {0x00, 0x7F, 0x00}}, // light green/green
        {{0x10, 0x10, 0x00}, {0x7F, 0x7F, 0x00}}, // light yellow/yellow
        {{0x00, 0x10, 0x10}, {0x00, 0x7F, 0x7F}}, // light cyan/cyan
};

static u8 usb_buf[MAX_BUFFER_SIZE + 32] __attribute((aligned(4))) = {0};

int usb_probe(int devId);
int usb_connect(int devId);
int usb_disconnect(int devId);

static void usb_release(int pad);
static void usb_config_set(int result, int count, void *arg);

#ifdef ULTIMATE2C_MENU
UsbDriver usb_driver = {NULL, NULL, "ultimate2c", usb_probe, usb_connect, usb_disconnect};
static unsigned short menu_receiver_product[4];
static unsigned short menu_receiver_vendor[4];
#else
UsbDriver usb_driver = {NULL, NULL, "ds34usb", usb_probe, usb_connect, usb_disconnect};
#endif

static void DS3USB_init(int pad);
static void readReport(u8 *data, int pad);
static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad);

ds34usb_device ds34pad[MAX_PADS];
static u8 xbox_interface_number[4];
static u8 xbox_input[4][64] __attribute__((aligned(4)));
static u8 xbox_input_size[4];
static u8 xbox_output[4][8] __attribute__((aligned(4)));
static unsigned int xbox_generation[4];
static u8 xbox_read_pending[4], xbox_write_pending[4], xbox_guide[4];

static void xbox_read_start(int port);
static void xbox_output_done(int result, int bytes, void *arg)
{
    unsigned int token = (unsigned int)arg, port = token & 3;
    if ((token >> 2) == xbox_generation[port]) xbox_write_pending[port] = 0;
}

static void xbox_input_done(int result, int bytes, void *arg)
{
    unsigned int token = (unsigned int)arg, port = token & 3;
    ds34usb_device *pad = &ds34pad[port];
    struct ds2report translated;
    int state;
    if ((token >> 2) != xbox_generation[port]) return;
    xbox_read_pending[port] = 0;
    if (pad->devId < 0 || !(pad->status & DS34USB_STATE_RUNNING)) return;
    if (result == USB_RC_OK && xbox360_translate(xbox_input[port], bytes, &translated)) {
        CpuSuspendIntr(&state);
        mips_memcpy(&pad->ds2, &translated, sizeof(translated));
        xbox_guide[port] = (xbox_input[port][3] & 4) != 0;
        CpuResumeIntr(state);
    }
    if (pad->update_rum && !xbox_write_pending[port] && pad->outEndp >= 0) {
        u8 *p = xbox_output[port];
        mips_memset(p, 0, 8);p[1] = 8;p[3] = pad->lrum;p[4] = pad->rrum ? 255 : 0;
        pad->update_rum = 0;
        xbox_write_pending[port] = 1;
        if (UsbInterruptTransfer(pad->outEndp, p, 8, xbox_output_done, arg) != USB_RC_OK)
            xbox_write_pending[port] = 0;
    }
    xbox_read_start(port);
}

static void xbox_read_start(int port)
{
    ds34usb_device *pad = &ds34pad[port];
    if (pad->devId < 0 || xbox_read_pending[port] || !(pad->status & DS34USB_STATE_RUNNING)) return;
    xbox_read_pending[port] = 1;
    if (UsbInterruptTransfer(pad->interruptEndp, xbox_input[port], xbox_input_size[port]==64?64:32,
                             xbox_input_done, (void *)((xbox_generation[port] << 2) | port)) != USB_RC_OK)
        xbox_read_pending[port] = 0;
}

static int is_known_xinput_clone_vid(unsigned short vid, unsigned short pid)
{
    if (vid == 0x045e && (pid == 0x028e || pid == 0x028f)) return 1; /* Microsoft Xbox 360 & clones */
    if (vid == 0x046d && (pid == 0xc21d || pid == 0xc21f)) return 1; /* Logitech F310 / F710 */
    if (vid == 0x2dc8 || vid == 0x3537 || vid == 0x2345 || vid == 0x37d7) return 1; /* 8BitDo, GameSir, Machenike, Flydigi */
    if (vid == 0x0e6f || vid == 0x24c6 || vid == 0x20d6 || vid == 0x0f0d || vid == 0x1532) return 1; /* PDP, PowerA, Hori, Razer */
    return 0;
}

/* Walk descriptor lengths rather than assuming adjacent endpoints. XInput
 * configurations contain vendor descriptors and several unrelated interfaces.
 */
static UsbInterfaceDescriptor *xbox360_interface(int devId)
{
    UsbConfigDescriptor *config = (void *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_CONFIG);
    UsbDeviceDescriptor *device = (void *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    unsigned char *p, *end;
    if (!config) return NULL;
    p = (unsigned char *)config;
    end = p + config->wTotalLength;
    if (config->wTotalLength < config->bLength || config->wTotalLength > 4096) return NULL;
    UsbInterfaceDescriptor *clone = NULL;
    for (; p+2 <= end && p[0] >= 2 && p+p[0] <= end; p += p[0]) {
        /* Standard XInput interface signature (class=0xFF, subclass=0x5D, protocol=0x01) */
        if (p[1] == USB_DT_INTERFACE && p[0] >= 9 &&
            p[5] == 0xff && p[6] == 0x5d && p[7] == 1 && p[3] == 0)
            return (void *)p;
        /* Fallback for known XInput controllers/clones advertising vendor or HID class.
         * Never claims mass storage (0x08), hubs (0x09), or arbitrary generic HID devices.
         */
        if (device && is_known_xinput_clone_vid(device->idVendor, device->idProduct) &&
            p[1] == USB_DT_INTERFACE && p[0] >= 9 && p[3] == 0 && p[4] >= 1 &&
            (p[5] == 0xff || (p[5] == 3 && (device->idVendor == 0x045e || device->idVendor == 0x046d))) && !clone)
            clone = (void *)p;
    }
    return clone;
}

int usb_probe(int devId)
{
    UsbDeviceDescriptor *device = NULL;

    DPRINTF("DS34USB: probe: devId=%i\n", devId);

    device = (UsbDeviceDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    if (device == NULL) {
        DPRINTF("DS34USB: Error - Couldn't get device descriptor\n");
        return 0;
    }

#ifdef ULTIMATE2C_MENU
    /* Accept ANY USB controller exposing a real XInput interface or known XInput clone. */
    return xbox360_interface(devId) != NULL;
#endif

    if (xbox360_interface(devId)) return 1;

    if (device->idVendor == SONY_VID && (device->idProduct == GUITAR_HERO_PS3_PID || device->idProduct == ROCK_BAND_PS3_PID)) {
        return 1;
    }

    if (device->idVendor == DS34_VID &&
        (device->idProduct == DS3_PID || device->idProduct == DS4_PID ||
         device->idProduct == DS4_PID_SLIM || device->idProduct == DS4_PID_DONGLE ||
         device->idProduct == DS5_PID || device->idProduct == DS5_PID_EDGE))
        return 1;

    return 0;
}

int usb_connect(int devId)
{
    int pad, epCount;
    UsbDeviceDescriptor *device;
    UsbConfigDescriptor *config;
    UsbInterfaceDescriptor *interface;
    UsbEndpointDescriptor *endpoint;

    DPRINTF("DS34USB: connect: devId=%i\n", devId);

#ifndef ULTIMATE2C_MENU
    if(player_preference) {
        int active[4];unsigned enabled=0,identity=0;
        device=(void*)UsbGetDeviceStaticDescriptor(devId,NULL,USB_DT_DEVICE);
        if(!device)return 1;
        for(int i=0;i<4;i++) {
            active[i]=ds34pad[i].devId>=0;
            if(ds34pad[i].enabled)enabled|=1u<<i;
        }
        pad=usbPlayerChoose(player_preference,device->idVendor,device->idProduct,
            player_vendor,player_product,active,player_identity,enabled,&identity);
        if(pad>=0)player_identity[pad]=identity;
        if(pad<0)pad=MAX_PADS;
    } else
#endif
    for (pad = 0; pad < MAX_PADS; pad++) {
        if (ds34pad[pad].devId == -1 && ds34pad[pad].enabled)
            break;
    }

    if (pad >= MAX_PADS) {
        DPRINTF("DS34USB: Error - only %d device allowed !\n", MAX_PADS);
        return 1;
    }

    PollSema(ds34pad[pad].sema);

    ds34pad[pad].devId = devId;

    ds34pad[pad].status = DS34USB_STATE_AUTHORIZED;

    ds34pad[pad].controlEndp = UsbOpenEndpoint(devId, NULL);

    device = (UsbDeviceDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    config = (UsbConfigDescriptor *)UsbGetDeviceStaticDescriptor(devId, device, USB_DT_CONFIG);
#ifndef ULTIMATE2C_MENU
    player_vendor[pad]=device->idVendor;player_product[pad]=device->idProduct;
#endif
    interface = (UsbInterfaceDescriptor *)((char *)config + config->bLength);

    UsbInterfaceDescriptor *xinterface = xbox360_interface(devId);
    if (xinterface) {
#ifdef ULTIMATE2C_MENU
        menu_receiver_product[pad] = device->idProduct;
        menu_receiver_vendor[pad] = device->idVendor;
#endif
        unsigned char *p = (unsigned char *)xinterface + xinterface->bLength;
        unsigned char *end = (unsigned char *)config + config->wTotalLength;
        ds34pad[pad].type = XBOX360;
        xbox_generation[pad]++;
        xbox_read_pending[pad] = xbox_write_pending[pad] = xbox_guide[pad] = 0;
        xbox_interface_number[pad] = xinterface->bInterfaceNumber;
        ds34pad[pad].outEndp = -1;
        for (; p+2 <= end && p[0] >= 2 && p+p[0] <= end && p[1] != USB_DT_INTERFACE; p += p[0]) {
            if (p[1] != USB_DT_ENDPOINT || p[0] < 7 || (p[3] & 3) != USB_ENDPOINT_XFER_INT) continue;
            endpoint = (void *)p;
            if ((p[2] & 0x80) && ds34pad[pad].interruptEndp < 0) {
                ds34pad[pad].interruptEndp = UsbOpenEndpointAligned(devId, endpoint);
                xbox_input_size[pad]=((p[4]|p[5]<<8)&0x7ff)>32?64:32;
            } else if (!(p[2] & 0x80) && ds34pad[pad].outEndp < 0)
                ds34pad[pad].outEndp = UsbOpenEndpointAligned(devId, endpoint);
        }
        /* outEndp is optional (arcade sticks / leverless / rumble-less XInput pads only expose IN) */
        if (ds34pad[pad].interruptEndp < 0) {
            usb_release(pad);
            return 1;
        }
        ds34pad[pad].status |= DS34USB_STATE_CONNECTED;
        UsbSetDeviceConfiguration(ds34pad[pad].controlEndp, config->bConfigurationValue, usb_config_set, (void *)pad);
        SignalSema(ds34pad[pad].sema);
        return 0;
    }

    if (device->idProduct == DS3_PID) {
        ds34pad[pad].type = DS3;
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idProduct == GUITAR_HERO_PS3_PID) {
        ds34pad[pad].type = GUITAR_GH;
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idProduct == ROCK_BAND_PS3_PID) {
        ds34pad[pad].type = GUITAR_RB;
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idProduct == DS5_PID || device->idProduct == DS5_PID_EDGE) {
        ds34pad[pad].type = DS5;
        epCount = 20;
    } else {
        ds34pad[pad].type = DS4;
        epCount = 20; // ds4 v2 returns interface->bNumEndpoints as 0
    }

    endpoint = (UsbEndpointDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_ENDPOINT);

    do {
        if (endpoint->bmAttributes == USB_ENDPOINT_XFER_INT) {
            if ((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN && ds34pad[pad].interruptEndp < 0) {
                ds34pad[pad].interruptEndp = UsbOpenEndpointAligned(devId, endpoint);
                DPRINTF("DS34USB: register Event endpoint id =%i addr=%02X packetSize=%i\n", ds34pad[pad].interruptEndp, endpoint->bEndpointAddress, (unsigned short int)endpoint->wMaxPacketSizeHB << 8 | endpoint->wMaxPacketSizeLB);
            }
            if ((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_OUT && ds34pad[pad].outEndp < 0) {
                ds34pad[pad].outEndp = UsbOpenEndpointAligned(devId, endpoint);
                DPRINTF("DS34USB: register Output endpoint id =%i addr=%02X packetSize=%i\n", ds34pad[pad].outEndp, endpoint->bEndpointAddress, (unsigned short int)endpoint->wMaxPacketSizeHB << 8 | endpoint->wMaxPacketSizeLB);
            }
        }

        endpoint = (UsbEndpointDescriptor *)((char *)endpoint + endpoint->bLength);

    } while (epCount--);

    if (ds34pad[pad].interruptEndp < 0 || ds34pad[pad].outEndp < 0) {
        usb_release(pad);
        return 1;
    }

    ds34pad[pad].status |= DS34USB_STATE_CONNECTED;

    UsbSetDeviceConfiguration(ds34pad[pad].controlEndp, config->bConfigurationValue, usb_config_set, (void *)pad);
    SignalSema(ds34pad[pad].sema);

    return 0;
}

int usb_disconnect(int devId)
{
    u8 pad;

    DPRINTF("DS34USB: disconnect: devId=%i\n", devId);

    for (pad = 0; pad < MAX_PADS; pad++) {
        if (ds34pad[pad].devId == devId)
            break;
    }

    if (pad < MAX_PADS)
        usb_release(pad);

    return 0;
}

static void usb_release(int pad)
{
    if (ds34pad[pad].type == XBOX360) {
        /* Invalidate callbacks before closing endpoints. */
        xbox_generation[pad]++;
        xbox_read_pending[pad] = xbox_write_pending[pad] = xbox_guide[pad] = 0;
        ds34pad[pad].status = DS34USB_STATE_DISCONNECTED;
        ds34pad[pad].ds2.nButtonState = 0xffff;
    }
    PollSema(ds34pad[pad].sema);

    if (ds34pad[pad].interruptEndp >= 0)
        UsbCloseEndpoint(ds34pad[pad].interruptEndp);

    if (ds34pad[pad].outEndp >= 0)
        UsbCloseEndpoint(ds34pad[pad].outEndp);

    ds34pad[pad].controlEndp = -1;
    ds34pad[pad].interruptEndp = -1;
    ds34pad[pad].outEndp = -1;
    ds34pad[pad].devId = -1;
    ds34pad[pad].status = DS34USB_STATE_DISCONNECTED;

    SignalSema(ds34pad[pad].sema);
}

static int usb_resulCode;
static int usb_report_bytes;
static u8 xbox_init[4][32] __attribute__((aligned(4)));
static u8 xbox_capabilities[4][32] __attribute__((aligned(4)));

static void usb_data_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    // DPRINTF("DS34USB: usb_data_cb: res %d, bytes %d, arg %p \n", resultCode, bytes, arg);

    usb_resulCode = resultCode;
    usb_report_bytes = bytes;

    SignalSema(ds34pad[pad].sema);
}

static void usb_cmd_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    // DPRINTF("DS34USB: usb_cmd_cb: res %d, bytes %d, arg %p \n", resultCode, bytes, arg);

    SignalSema(ds34pad[pad].cmd_sema);
}

static void usb_config_set(int result, int count, void *arg)
{
    int pad = (int)arg;
    u8 led[4];

    PollSema(ds34pad[pad].sema);

    if (result != USB_RC_OK) {
        SignalSema(ds34pad[pad].sema);
        return;
    }
    ds34pad[pad].status |= DS34USB_STATE_CONFIGURED;

    if (ds34pad[pad].type == XBOX360) {
        /* No DS3 HID feature report may be sent to an XInput device. */
        /* XInput capabilities query also wakes wired clones after IOP reset.
         * It is asynchronous and has a buffer separate from the LED packet.
         */
        UsbControlTransfer(ds34pad[pad].controlEndp,
                           USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
                           1, 0x0100, xbox_interface_number[pad], 20,
                           xbox_capabilities[pad], NULL, NULL);
        xbox_init[pad][0] = 1; xbox_init[pad][1] = 3; xbox_init[pad][2] = 6 + pad;
        if (ds34pad[pad].outEndp >= 0)
            UsbInterruptTransfer(ds34pad[pad].outEndp, xbox_init[pad], 3, NULL, NULL);
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        xbox_read_start(pad);
        SignalSema(ds34pad[pad].sema);
        return;
    }

    if (ds34pad[pad].type == DS3) {
        DS3USB_init(pad);
        DelayThread(10000);
        led[0] = led_patterns[pad][1];
        led[3] = 0;
    } else if (ds34pad[pad].type == DS4 || ds34pad[pad].type == DS5) {
        led[0] = rgbled_patterns[pad][1][0];
        led[1] = rgbled_patterns[pad][1][1];
        led[2] = rgbled_patterns[pad][1][2];
        led[3] = 0;
    }

    LEDRumble(led, 0, 0, pad);

    ds34pad[pad].status |= DS34USB_STATE_RUNNING;

    SignalSema(ds34pad[pad].sema);
}

static void DS3USB_init(int pad)
{
    usb_buf[0] = 0x42;
    usb_buf[1] = 0x0c;
    usb_buf[2] = 0x00;
    usb_buf[3] = 0x00;

    UsbControlTransfer(ds34pad[pad].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0xF4, 0, 4, usb_buf, NULL, NULL);
}

#define MAX_DELAY 10

static void readReport(u8 *data, int pad_idx)
{
    ds34usb_device *pad = &ds34pad[pad_idx];
    if (pad->type == XBOX360) {
        if (xbox360_translate(data, usb_report_bytes, &pad->ds2))
            padMacroPerform(&pad->ds2, (data[3] & 4) != 0);
        return;
    }
    if (pad->type == GUITAR_GH || pad->type == GUITAR_RB) {
        struct ds3guitarreport *report;

        report = (struct ds3guitarreport *)data;

        translate_pad_guitar(report, &pad->ds2, pad->type == GUITAR_GH);
        padMacroPerform(&pad->ds2, report->PSButton);
    }
    if (data[0]) {

        if (pad->type == DS3) {
            struct ds3report *report;

            report = (struct ds3report *)&data[2];

            if (report->RightStickX == 0 && report->RightStickY == 0) // ledrumble cmd causes null report sometime
                return;

            pad->data[0] = ~report->ButtonStateL;
            pad->data[1] = ~report->ButtonStateH;

            translate_pad_ds3(report, &pad->ds2, 0);
            padMacroPerform(&pad->ds2, report->PSButton);
            if (report->PSButton) {                                    // display battery level
                if (report->Select && (pad->btn_delay == MAX_DELAY)) { // PS + SELECT
                    if (pad->analog_btn < 2)                           // unlocked mode
                        pad->analog_btn = !pad->analog_btn;

                    pad->oldled[0] = led_patterns[pad_idx][(pad->analog_btn & 1)];
                    pad->btn_delay = 1;
                } else {
                    if (report->Power <= 0x05)
                        pad->oldled[0] = power_level[report->Power];

                    if (pad->btn_delay < MAX_DELAY)
                        pad->btn_delay++;
                }
            } else {
                pad->oldled[0] = led_patterns[pad_idx][(pad->analog_btn & 1)];

                if (pad->btn_delay > 0)
                    pad->btn_delay--;
            }

            if (report->Power == 0xEE) // charging
                pad->oldled[3] = 1;
            else
                pad->oldled[3] = 0;

        } else if (pad->type == DS4) {
            struct ds4report *report;
            report = (struct ds4report *)data;
            translate_pad_ds4(report, &pad->ds2, 1);
            padMacroPerform(&pad->ds2, report->PSButton);

            if (report->PSButton) {                                   // display battery level
                if (report->Share && (pad->btn_delay == MAX_DELAY)) { // PS + Share
                    if (pad->analog_btn < 2)                          // unlocked mode
                        pad->analog_btn = !pad->analog_btn;

                    pad->oldled[0] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][0];
                    pad->oldled[1] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][1];
                    pad->oldled[2] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][2];
                    pad->btn_delay = 1;
                } else {
                    pad->oldled[0] = report->Battery;
                    pad->oldled[1] = 0;
                    pad->oldled[2] = 0;

                    if (pad->btn_delay < MAX_DELAY)
                        pad->btn_delay++;
                }
            } else {
                pad->oldled[0] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][0];
                pad->oldled[1] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][1];
                pad->oldled[2] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][2];

                if (pad->btn_delay > 0)
                    pad->btn_delay--;
            }

            if (report->Power != 0xB && report->Usb_plugged) // charging
                pad->oldled[3] = 1;
            else
                pad->oldled[3] = 0;
        } else if (pad->type == DS5 && data[0] == 0x01) {
            /* PS5 DualSense / DualSense Edge USB HID Report 0x01 */
            u8 dpad = data[8] & 0x0F;
            u8 b8 = data[8], b9 = data[9], b10 = data[10];
            unsigned int btns = 0;
            if (dpad == 0 || dpad == 1 || dpad == 7) btns |= DS2ButtonUp;
            if (dpad == 1 || dpad == 2 || dpad == 3) btns |= DS2ButtonRight;
            if (dpad == 3 || dpad == 4 || dpad == 5) btns |= DS2ButtonDown;
            if (dpad == 5 || dpad == 6 || dpad == 7) btns |= DS2ButtonLeft;
            if (b8 & 0x10) btns |= DS2ButtonSquare;
            if (b8 & 0x20) btns |= DS2ButtonCross;
            if (b8 & 0x40) btns |= DS2ButtonCircle;
            if (b8 & 0x80) btns |= DS2ButtonTriangle;
            if (b9 & 0x01) btns |= DS2ButtonL1;
            if (b9 & 0x02) btns |= DS2ButtonR1;
            if ((b9 & 0x04) || data[5] > 30) btns |= DS2ButtonL2;
            if ((b9 & 0x08) || data[6] > 30) btns |= DS2ButtonR2;
            if (b9 & 0x10) btns |= DS2ButtonSelect;
            if (b9 & 0x20) btns |= DS2ButtonStart;
            if (b9 & 0x40) btns |= DS2ButtonL3;
            if (b9 & 0x80) btns |= DS2ButtonR3;
            pad->ds2.nButtonState = (unsigned short)~btns;
            pad->ds2.LeftStickX  = data[1];
            pad->ds2.LeftStickY  = data[2];
            pad->ds2.RightStickX = data[3];
            pad->ds2.RightStickY = data[4];
            pad->ds2.PressureRight    = (btns & DS2ButtonRight) ? 255 : 0;
            pad->ds2.PressureLeft     = (btns & DS2ButtonLeft) ? 255 : 0;
            pad->ds2.PressureUp       = (btns & DS2ButtonUp) ? 255 : 0;
            pad->ds2.PressureDown     = (btns & DS2ButtonDown) ? 255 : 0;
            pad->ds2.PressureTriangle = (btns & DS2ButtonTriangle) ? 255 : 0;
            pad->ds2.PressureCircle   = (btns & DS2ButtonCircle) ? 255 : 0;
            pad->ds2.PressureCross    = (btns & DS2ButtonCross) ? 255 : 0;
            pad->ds2.PressureSquare   = (btns & DS2ButtonSquare) ? 255 : 0;
            pad->ds2.PressureL1       = (btns & DS2ButtonL1) ? 255 : 0;
            pad->ds2.PressureR1       = (btns & DS2ButtonR1) ? 255 : 0;
            pad->ds2.PressureL2       = data[5];
            pad->ds2.PressureR2       = data[6];
            padMacroPerform(&pad->ds2, (b10 & 0x01) != 0);
        }
        if (pad->btn_delay > 0) {
            pad->update_rum = 1;
        }
    }
}

static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad)
{
    int ret = 0;

    PollSema(ds34pad[pad].cmd_sema);

    mips_memset(usb_buf, 0, sizeof(usb_buf));

    if (ds34pad[pad].type == XBOX360) {
        if (ds34pad[pad].outEndp >= 0) {
            usb_buf[1] = 8;
            usb_buf[3] = lrum;
            usb_buf[4] = rrum ? 255 : 0;
            ret = UsbInterruptTransfer(ds34pad[pad].outEndp, usb_buf, 8, usb_cmd_cb, (void *)pad);
        } else {
            SignalSema(ds34pad[pad].cmd_sema);
        }
    } else if (ds34pad[pad].type == DS5) {
        if (ds34pad[pad].outEndp >= 0) {
            usb_buf[0] = 0x02;
            usb_buf[1] = 0x03; /* valid_flag0: rumble */
            usb_buf[2] = 0x04; /* valid_flag1: lightbar */
            usb_buf[3] = rrum ? 255 : 0;
            usb_buf[4] = lrum;
            usb_buf[45] = led[0];
            usb_buf[46] = led[1];
            usb_buf[47] = led[2];
            ret = UsbInterruptTransfer(ds34pad[pad].outEndp, usb_buf, 48, usb_cmd_cb, (void *)pad);
        } else {
            SignalSema(ds34pad[pad].cmd_sema);
        }
    } else if (ds34pad[pad].type == DS3) {
        mips_memcpy(usb_buf, output_01_report, sizeof(output_01_report));

        usb_buf[1] = 0xFE; // rt
        usb_buf[2] = rrum; // rp
        usb_buf[3] = 0xFE; // lt
        usb_buf[4] = lrum; // lp

        usb_buf[9] = led[0] & 0x7F; // LED Conf

        if (led[3]) // means charging, so blink
        {
            usb_buf[13] = 0x32;
            usb_buf[18] = 0x32;
            usb_buf[23] = 0x32;
            usb_buf[28] = 0x32;
        }

        ret = UsbControlTransfer(ds34pad[pad].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_SET_REPORT_OUTPUT << 8) | 0x01, 0, sizeof(output_01_report), usb_buf, usb_cmd_cb, (void *)pad);
    } else if (ds34pad[pad].type == DS4) {
        usb_buf[0] = 0x05;
        usb_buf[1] = 0xFF;

        usb_buf[4] = rrum * 255; // ds4 has full control
        usb_buf[5] = lrum;

        usb_buf[6] = led[0]; // r
        usb_buf[7] = led[1]; // g
        usb_buf[8] = led[2]; // b

        if (led[3]) // means charging, so blink
        {
            usb_buf[9] = 0x80;  // Time to flash bright (255 = 2.5 seconds)
            usb_buf[10] = 0x80; // Time to flash dark (255 = 2.5 seconds)
        }

        ret = UsbInterruptTransfer(ds34pad[pad].outEndp, usb_buf, 32, usb_cmd_cb, (void *)pad);
    }

    ds34pad[pad].oldled[0] = led[0];
    ds34pad[pad].oldled[1] = led[1];
    ds34pad[pad].oldled[2] = led[2];
    ds34pad[pad].oldled[3] = led[3];

    return ret;
}

static unsigned int timeout(void *arg)
{
    int sema = (int)arg;
    iSignalSema(sema);
    return 0;
}

static void TransferWait(int sema)
{
    iop_sys_clock_t cmd_timeout;

    cmd_timeout.lo = 200000;
    cmd_timeout.hi = 0;

    if (SetAlarm(&cmd_timeout, timeout, (void *)sema) == 0) {
        WaitSema(sema);
        CancelAlarm(timeout, NULL);
    }
}

void ds34usb_set_rumble(u8 lrum, u8 rrum, int port)
{
    if (ds34pad[port].type == XBOX360) {
        ds34pad[port].lrum = lrum;ds34pad[port].rrum = rrum;
        ds34pad[port].update_rum = 1;
        return;
    }
    WaitSema(ds34pad[port].sema);

    ds34pad[port].update_rum = 1;
    ds34pad[port].lrum = lrum;
    ds34pad[port].rrum = rrum;

    SignalSema(ds34pad[port].sema);
}

int ds34usb_get_data(u8 *dst, int size, int port)
{
    int ret = 0;

    if (ds34pad[port].type == XBOX360) {
        struct ds2report snapshot;
        int state, guide;
        /* This runs in the game's SIO2 hook: never wait for USB here.
         * A single continuous interrupt transfer owns a dedicated buffer.
         */
        CpuSuspendIntr(&state);
        mips_memcpy(&snapshot, &ds34pad[port].ds2, sizeof(snapshot));
        guide = xbox_guide[port];
        CpuResumeIntr(state);
        padMacroPerform(&snapshot, guide);
        if (size > sizeof(snapshot)) size = sizeof(snapshot);
        mips_memcpy(dst, &snapshot, size);
        return ds34pad[port].analog_btn & 1;
    }

    WaitSema(ds34pad[port].sema);

    PollSema(ds34pad[port].sema);

    ret = UsbInterruptTransfer(ds34pad[port].interruptEndp, usb_buf, MAX_BUFFER_SIZE, usb_data_cb, (void *)port);

    if (ret == USB_RC_OK) {
        TransferWait(ds34pad[port].sema);
        if (!usb_resulCode)
            readReport(usb_buf, port);

        usb_resulCode = 1;
    } else {
        DPRINTF("DS34USB: ds34usb_get_data usb transfer error %d\n", ret);
    }

    mips_memcpy(dst, ds34pad[port].data, size);
    ret = ds34pad[port].analog_btn & 1;

    if (ds34pad[port].update_rum) {
        ret = LEDRumble(ds34pad[port].oldled, ds34pad[port].lrum, ds34pad[port].rrum, port);
        if (ret == USB_RC_OK)
            TransferWait(ds34pad[port].cmd_sema);
        else
            DPRINTF("DS34USB: LEDRumble usb transfer error %d\n", ret);

        ds34pad[port].update_rum = 0;
    }

    SignalSema(ds34pad[port].sema);

    return ds34pad[port].type == XBOX360 ? (ds34pad[port].analog_btn & 1) : ret;
}

void ds34usb_set_mode(int mode, int lock, int port)
{
    if (lock == 3)
        ds34pad[port].analog_btn = 3;
    else
        ds34pad[port].analog_btn = mode;
}

void ds34usb_reset()
{
    int pad;

    for (pad = 0; pad < MAX_PADS; pad++)
        usb_release(pad);
}

int ds34usb_get_status(int port)
{
    int ret,state;
    /* Queried inside the game's SIO2 hook. USB configuration callbacks may
     * own the transport semaphore: never wait for them from this path. */
    CpuSuspendIntr(&state);
    ret=ds34pad[port].status;
    CpuResumeIntr(state);
    return ret;
}

int ds34usb_get_model(int port)
{
    int ret,state,type;
    CpuSuspendIntr(&state);
    type=ds34pad[port].type;
    CpuResumeIntr(state);
    if (type == GUITAR_GH || type == GUITAR_RB) {
        ret = MODEL_GUITAR;
    } else {
        ret = MODEL_PS2;
    }
    return ret;
}

int ds34usb_init(u8 pads, u8 options)
{
    int pad;

    for (pad = 0; pad < MAX_PADS; pad++) {
        ds34pad[pad].status = 0;
        ds34pad[pad].devId = -1;
        ds34pad[pad].oldled[0] = 0;
        ds34pad[pad].oldled[1] = 0;
        ds34pad[pad].oldled[2] = 0;
        ds34pad[pad].oldled[3] = 0;
        ds34pad[pad].lrum = 0;
        ds34pad[pad].rrum = 0;
        ds34pad[pad].update_rum = 1;
        ds34pad[pad].sema = -1;
        ds34pad[pad].cmd_sema = -1;
        ds34pad[pad].controlEndp = -1;
        ds34pad[pad].interruptEndp = -1;
        ds34pad[pad].outEndp = -1;
        ds34pad[pad].enabled = (pads >> pad) & 1;
        ds34pad[pad].type = 0;

        ds34pad[pad].data[0] = 0xFF;
        ds34pad[pad].data[1] = 0xFF;
        ds34pad[pad].analog_btn = 0;

        mips_memset(&ds34pad[pad].data[2], 0x7F, 4);
        mips_memset(&ds34pad[pad].data[6], 0x00, 12);

        ds34pad[pad].sema = CreateMutex(IOP_MUTEX_UNLOCKED);
        ds34pad[pad].cmd_sema = CreateMutex(IOP_MUTEX_UNLOCKED);

        if (ds34pad[pad].sema < 0 || ds34pad[pad].cmd_sema < 0) {
            DPRINTF("DS34USB: Failed to allocate I/O semaphore.\n");
            return 0;
        }
    }

    if (UsbRegisterDriver(&usb_driver) != USB_RC_OK) {
        DPRINTF("DS34USB: Error registering USB devices\n");
        return 0;
    }

    return 1;
}
