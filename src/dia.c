/*
  Copyright 2009-2010 volca
  Licenced under Academic Free License version 3.0
  Review OpenUsbLd README & LICENSE files for further details.
*/

#include "include/opl.h"
#include "include/modern_ui.h"
#include "include/dia.h"
#include "include/dialogs.h"
#include "include/gui.h"
#include "include/lang.h"
#include "include/pad.h"
#include "include/renderman.h"
#include "include/fntsys.h"
#include "include/themes.h"
#include "include/util.h"
#include "include/sound.h"

// UI spacing of the dialogues (pixels between consecutive items)
#define UI_SPACING_H      10
#define UI_SPACING_V      2
// spacer ui element width (simulates tab)
#define UI_SPACER_WIDTH   50
// minimal pixel width of spacer
#define UI_SPACER_MINIMAL 30
// length of breaking line in pixels
#define UI_BREAK_LEN      600
// scroll speed (delay in ms!) when in dialogs
#define DIA_SCROLL_SPEED  300
// scroll speed (delay in ms!) when setting int value
#define DIA_INT_SET_SPEED 100

static int screenWidth;
static int screenHeight;
int diaAutoSavePending=0;
static int diaAutoSaveEditing=0;
static int diaValuesChanged(struct UIItem *ui,struct UIItem *before,int count)
{
    if(!before)return 0;
    for(int i=0;i<count;i++) {
        switch(ui[i].type) {
            case UI_INT:case UI_BOOL:case UI_ENUM:
                if(ui[i].intvalue.current!=before[i].intvalue.current)return 1;
                break;
            case UI_STRING:case UI_PASSWORD:
                if(strncmp(ui[i].stringvalue.text,before[i].stringvalue.text,32))return 1;
                break;
            case UI_COLOUR:
                if(memcmp(&ui[i].colourvalue,&before[i].colourvalue,sizeof(ui[i].colourvalue)))return 1;
                break;
            default:break;
        }
    }
    return 0;
}
static int diaAutoAccept(struct UIItem *ui)
{
    if(ui==diaConfig || ui==diaUIConfig || ui==diaNetConfig || ui==diaBlockDevicesConfig ||
       ui==diaCompatConfig || ui==diaVMCConfig || ui==diaGSConfig || ui==diaCheatConfig ||
       ui==diaAudioConfig || ui==diaControllerConfig || ui==diaOSDConfig || ui==diaParentalLockConfig)return 1;
#ifdef PADEMU
    if(ui==diaPadEmuConfig || ui==diaPadMacroConfig)return 1;
#endif
    return 0;
}

// Utility stuff
#define KEYB_MODE   2
#define KEYB_WIDTH  12
#define KEYB_HEIGHT 4
#define KEYB_ITEMS  (KEYB_WIDTH * KEYB_HEIGHT)

static void diaDrawBoundingBox(int x, int y, int w, int h, int focus)
{
    modernUIHighlight(x-5,y,w+10,h+10,focus);
}

int diaShowKeyb(char *text, int maxLen, int hide_text, const char *title)
{
    int i, j, len = strlen(text), selkeyb = 0, x;
    int selchar = 0, selcommand = -1;
    char c[2] = "\0\0", *mask_buffer;
    static const char keyb0[KEYB_ITEMS] = {
        '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=',
        'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']',
        'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '\\',
        'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', '`', ':'};

    static const char keyb1[KEYB_ITEMS] = {
        '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+',
        'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}',
        'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '|',
        'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', '~', '.'};
    const char *keyb = keyb0;

    char *commands[KEYB_HEIGHT] = {_l(_STR_BACKSPACE), _l(_STR_SPACE), _l(_STR_ENTER), _l(_STR_MODE)};
    GSTEXTURE *cmdicons[KEYB_HEIGHT];
    cmdicons[0] = thmGetTexture(SQUARE_ICON);
    cmdicons[1] = thmGetTexture(TRIANGLE_ICON);
    cmdicons[2] = thmGetTexture(START_ICON);
    cmdicons[3] = thmGetTexture(SELECT_ICON);

    rmGetScreenExtents(&screenWidth, &screenHeight);

    if (hide_text) {
        if ((mask_buffer = malloc(maxLen)) != NULL) {
            memset(mask_buffer, '*', len);
            mask_buffer[len] = '\0';
        }
    } else {
        mask_buffer = NULL;
    }

    while (1) {
        readPads();

        rmStartFrame();
        modernUIFrame(title?title:_l(_STR_MENU));

        // Title
        if (title != NULL) {
            /* Title is rendered inside the shared rounded header. */
            // separating line
        }

        // Text
        modernUIPanel(32,98,576,42);
        modernUILabel(gTheme->fonts[0],46,110,548,hide_text?mask_buffer:text,gTheme->textColor);

        // separating line for simpler orientation

        for (j = 0; j < KEYB_HEIGHT; j++) {
            for (i = 0; i < KEYB_WIDTH; i++) {
                c[0] = keyb[i + j * KEYB_WIDTH];

                x = 50 + i * 31;
                if ((i + j * KEYB_WIDTH) == selchar)
                    modernUIRow(x - 5, 166 + 3 * UI_SPACING_H * j, 27, 26, 1, 0);
                else
                    rmDrawRect(x - 5, 166 + 3 * UI_SPACING_H * j, 27, 26, GS_SETREG_RGBA(19, 21, 26, 128));
                fntRenderString(gTheme->fonts[0], x, 170 + 3 * UI_SPACING_H * j, ALIGN_NONE, 0, 0, c, gTheme->uiTextColor);
            }
        }

        // Commands
        for (i = 0; i < KEYB_HEIGHT; i++) {
            modernUIRow(428,166+3*UI_SPACING_H*i,176,26,i==selcommand,0);
            if (cmdicons[i]) {
                int w = (cmdicons[i]->Width * 24) / cmdicons[i]->Height;
                int h = 24;
                rmDrawPixmap(cmdicons[i], 436, 170 + 3 * UI_SPACING_H * i, ALIGN_NONE, w, h, SCALING_RATIO, gDefaultCol);
            }

            x = 477;
            modernUILabel(gTheme->fonts[0], x, 170 + 3 * UI_SPACING_H * i, 122, commands[i], gTheme->uiTextColor);
        }

        guiDrawIconAndText(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, _STR_CANCEL, gTheme->fonts[0], 480, 448, gTheme->textColor);

        rmEndFrame();

        if (getKey(KEY_LEFT)) {
            sfxPlay(SFX_CURSOR);
            if (selchar > -1) {
                if (selchar % KEYB_WIDTH)
                    selchar--;
                else {
                    selcommand = selchar / KEYB_WIDTH;
                    selchar = -1;
                }
            } else {
                selchar = (selcommand + 1) * KEYB_WIDTH - 1;
                selcommand = -1;
            }
        } else if (getKey(KEY_RIGHT)) {
            sfxPlay(SFX_CURSOR);
            if (selchar > -1) {
                if ((selchar + 1) % KEYB_WIDTH)
                    selchar++;
                else {
                    selcommand = selchar / KEYB_WIDTH;
                    selchar = -1;
                }
            } else {
                selchar = selcommand * KEYB_WIDTH;
                selcommand = -1;
            }
        } else if (getKey(KEY_UP)) {
            sfxPlay(SFX_CURSOR);
            if (selchar > -1)
                selchar = (selchar + KEYB_ITEMS - KEYB_WIDTH) % KEYB_ITEMS;
            else
                selcommand = (selcommand + KEYB_HEIGHT - 1) % KEYB_HEIGHT;
        } else if (getKey(KEY_DOWN)) {
            sfxPlay(SFX_CURSOR);
            if (selchar > -1)
                selchar = (selchar + KEYB_WIDTH) % KEYB_ITEMS;
            else
                selcommand = (selcommand + 1) % KEYB_HEIGHT;
        } else if (getKeyOn(gSelectButton)) {
            if (len < (maxLen - 1) && selchar > -1) {
                sfxPlay(SFX_CONFIRM);
                if (mask_buffer != NULL) {
                    mask_buffer[len] = '*';
                    mask_buffer[len + 1] = '\0';
                }

                len++;
                c[0] = keyb[selchar];
                strcat(text, c);
            } else if (selcommand == 0) {
                sfxPlay(SFX_CANCEL);
                if (len > 0) { // BACKSPACE
                    len--;
                    text[len] = 0;
                    if (mask_buffer != NULL)
                        mask_buffer[len] = '\0';
                }
            } else if (selcommand == 1) {
                sfxPlay(SFX_CONFIRM);
                if (len < (maxLen - 1)) { // SPACE
                    if (mask_buffer != NULL) {
                        mask_buffer[len] = '*';
                        mask_buffer[len + 1] = '\0';
                    }

                    len++;
                    c[0] = ' ';
                    strcat(text, c);
                }
            } else if (selcommand == 2) {
                sfxPlay(SFX_CONFIRM);
                if (mask_buffer != NULL)
                    free(mask_buffer);
                return 1; // ENTER
            } else if (selcommand == 3) {
                sfxPlay(SFX_CONFIRM);
                selkeyb = (selkeyb + 1) % KEYB_MODE; // MODE
                if (selkeyb == 0)
                    keyb = keyb0;
                if (selkeyb == 1)
                    keyb = keyb1;
            }
        } else if (getKey(KEY_SQUARE)) {
            if (len > 0) { // BACKSPACE
                sfxPlay(SFX_CANCEL);
                len--;
                text[len] = 0;
                if (mask_buffer != NULL)
                    mask_buffer[len] = '\0';
            }
        } else if (getKeyOn(KEY_L1) || getKeyOn(KEY_R1)) {
            sfxPlay(SFX_CURSOR);
            selkeyb = (selkeyb + 1) % KEYB_MODE;
            keyb = (selkeyb == 0) ? keyb0 : keyb1;
        } else if (getKey(KEY_TRIANGLE)) {
            if (len < (maxLen - 1) && selchar > -1) { // SPACE
                sfxPlay(SFX_CONFIRM);
                if (mask_buffer != NULL) {
                    mask_buffer[len] = '*';
                    mask_buffer[len + 1] = '\0';
                }

                len++;
                c[0] = ' ';
                strcat(text, c);
            }
        } else if (getKeyOn(KEY_START)) {
            sfxPlay(SFX_CONFIRM);
            if (mask_buffer != NULL)
                free(mask_buffer);
            return 1; // ENTER
        } else if (getKeyOn(KEY_SELECT)) {
            selkeyb = (selkeyb + 1) % KEYB_MODE; // MODE
            sfxPlay(SFX_CONFIRM);
            if (selkeyb == 0)
                keyb = keyb0;
            if (selkeyb == 1)
                keyb = keyb1;
        }

        if (getKey(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
            sfxPlay(SFX_CANCEL);
            break;
        }
    }


    if (mask_buffer != NULL)
        free(mask_buffer);

    return 0;
}

static int colPadSettings[16];

static int diaShowColSel(unsigned char *r, unsigned char *g, unsigned char *b)
{
    int selc = 0;
    int ret = 0;
    unsigned char col[3];

    padStoreSettings(colPadSettings);

    col[0] = *r;
    col[1] = *g;
    col[2] = *b;
    setButtonDelay(KEY_LEFT, 1);
    setButtonDelay(KEY_RIGHT, 1);

    while (1) {
        readPads();

        rmStartFrame();
        modernUIFrame(_l(_STR_COLOR_SELECTION));

        // "Color selection"

        // 3 bars representing the colors...
        size_t co;
        int x, y;

        for (co = 0; co < 3; ++co) {
            unsigned char cc[3] = {0, 0, 0};
            cc[co] = col[co];

            x = 75;
            y = 112 + co * 42;

            u64 dcol = GS_SETREG_RGBA(cc[0], cc[1], cc[2], 0x80);

            modernUIRow(x-5,y-4,210,28,selc==co,1);

            rmDrawRect(x + 2, y + 2, 190.0f * (cc[co] * 100 / 255) / 100, 16, dcol);
        }

        // target color itself
        u64 dcol = GS_SETREG_RGBA(col[0], col[1], col[2], 0x80);

        x = 300;
        y = 112;

        rmDrawRect(x, y, 70, 70, GS_SETREG_RGBA(0x60, 0x60, 0x60, 0x80));
        rmDrawRect(x + 5, y + 5, 60, 60, dcol);

        guiDrawIconAndText(gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, _STR_OK, gTheme->fonts[0], 370, 448, gTheme->textColor);
        guiDrawIconAndText(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, _STR_CANCEL, gTheme->fonts[0], 480, 448, gTheme->textColor);

        rmEndFrame();

        if (getKey(KEY_LEFT)) {
            if (col[selc] > 0) {
                col[selc]--;
                sfxPlay(SFX_CURSOR);
            }
        } else if (getKey(KEY_RIGHT)) {
            if (col[selc] < 255) {
                col[selc]++;
                sfxPlay(SFX_CURSOR);
            }
        } else if (getKey(KEY_UP)) {
            if (selc > 0) {
                selc--;
                sfxPlay(SFX_CURSOR);
            }
        } else if (getKey(KEY_DOWN)) {
            if (selc < 2) {
                selc++;
                sfxPlay(SFX_CURSOR);
            }
        } else if (getKeyOn(gSelectButton)) {
            sfxPlay(SFX_CONFIRM);
            *r = col[0];
            *g = col[1];
            *b = col[2];
            ret = 1;
            break;
        } else if (getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
            sfxPlay(SFX_CANCEL);
            ret = 0;
            break;
        }
    }

    padRestoreSettings(colPadSettings);
    return ret;
}



// ----------------------------------------------------------------------------
// --------------------------- Dialogue handling ------------------------------
// ----------------------------------------------------------------------------
static const char *diaGetLocalisedText(const char *def, int id)
{
    if (id >= 0)
        return _l(id);

    return def;
}

/// returns true if the item is controllable (e.g. a value can be changed on it)
static int diaIsControllable(struct UIItem *ui)
{
    return (ui->enabled && ui->visible && (ui->type >= UI_OK));
}

/// returns true if the given item should be preceded with nextline
static int diaShouldBreakLine(struct UIItem *ui)
{
    return (ui->type == UI_SPLITTER || ui->type == UI_OK || ui->type == UI_BREAK);
}

static void diaDrawHint(int text_id)
{
    modernUIHelp(_l(text_id));
}

static int diaMeasuring=0,diaTextLimit=560,diaTextOverride;
static int diaRenderText(int font,int x,int y,short aligned,size_t width,size_t height,const char *value,u64 color)
{
    int available=diaTextLimit;
    if(available>604-x)available=604-x;
    if(available<8)available=8;
    if(diaMeasuring) {
        int w=rmUnScaleX(fntCalcDimensions(font,value?value:""));
        return x+(w<available?w:available);
    }
    return modernUILabel(font,x,y,available,value,color);
}

static int diaIntegerWidth(int font,int minimum,int maximum,int current)
{
    int values[3]={minimum,maximum,current},width=0;
    char text[12];
    for(int i=0;i<3;i++) {
        snprintf(text,sizeof(text),"%d",values[i]);
        int w=rmUnScaleX(fntCalcDimensions(font,text));
        if(w>width)width=w;
    }
    return width+4;
}

/// renders an ui item (either selected or not)
/// sets width and height of the render into the parameters
static void diaRenderItem(int x, int y, struct UIItem *item, int selected, int haveFocus, int *w, int *h)
{
    // Don't draw controllable items that are not visible.
    if (!item->visible && item->type >= UI_LABEL)
        return;

    *h = 18;
    diaTextLimit=item->fixedWidth<0?(-item->fixedWidth*screenWidth/100)-12:604-x;
    int integerWidth=0;
    if(item->type==UI_INT) {
        integerWidth=diaIntegerWidth(gTheme->fonts[0],item->intvalue.min,item->intvalue.max,item->intvalue.current);
        if(diaTextLimit<integerWidth)diaTextLimit=integerWidth;
    }

    if(diaTextOverride>0 && !diaMeasuring)diaTextLimit=diaTextOverride>integerWidth?diaTextOverride:integerWidth;

    // all texts are rendered up from the given point!
    u64 txtcol;

    if (diaIsControllable(item))
        txtcol = gTheme->uiTextColor;
    else
        txtcol = gTheme->textColor;

    // let's see what do we have here?
    switch (item->type) {
        case UI_TERMINATOR:
            return;

        case UI_BUTTON:
        case UI_LABEL: {
            // width is text length in pixels...
            const char *txt = diaGetLocalisedText(item->label.text, item->label.stringId);
            if (txt && strlen(txt))
                *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, txt, txtcol) - x;
            else
                *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, _l(_STR_NOT_SET), txtcol) - x;

            break;
        }

        case UI_SPLITTER: {
            // a line. Thanks to the font rendering, we need to shift up by one font line
            *w = 0;                          // nothing to render at all
            int ypos = y - UI_SPACING_V / 2; //  gsFont->CharHeight +

            // to ODD lines
            ypos &= ~1;

            /* Section spacing is handled by the modern row layout. */
            break;
        }

        case UI_BREAK:
            *w = 0; // nothing to render at all
            break;

        case UI_SPACER: {
            // next column divisible by spacer
            *w = (UI_SPACER_WIDTH - x % UI_SPACER_WIDTH);

            if (*w < UI_SPACER_MINIMAL) {
                x += *w + UI_SPACER_MINIMAL;
                *w += (UI_SPACER_WIDTH - x % UI_SPACER_WIDTH);
            }

            *h = 0;
            break;
        }

        case UI_OK: {
            const char *txt = _l(_STR_OK);
            *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, txt, txtcol) - x;
            break;
        }

        case UI_INT: {
            char tmp[12];

            snprintf(tmp, sizeof(tmp), "%d", item->intvalue.current);
            *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, tmp, txtcol) - x;
            break;
        }

        case UI_STRING: {
            if (strlen(item->stringvalue.text))
                *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, item->stringvalue.text, txtcol) - x;
            else
                *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, _l(_STR_NOT_SET), txtcol) - x;
            break;
        }

        case UI_PASSWORD: {
            char stars[32];
            int i;
            int len;

            if (strlen(item->stringvalue.text)) {
                len = min(strlen(item->stringvalue.text), sizeof(stars) - 1);
                for (i = 0; i < len; ++i)
                    stars[i] = '*';

                stars[i] = '\0';
                *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, stars, txtcol) - x;
            } else
                *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, _l(_STR_NOT_SET), txtcol) - x;
            break;
        }

        case UI_BOOL: {
            *w = rmWideScale(40);
            if (!diaMeasuring) modernUIToggle(x, y, item->intvalue.current);
            break;
        }

        case UI_ENUM: {
            const char *tv = item->intvalue.enumvalues[item->intvalue.current];

            if (!tv)
                tv = _l(_STR_NO_ITEMS);

            *w = diaRenderText(gTheme->fonts[0], x, y, ALIGN_NONE, 0, 0, tv, txtcol) - x;
            if (!diaMeasuring && (item->id == UICFG_SCROLL || item->id == CFG_XSENSITIVITY || item->id == CFG_YSENSITIVITY)) {
                modernUILevelBars(x + *w + 14, y + 6, item->intvalue.current + 1, 3);
            }
            break;
        }

        case UI_COLOUR: {
            *w = rmWideScale(25);
            *h = 17;

            // Align to the right
            x -= *w;

            if(!diaMeasuring)rmDrawRect(x, y + 3, *w, *h, txtcol);
            u64 dcol = GS_SETREG_RGBA(item->colourvalue.r, item->colourvalue.g, item->colourvalue.b, 0x80);
            if(!diaMeasuring)rmDrawRect(x + 2, y + 5, *w - 4, *h - 4, dcol);

            break;
        }
    }

    if(*w<integerWidth)*w=integerWidth;
    if (selected && !diaMeasuring)
        diaDrawBoundingBox(x, y, *w, *h, haveFocus);

    if (item->fixedWidth != 0) {
        int newSize;
        if (item->fixedWidth < 0)
            newSize = item->fixedWidth * screenWidth / -100;
        else
            newSize = item->fixedWidth;
        if (*w < newSize)
            *w = newSize;
    }

    if (item->fixedHeight != 0) {
        int newSize;
        if (item->fixedHeight < 0)
            newSize = item->fixedHeight * screenHeight / -100;
        else
            newSize = item->fixedHeight;
        if (*h < newSize)
            *h = newSize;
    }
}

/// renders whole ui screen (for given dialog setup)
void diaRenderUI(struct UIItem *ui, short inMenu, struct UIItem *cur, int haveFocus)
{
    typedef struct {struct UIItem *item;int x,y,w,h;} placement;
    static placement positions[512];
    static struct UIItem *previousUI=NULL;
    static int manualScroll=0;
    int count=0,x=36,y=88,hmax=0,selectedY=88,selectedH=18,controls=0;
    int compatibilityMode=ui==diaCompatConfig && cur && cur->id>=COMPAT_MODE_BASE && cur->id<COMPAT_MODE_BASE+6;
    int hint=cur && cur->hintId>=0 && (!haveFocus || compatibilityMode);
    int bottom=compatibilityMode?328:hint?336:426;
    const char *title=NULL;
    struct UIItem *rc=ui;
    if(ui->type==UI_LABEL) {
        title=diaGetLocalisedText(ui->label.text,ui->label.stringId);
        while(rc->type!=UI_TERMINATOR && rc->type!=UI_SPLITTER)rc++;
        if(rc->type==UI_SPLITTER)rc++;
    }
    if(!title || !*title)title=_l(_STR_MENU);
    int formLeft=modernUIFormFrame(title);
    diaMeasuring=1;
    for(;rc->type!=UI_TERMINATOR && count<512;rc++) {
        int w=0,h=0;
        if(!rc->visible && rc->type>=UI_LABEL)continue;
        if(diaShouldBreakLine(rc)) {
            x=36;if(hmax>0)y+=hmax+8;hmax=0;
            if(rc->type==UI_SPLITTER){y+=6;continue;}
            if(rc->type==UI_BREAK)continue;
        }
        diaRenderItem(x,y,rc,0,haveFocus,&w,&h);
        if(rc->type!=UI_SPACER) {
            positions[count++]=(placement){rc,x,y,w,h};
            if(rc==cur){selectedY=y;selectedH=h;}
            if(diaIsControllable(rc))controls++;
        }
        if(w>0)x+=w+UI_SPACING_V;
        if(h>hmax)hmax=h;
    }
    diaMeasuring=0;
    if(formLeft>=40) {
        int nextY=98;
        for(int row=0;row<count;) {
            int endRow=row+1,oldY=positions[row].y,rowHeight=positions[row].h;
            while(endRow<count && positions[endRow].y==oldY)endRow++;
            /* An IPv4 editor is a single logical row, even when DHCP disables it. */
            int octets=0,dots=0;
            for(int j=row;j<endRow;j++) {
                struct UIItem *it=positions[j].item;
                if(it->type==UI_INT)octets++;
                if(it->type==UI_LABEL && it->label.text && !strcmp(it->label.text,"."))dots++;
            }
            if(octets==4 && dots==3) {
                int valueX=340;
                for(int j=row;j<endRow;j++) {
                    placement *p=&positions[j];p->y=nextY;
                    if(p->item->type==UI_INT){p->x=valueX;p->w=34;valueX+=34;}
                    else if(p->item->type==UI_LABEL && p->item->label.text && !strcmp(p->item->label.text,".")){
                        p->x=valueX;p->w=10;valueX+=10;
                    } else {p->x=formLeft;p->w=280;}
                }
                nextY+=rowHeight+18;row=endRow;continue;
            }
            int labelSeen=0;
            for(int j=row;j<endRow;j++) {
                placement *p=&positions[j];
                if(p->h>rowHeight)rowHeight=p->h;
                if(p->item->type>=UI_OK) {
                    int full=!labelSeen || p->item->type==UI_OK;
                    p->x=full?formLeft:340;p->w=604-p->x;p->y=nextY;
                    nextY+=rowHeight+18;labelSeen=0;
                } else {
                    if(labelSeen) {
                        positions[j-1].w=604-formLeft;
                        nextY+=rowHeight+18;
                    }
                    p->x=formLeft;p->w=280;p->y=nextY;labelSeen=1;
                }
            }
            if(labelSeen) {
                for(int j=row;j<endRow;j++)if(positions[j].item->type<UI_OK)positions[j].w=604-formLeft;
                nextY+=rowHeight+18;
            }
            if(endRow<count && positions[endRow].y-oldY>rowHeight+12)nextY+=6;
            row=endRow;
        }
        /* Translated labels wrap without shrinking the font or losing words. */
        int shift=0;
        for(int row=0;row<count;) {
            int endRow=row+1,oldY=positions[row].y,extra=0;
            while(endRow<count && positions[endRow].y==oldY)endRow++;
            for(int j=row;j<endRow;j++) {
                placement *p=&positions[j];
                if(p->item->type==UI_LABEL) {
                    const char *txt=diaGetLocalisedText(p->item->label.text,p->item->label.stringId);
                    int lines=modernUIWrappedLabel(gTheme->fonts[0],0,0,p->w,txt,0,0);
                    if(lines>1){p->h=18*lines;if(p->h-18>extra)extra=p->h-18;}
                }
                p->y+=shift;
            }
            shift+=extra;row=endRow;
        }
        nextY+=shift;
        for(int j=0;j<count;j++)if(positions[j].item==cur){
            selectedY=positions[j].y;selectedH=positions[j].h;
            for(int k=0;k<count;k++)if(positions[k].y==selectedY && positions[k].h>selectedH)selectedH=positions[k].h;
        }
        y=nextY;hmax=0;
    }
    int end=y+hmax+8,offset=0;
    if(previousUI!=ui){previousUI=ui;manualScroll=0;}
    if(controls<=1 && end>bottom) {
        /* Native blocking dialogs use rmStartFrame, not guiStartFrame;
           guiFrameId does not advance here. Use pad edges directly. */
        if(getKeyOn(KEY_DOWN) || getKeyOn(KEY_R1))manualScroll+=44;
        if(getKeyOn(KEY_UP) || getKeyOn(KEY_L1))manualScroll-=44;
        if(manualScroll<0)manualScroll=0;
        if(manualScroll>end-bottom)manualScroll=end-bottom;
        offset=manualScroll;
    } else if(selectedY+selectedH+8>bottom)offset=selectedY+selectedH+8-bottom;
    int lastRow=-999;
    for(int i=0;i<count;i++) {
        placement *p=&positions[i];int py=p->y-offset;
        int visibleH=p->h;
        for(int j=i+1;j<count && positions[j].y==p->y;j++)if(positions[j].h>visibleH)visibleH=positions[j].h;
        if(py<92 || py+visibleH+5>bottom)continue;
        if(p->y!=lastRow) {
            int chosen=0,controlCount=0,selectedIndex=-1,endIndex=i,rowH=p->h;
            for(int j=i;j<count && positions[j].y==p->y;j++) {
                if(positions[j].item==cur){chosen=1;selectedIndex=j;}
                if(diaIsControllable(positions[j].item))controlCount++;
                if(positions[j].h>rowH)rowH=positions[j].h;
                endIndex=j+1;
            }
            modernUIRow(24,py-6,592,rowH+12,chosen && controlCount<=1,chosen && haveFocus);
            if(chosen && controlCount>1) {
                int left=positions[selectedIndex].x-6,right=left+positions[selectedIndex].w+12;
                if(cur->id>=COMPAT_MODE_BASE && cur->id<COMPAT_MODE_BASE+6) {
                    for(int j=selectedIndex-1;j>=i;j--)if(positions[j].item->type==UI_LABEL){left=positions[j].x-6;break;}
                    right=614;
                    for(int j=selectedIndex+1;j<endIndex;j++)if(positions[j].item->type==UI_LABEL){right=positions[j].x-10;break;}
                }
                if(right>614)right=614;
                modernUIRow(left,py-6,right-left,rowH+12,1,haveFocus);
            }
            lastRow=p->y;
        }
        int w=0,h=0;
        diaTextOverride=formLeft>=40?p->w:0;
        if(formLeft>=40 && p->item->type==UI_LABEL && p->h>18)
            modernUIWrappedLabel(gTheme->fonts[0],p->x,py,p->w,diaGetLocalisedText(p->item->label.text,p->item->label.stringId),gTheme->textColor,1);
        else diaRenderItem(p->x,py,p->item,0,haveFocus,&w,&h);
        diaTextOverride=0;
    }
    if(offset>0)modernUILabel(gTheme->fonts[0],622,92,12,"^",gTheme->selTextColor);
    if(end-offset>bottom)modernUILabel(gTheme->fonts[0],622,bottom-12,12,"v",gTheme->selTextColor);
    if(compatibilityMode && hint)modernUICompatibilityHelp(cur->id-COMPAT_MODE_BASE,cur->hintId);
    else if(hint)diaDrawHint(cur->hintId);
    int uiHints[2]={_STR_SELECT,_STR_BACK},uiIcons[2]={CIRCLE_ICON,CROSS_ICON};
    int uiX=guiAlignSubMenuHints(2,uiHints,uiIcons,gTheme->fonts[0],16,1);
    uiX=guiDrawIconAndText(gSelectButton==KEY_CIRCLE?uiIcons[0]:uiIcons[1],uiHints[0],gTheme->fonts[0],uiX,448,gTheme->textColor);
    guiDrawIconAndText(gSelectButton==KEY_CIRCLE?uiIcons[1]:uiIcons[0],uiHints[1],gTheme->fonts[0],uiX+16,448,gTheme->textColor);
}

/// sets the ui item value to the default again
static void diaResetValue(struct UIItem *item)
{
    switch (item->type) {
        case UI_INT:
        case UI_BOOL:
            item->intvalue.current = item->intvalue.def;
            return;
        case UI_STRING:
        case UI_PASSWORD:
            strncpy(item->stringvalue.text, item->stringvalue.def, sizeof(item->stringvalue.text));
            return;
        default:
            return;
    }
}

static int diaHandleInput(struct UIItem *item, int *modified)
{
    // circle loses focus, sets old values first
    if (getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
        if(!diaAutoSaveEditing)diaResetValue(item);
        sfxPlay(SFX_CONFIRM);
        return 0;
    }

    // cross loses focus without setting default
    if (getKeyOn(gSelectButton)) {
        sfxPlay(SFX_CONFIRM);
        *modified = 0;
        return 0;
    }

    // UI item type dependant part:
    if (item->type == UI_BOOL) {
        // a trick. Set new value, lose focus
        item->intvalue.current = !item->intvalue.current;
        return 0;
    }
    if (item->type == UI_INT) {
        // to be sure
        setButtonDelay(KEY_UP, DIA_INT_SET_SPEED);
        setButtonDelay(KEY_DOWN, DIA_INT_SET_SPEED);

        // up and down
        if (getKey(KEY_UP)) {
            sfxPlay(SFX_CURSOR);
            if (item->intvalue.current < item->intvalue.max) {
                item->intvalue.current++;
            } else {
                item->intvalue.current = item->intvalue.min; // was "= 0;"
            }
        } else if (getKey(KEY_DOWN)) {
            sfxPlay(SFX_CURSOR);
            if (item->intvalue.current > item->intvalue.min) {
                item->intvalue.current--;
            } else {
                item->intvalue.current = item->intvalue.max;
            }
        } else
            *modified = 0;
    } else if ((item->type == UI_STRING) || (item->type == UI_PASSWORD)) {
        char tmp[32];
        strncpy(tmp, item->stringvalue.text, sizeof(tmp));

        if (item->stringvalue.handler) {
            if (item->stringvalue.handler(tmp, sizeof(tmp)))
                strncpy(item->stringvalue.text, tmp, sizeof(item->stringvalue.text));
        } else {
            if (diaShowKeyb(tmp, sizeof(tmp), item->type == UI_PASSWORD, NULL))
                strncpy(item->stringvalue.text, tmp, sizeof(item->stringvalue.text));
        }

        return 0;
    } else if (item->type == UI_ENUM) {
        if(item->id==UICFG_MODERN_ACCENT) {
            item->intvalue.current=modernUIColorPicker(item->intvalue.current);
            return 0;
        }
        int cur = item->intvalue.current;

        if (item->intvalue.enumvalues[cur] == NULL) {
            if (cur > 0)
                item->intvalue.current--;
            else
                return 0;
        }

        if (getKey(KEY_UP) && (item->intvalue.current > 0)) {
            item->intvalue.current--;
            sfxPlay(SFX_CURSOR);
        } else if (getKey(KEY_DOWN) && (item->intvalue.enumvalues[item->intvalue.current + 1] != NULL)) {
            item->intvalue.current++;
            sfxPlay(SFX_CURSOR);
        }

        else {
            *modified = 0;
        }

    } else if (item->type == UI_COLOUR) {
        if (!diaShowColSel(&item->colourvalue.r, &item->colourvalue.g, &item->colourvalue.b))
            *modified = 0;

        return 0;
    }

    return 1;
}

static struct UIItem *diaGetFirstControl(struct UIItem *ui)
{
    struct UIItem *cur = ui;

    while (!diaIsControllable(cur)) {
        if (cur->type == UI_TERMINATOR)
            return ui;

        cur++;
    }

    return cur;
}

static struct UIItem *diaGetLastControl(struct UIItem *ui)
{
    struct UIItem *last = diaGetFirstControl(ui);
    struct UIItem *cur = last;

    while (cur->type != UI_TERMINATOR) {
        cur++;

        if (diaIsControllable(cur))
            last = cur;
    }

    return last;
}

static struct UIItem *diaGetNextControl(struct UIItem *cur, struct UIItem *dflt)
{
    while (cur->type != UI_TERMINATOR) {
        cur++;

        if (diaIsControllable(cur))
            return cur;
    }

    return dflt;
}

static struct UIItem *diaGetPrevControl(struct UIItem *cur, struct UIItem *ui)
{
    struct UIItem *newf = cur;

    while (newf != ui) {
        newf--;

        if (diaIsControllable(newf))
            return newf;
    }

    return cur;
}

/// finds first control on previous line...
static struct UIItem *diaGetPrevLine(struct UIItem *cur, struct UIItem *ui)
{
    struct UIItem *newf = cur;

    int lb = 0;
    int hadCtrl = 0; // had the scanned line any control?

    while (newf != ui) {
        newf--;

        if ((lb > 0) && (diaIsControllable(newf)))
            hadCtrl = 1;

        if (diaShouldBreakLine(newf)) { // is this a line break?
            if (hadCtrl || lb == 0) {
                lb++;
                hadCtrl = 0;
            }
        }

        // twice the break? find first control
        if (lb == 2)
            return diaGetFirstControl(newf);
    }

    return cur;
}

static struct UIItem *diaGetNextLine(struct UIItem *cur, struct UIItem *ui)
{
    struct UIItem *newf = cur;

    int lb = 0;

    while (newf->type != UI_TERMINATOR) {
        newf++;

        if (diaShouldBreakLine(newf)) { // is this a line break?
            lb++;
        }

        if (lb == 1)
            return diaGetNextControl(newf, cur);
    }

    return cur;
}

static int diaPadSettings[16];

static void diaStoreScrollSpeed(void)
{
    padStoreSettings(diaPadSettings);
}

static void diaRestoreScrollSpeed(void)
{
    padRestoreSettings(diaPadSettings);
}

static struct UIItem *diaFindByID(struct UIItem *ui, int id)
{
    while (ui->type != UI_TERMINATOR) {
        if (ui->id == id)
            return ui;

        ui++;
    }

    return NULL;
}

int diaExecuteDialog(struct UIItem *ui, int uiId, short inMenu, int (*updater)(int modified))
{
    modernUIClearToast();
    rmGetScreenExtents(&screenWidth, &screenHeight);
    int autoAccept=diaAutoAccept(ui);
    int snapshotCount=0;
    struct UIItem *before=NULL;
    if(autoAccept) {
        while(ui[snapshotCount].type!=UI_TERMINATOR)snapshotCount++;
        before=malloc(snapshotCount*sizeof(*before));
        if(!before)return UIID_BTN_CANCEL;
        memcpy(before,ui,snapshotCount*sizeof(*before));
    }
    if(autoAccept)for(struct UIItem *p=ui;p->type!=UI_TERMINATOR;p++) {
        if(p->type==UI_OK)p->visible=p->enabled=0;
        if(ui==diaNetConfig && p->id==NETCFG_OK && p->type==UI_BUTTON)
            p->visible=p->enabled=!(p->label.text && !strcmp(p->label.text,_l(_STR_OK)));
    }

    struct UIItem *cur = NULL;
    if (uiId != -1)
        cur = diaFindByID(ui, uiId);

    if (!cur)
        cur = diaGetFirstControl(ui);

    // what? no controllable item? Exit!
    if (cur == ui) {
        free(before);
        return -1;
    }

    int haveFocus = 0, modified;

    diaStoreScrollSpeed();

    // slower controls for dialogs
    setButtonDelay(KEY_UP, DIA_SCROLL_SPEED);
    setButtonDelay(KEY_DOWN, DIA_SCROLL_SPEED);

    // okay, we have the first selectable item
    // we can proceed with rendering etc. etc.
    while (1) {
        diaAutoSaveEditing=autoAccept;
        rmStartFrame();
        diaRenderUI(ui, inMenu, cur, haveFocus);
        rmEndFrame();

        readPads();

        if (haveFocus) {
            modified = 1;
            haveFocus = diaHandleInput(cur, &modified);

            if (!haveFocus) {
                setButtonDelay(KEY_UP, DIA_SCROLL_SPEED);
                setButtonDelay(KEY_DOWN, DIA_SCROLL_SPEED);
            }
        } else {
            modified = 0;
            struct UIItem *newf = cur;

            if (getKey(KEY_LEFT)) {
                newf = diaGetPrevControl(cur, ui);
                if (newf == cur)
                    newf = diaGetLastControl(ui);
            }

            if (getKey(KEY_RIGHT)) {
                newf = diaGetNextControl(cur, cur);
                if (newf == cur)
                    newf = diaGetFirstControl(ui);
            }

            if (getKey(KEY_UP)) {
                newf = modernUIHasCategory()?diaGetPrevControl(cur,ui):diaGetPrevLine(cur, ui);
                if (newf == cur)
                    newf = diaGetLastControl(ui);
            }

            if (getKey(KEY_DOWN)) {
                newf = modernUIHasCategory()?diaGetNextControl(cur,cur):diaGetNextLine(cur, ui);
                if (newf == cur)
                    newf = diaGetFirstControl(ui);
            }

            if (newf != cur) {
                // Navigation change detected
                sfxPlay(SFX_CURSOR);
                cur = newf;
            }

            // Cancel button breaks focus or exits with false result
            if (getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
                diaRestoreScrollSpeed();
                sfxPlay(SFX_CANCEL);
                int changed=diaValuesChanged(ui,before,snapshotCount);
                free(before);
                if(autoAccept && changed){diaAutoSavePending=1;return UIID_BTN_OK;}
                return UIID_BTN_CANCEL;
            }

            // see what key events we have
            if (getKeyOn(gSelectButton)) {
                haveFocus = 1;
                sfxPlay(SFX_CONFIRM);

                if (cur->type == UI_BUTTON) {
                    diaRestoreScrollSpeed();
                    if(autoAccept && diaValuesChanged(ui,before,snapshotCount))diaAutoSavePending=1;
                    free(before);
                    return cur->id;
                }

                if (cur->type == UI_OK) {
                    diaRestoreScrollSpeed();
                    free(before);
                    return UIID_BTN_OK;
                }
            }
        }

        if (updater) {
            int updResult = updater(modified);
            if (updResult) {
                if(autoAccept && diaValuesChanged(ui,before,snapshotCount))diaAutoSavePending=1;
                free(before);
                return updResult;
            }
        }
    }
}

void diaSetEnabled(struct UIItem *ui, int id, int enabled)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return;

    item->enabled = enabled;
}

void diaSetVisible(struct UIItem *ui, int id, int visible)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return;

    item->visible = visible;
}

void diaSetItemType(struct UIItem *ui, int id, UIItemType type)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return;

    item->type = type;
}

int diaGetInt(struct UIItem *ui, int id, int *value)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if ((item->type == UI_INT) || (item->type == UI_BOOL) || (item->type == UI_ENUM)) {
        *value = item->intvalue.current;
        return 1;
    }

    return 0;
}

int diaSetInt(struct UIItem *ui, int id, int value)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if ((item->type == UI_INT) || (item->type == UI_BOOL) || (item->type == UI_ENUM)) {
        item->intvalue.def = value;
        item->intvalue.current = value;
        return 1;
    }

    return 0;
}

int diaGetString(struct UIItem *ui, int id, char *value, int length)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if ((item->type == UI_STRING) || (item->type == UI_PASSWORD)) {
        strncpy(value, item->stringvalue.text, length);
        return 1;
    }

    return 0;
}

int diaSetString(struct UIItem *ui, int id, const char *text)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if ((item->type == UI_STRING) || (item->type == UI_PASSWORD)) {
        strncpy(item->stringvalue.def, text, sizeof(item->stringvalue.def));
        item->stringvalue.def[sizeof(item->stringvalue.def) - 1] = '\0';
        strncpy(item->stringvalue.text, text, sizeof(item->stringvalue.text));
        item->stringvalue.text[sizeof(item->stringvalue.text) - 1] = '\0';
        return 1;
    }

    return 0;
}

int diaGetColor(struct UIItem *ui, int id, unsigned char *col)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if (item->type != UI_COLOUR)
        return 0;

    col[0] = item->colourvalue.r;
    col[1] = item->colourvalue.g;
    col[2] = item->colourvalue.b;
    return 1;
}

int diaSetColor(struct UIItem *ui, int id, const unsigned char *col)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if (item->type != UI_COLOUR)
        return 0;

    item->colourvalue.r = col[0];
    item->colourvalue.g = col[1];
    item->colourvalue.b = col[2];
    return 1;
}

int diaSetU64Color(struct UIItem *ui, int id, u64 col)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if (item->type != UI_COLOUR)
        return 0;

    item->colourvalue.r = col & 0xFF;
    col >>= 8;
    item->colourvalue.g = col & 0xFF;
    col >>= 8;
    item->colourvalue.b = col & 0xFF;
    return 1;
}

int diaSetLabel(struct UIItem *ui, int id, const char *text)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if ((item->type == UI_LABEL) || (item->type == UI_BUTTON)) {
        item->label.text = text;
        return 1;
    }

    return 0;
}

int diaSetEnum(struct UIItem *ui, int id, const char **enumvals)
{
    struct UIItem *item = diaFindByID(ui, id);

    if (!item)
        return 0;

    if (item->type != UI_ENUM)
        return 0;

    item->intvalue.enumvalues = enumvals;
    return 1;
}
