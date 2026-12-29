#ifndef NATIVE_PAD_ROUTE_H
#define NATIVE_PAD_ROUTE_H
/* SEND3 bits 8..16 carry input length, bits 0..1 the physical port.
 * Route only pad commands (0x01); memory cards and multitaps pass untouched.
 * Restore the caller's transfer description after the synchronous SIO2 call.
 */
static int usbPlayerNativeTransfer(sio2_transfer_data_t *td,
                                  const unsigned char native[2], Sio2McProc proc)
{
    u32 saved[16], control1[4], control2[4];
    unsigned offset = 0;
    int i, ret;
    for (i = 0; i < 4; i++) {
        control1[i] = td->port_ctrl1[i];
        control2[i] = td->port_ctrl2[i];
    }
    for (i = 0; i < 16; i++) saved[i] = td->regdata[i];
    for (i = 0; i < 16 && saved[i]; i++) {
        unsigned port = saved[i] & 3, size = (saved[i] >> 8) & 511;
        if (!size || offset >= td->in_size || size > td->in_size - offset) break;
        if (port < 2 && native[port] < 2 &&
            (saved[i] & 0xf0) == 0x40 && td->in[offset] == 1) {
            unsigned target = native[port];
            td->regdata[i] = (saved[i] & ~3u) | target;
            td->port_ctrl1[target] = control1[port];
            td->port_ctrl2[target] = control2[port];
        }
        offset += size;
    }
    ret = proc(td);
    for (i = 0; i < 16; i++) td->regdata[i] = saved[i];
    for (i = 0; i < 4; i++) {
        td->port_ctrl1[i] = control1[i];
        td->port_ctrl2[i] = control2[i];
    }
    return ret;
}
#endif
