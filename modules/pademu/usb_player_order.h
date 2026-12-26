#ifndef USB_PLAYER_ORDER_H
#define USB_PLAYER_ORDER_H
/* Profiles 1..30 keep their DEV22 meaning. Profiles 31..56 add Machenike
 * as a separate family. A sixth bit uses unused USB pad-enable bit 4;
 * ports 0..3, VMC, workaround and Bluetooth settings remain separate. */
static inline unsigned usbPlayerKind(unsigned vid,unsigned pid)
{
    if(vid==0x2dc8 && pid==0x310a)return 1;
    if(vid==0x2dc8 && pid==0x310b)return 2;
    if(vid==0x2345 && pid==0xe02f)return 4;
    if(vid==0x054c)return 5;
    return 3;
}
static inline unsigned usbPlayerValid(unsigned code)
{
    return code<=90?code:0;
}
static inline unsigned usbPlayerIdentity(unsigned index)
{
    return index<6?index%3+1+(index>=3?8:0):index==6?4:12;
}
static inline unsigned usbPlayerFirst(unsigned profile)
{
    if(!usbPlayerValid(profile))return 0;
    if(profile>56){unsigned n=57;for(unsigned a=0;a<10;a++)for(unsigned b=0;b<10;b++)if(a!=b && (a>=8 || b>=8) && n++==profile)return a==8?5:a==9?6:usbPlayerIdentity(a);return 0;}
    if(profile<=30)return usbPlayerIdentity((profile-1)/5);
    unsigned n=31;
    for(unsigned a=0;a<8;a++)for(unsigned b=0;b<8;b++)
        if(a!=b && (a>=6 || b>=6) && n++==profile)return usbPlayerIdentity(a);
    return 0;
}
static inline unsigned usbPlayerSecond(unsigned profile)
{
    if(!usbPlayerValid(profile))return 0;
    if(profile>56){unsigned n=57;for(unsigned a=0;a<10;a++)for(unsigned b=0;b<10;b++)if(a!=b && (a>=8 || b>=8) && n++==profile)return b==8?5:b==9?6:usbPlayerIdentity(b);return 0;}
    if(profile<=30){unsigned a=(profile-1)/5,b=(profile-1)%5;return usbPlayerIdentity(b>=a?b+1:b);}
    unsigned n=31;
    for(unsigned a=0;a<8;a++)for(unsigned b=0;b<8;b++)
        if(a!=b && (a>=6 || b>=6) && n++==profile)return usbPlayerIdentity(b);
    return 0;
}
static inline unsigned usbPlayerProfile(unsigned first,unsigned second)
{
    if(first==5 || first==6 || second==5 || second==6){
        for(unsigned code=57;code<=90;code++)if(usbPlayerFirst(code)==first && usbPlayerSecond(code)==second)return code;
        return 0;
    }
    if((first&7)<1 || (first&7)>4 || first>12 ||
       (second&7)<1 || (second&7)>4 || second>12 || first==second)return 0;
    if((first&7)==4 || (second&7)==4){
        for(unsigned profile=31;profile<=56;profile++)
            if(usbPlayerFirst(profile)==first && usbPlayerSecond(profile)==second)return profile;
        return 0;
    }
    unsigned a=(first&7)-1+((first&8)?3:0),b=(second&7)-1+((second&8)?3:0);
    return a*5+(b>a?b-1:b)+1;
}
static inline int usbPlayerChoose(unsigned code,unsigned vid,unsigned pid,
    const unsigned short *vendors,const unsigned short *products,const int *active,
    const unsigned char *identities,unsigned enabled,unsigned *observed)
{
    code=usbPlayerValid(code);
    if(!code || (enabled&~3)) {
        for(int i=0;i<4;i++)if(!active[i] && (enabled&(1u<<i)))return i;
        return -1;
    }
    unsigned first=usbPlayerFirst(code),second=usbPlayerSecond(code),kind=usbPlayerKind(vid,pid),used=0;
    if(kind>4)return -1;
    for(int i=0;i<4;i++)if(active[i] && usbPlayerKind(vendors[i],products[i])==kind)
        used|=1u<<((identities[i]&8)?1:0);
    unsigned identity=kind|((used&1)?8:0);
    if(used==3)return -1;
    *observed=identity;
    int target=identity==first?0:identity==second?1:-1;
    /* Keep non-selected receivers in non-emulated slots. Their connect and
     * disconnect lifetimes retain occurrence IDs for two identical dongles. */
    if(target<0){for(int i=2;i<4;i++)if(!active[i])return i;return -1;}
    return !active[target] && (enabled&(1u<<target))?target:-1;
}
static inline unsigned usbPlayerPack(unsigned settings,unsigned code,int usb)
{
    if(!usb)return settings;
    settings&=~((31u<<19)|(3u<<4));code=usbPlayerValid(code);
    if(code && !(settings&(1u<<16))){
        unsigned first=usbPlayerFirst(code),second=usbPlayerSecond(code);
        unsigned mask=((first!=5 && first!=6)?1:0)|((second!=5 && second!=6)?2:0);
        settings=(settings&~15u)|mask|((code&31)<<19)|((code&32)?1u<<4:0)|((code&64)?1u<<5:0);
    }
    return settings;
}
#endif
