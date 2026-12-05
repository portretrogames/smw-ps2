# rgmon.irx - lado IOP do monitor da Retrogames (kit/include/kit/monitor.h). Uso interno.
ifndef PS2SDK
$(error Set PS2SDK and PS2DEV to your installed ps2dev toolchain)
endif
IOP_BIN ?= rgmon.irx
IOP_OBJS_DIR ?= obj/
IOP_SRC_DIR := src/
IOP_INCS := -Isrc
IOP_OBJS := rgmon.o imports.o
.PHONY: all
all: $(IOP_BIN)
include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.iopglobal
RGMON_MAKEFILE := $(firstword $(MAKEFILE_LIST))
# rgmon.c inclui o formato do anel do kit/monitor.h (0.9.0)
RGMON_MONITOR_H := $(dir $(RGMON_MAKEFILE))../../include/kit/monitor.h
$(addprefix $(IOP_OBJS_DIR),$(IOP_OBJS)): $(wildcard $(IOP_SRC_DIR)*.h) $(RGMON_MAKEFILE) $(RGMON_MONITOR_H)
