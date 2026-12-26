IOP_BIN = ultimate2c_usb.irx
IOP_OBJS = ultimate2c_usb.o padmacro.o ds34common.o imports.o
IOP_INCS += -I../../include/ -I../pademu/
include $(PS2SDK)/Defs.make
include ../Rules.bin.make
include $(PS2SDK)/samples/Makefile.iopglobal

obj/ultimate2c_usb.o: ../pademu/ds34usb.c ../pademu/ds34usb.h ../pademu/xbox360.h
obj/padmacro.o: ../pademu/padmacro.c ../pademu/padmacro.h
obj/ds34common.o: ../pademu/ds34common.c ../../include/ds34common.h
