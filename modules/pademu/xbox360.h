#ifndef OPL_XBOX360_H
#define OPL_XBOX360_H
/* Wired XInput report, translated into the native PADEMU DS2 structure. */
static unsigned char xbox360_axis(const unsigned char *p, int invert)
{
    int value = (short)(p[0] | (p[1] << 8));
    if (invert) value = -1 - value;
    return (unsigned char)((value + 32768) >> 8);
}

static int xbox360_translate(const unsigned char *p, int size, struct ds2report *out)
{
    unsigned int buttons = 0;
    if (size < 20 || p[0] != 0 || p[1] < 20 || p[1] > 32) return 0;
    if (p[2] & 0x01) buttons |= DS2ButtonUp;
    if (p[2] & 0x02) buttons |= DS2ButtonDown;
    if (p[2] & 0x04) buttons |= DS2ButtonLeft;
    if (p[2] & 0x08) buttons |= DS2ButtonRight;
    if (p[2] & 0x10) buttons |= DS2ButtonStart;
    if (p[2] & 0x20) buttons |= DS2ButtonSelect;
    if (p[2] & 0x40) buttons |= DS2ButtonL3;
    if (p[2] & 0x80) buttons |= DS2ButtonR3;
    if (p[3] & 0x01) buttons |= DS2ButtonL1;
    if (p[3] & 0x02) buttons |= DS2ButtonR1;
    if (p[3] & 0x10) buttons |= DS2ButtonCross;
    if (p[3] & 0x20) buttons |= DS2ButtonCircle;
    if (p[3] & 0x40) buttons |= DS2ButtonSquare;
    if (p[3] & 0x80) buttons |= DS2ButtonTriangle;
    if (p[4] > 30) buttons |= DS2ButtonL2;
    if (p[5] > 30) buttons |= DS2ButtonR2;
    out->nButtonState = (unsigned short)~buttons;
    out->LeftStickX = xbox360_axis(p+6, 0);
    out->LeftStickY = xbox360_axis(p+8, 1);
    out->RightStickX = xbox360_axis(p+10, 0);
    out->RightStickY = xbox360_axis(p+12, 1);
    out->PressureRight = buttons & DS2ButtonRight ? 255 : 0;
    out->PressureLeft = buttons & DS2ButtonLeft ? 255 : 0;
    out->PressureUp = buttons & DS2ButtonUp ? 255 : 0;
    out->PressureDown = buttons & DS2ButtonDown ? 255 : 0;
    out->PressureTriangle = buttons & DS2ButtonTriangle ? 255 : 0;
    out->PressureCircle = buttons & DS2ButtonCircle ? 255 : 0;
    out->PressureCross = buttons & DS2ButtonCross ? 255 : 0;
    out->PressureSquare = buttons & DS2ButtonSquare ? 255 : 0;
    out->PressureL1 = buttons & DS2ButtonL1 ? 255 : 0;
    out->PressureR1 = buttons & DS2ButtonR1 ? 255 : 0;
    out->PressureL2 = p[4]; out->PressureR2 = p[5];
    return 1;
}
#endif
