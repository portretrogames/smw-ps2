.DEFAULT_GOAL := all
ifeq ($(strip $(PS2SDK)),)
$(error Set PS2SDK and PS2DEV to your installed ps2dev toolchain)
endif
GSKIT ?= $(PS2DEV)/gsKit
include $(PS2SDK)/samples/Makefile.pref
OUT := build
ELF_SAIDA := ../APPS/SMW/SMW.ELF
# ELF de teste da bancada nos modos de vídeo padrão (kit 0.17.0, kit/teste_video.h): com KIT_TESTE_VIDEO=0..3
# no ambiente (o kit/ferramentas/bancada/matriz_video.sh passa), compila à parte, em build/teste_video_<n>,
# e o ELF sai lá (nunca no APPS/SMW/SMW.ELF das versões).
ifneq ($(strip $(KIT_TESTE_VIDEO)),)
ifeq ($(filter 0 1 2 3,$(KIT_TESTE_VIDEO)),)
$(error KIT_TESTE_VIDEO=$(KIT_TESTE_VIDEO): use 0 (480p 4:3), 1 (480p 16:9), 2 (240p 4:3) ou 3 (480i 4:3))
endif
OUT := build/teste_video_$(KIT_TESTE_VIDEO)
ELF_SAIDA := $(OUT)/SMW.ELF
endif
# Estudo de 12/2026 (ramo estudo-snes): ELF de teste da bancada que vai direto para uma sala na primeira
# vez que o jogo entra numa fase (SMW_TESTE_SALA=0x1BD no ambiente), à parte, em build/teste_sala_<sala>.
ifneq ($(strip $(SMW_TESTE_SALA)),)
OUT := build/teste_sala_$(SMW_TESTE_SALA)$(if $(strip $(KIT_TESTE_VIDEO)),_video$(KIT_TESTE_VIDEO))
ELF_SAIDA := $(OUT)/SMW.ELF
endif
ENGINE := $(wildcard engine/src/*.c engine/src/snes/*.c)
# Todos os .c de ps2/ (um arquivo novo entra sozinho).
PORT := $(sort $(wildcard ps2/*.c))
DRIVERS := bdm bdmfs_fatfs usbd usbmass_bd sio2man padman mcman mcserv freesd audsrv
OBJECTS := $(addprefix $(OUT)/,$(ENGINE:.c=.o) $(PORT:.c=.o))
OBJECTS += $(addprefix $(OUT)/irx/,$(addsuffix .o,$(DRIVERS)))
CPPFLAGS := -D_EE -Iengine -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -I$(PS2SDK)/ports/include -I$(GSKIT)/include -Icompat
CFLAGS := -std=gnu11 -O2 -G0 -fno-strict-aliasing -fwrapv -ffunction-sections -fdata-sections -MMD -MP
$(OUT)/ps2/%.o: CFLAGS += -Wall -Wextra -Wno-unknown-pragmas
# Partes do ps2-port-kit (cópia em ../kit, desde 04/12/2026): controle.h (stick), logo3d (vinheta) e
# teste_video.h (modos do teste na bancada). O resto da camada continua em ps2/ (decisão de 02/12/2026).
KIT := ../kit
$(OUT)/ps2/%.o: CPPFLAGS += -I$(KIT)/include $(if $(strip $(KIT_TESTE_VIDEO)),-DKIT_TESTE_VIDEO=$(KIT_TESTE_VIDEO)) \
  $(if $(strip $(SMW_TESTE_SALA)),-DSMW_TESTE_SALA=$(SMW_TESTE_SALA))
# kit/src/*.c que o Mario usa, com as flags do kit.mk (o kit.mk não entra: o audsrv e os IRX são os daqui)
KIT_FONTES := logo3d
OBJECTS += $(addprefix $(OUT)/kit/,$(addsuffix .o,$(KIT_FONTES)))
$(OUT)/kit/%.o: $(KIT)/src/%.c $(wildcard $(KIT)/include/kit/*.h) $(wildcard $(KIT)/src/*.h)
	@mkdir -p $(@D)
	$(EE_CC) -D_EE -G0 -O2 -Wall -I$(KIT)/include -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -c $< -o $@
LDFLAGS := -T$(PS2SDK)/ee/startup/linkfile -G0 -Wl,--gc-sections,-zmax-page-size=128 -L$(PS2SDK)/ee/lib -L$(PS2SDK)/ports/lib -L$(GSKIT)/lib
LDLIBS := -lgskit -ldmakit -ldma -lpatches -lpad -lmc -laudsrv -ldebug -lunzip -lz -lm
all: $(ELF_SAIDA)
$(OUT)/game.elf: $(OBJECTS)
	$(EE_CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
$(ELF_SAIDA): $(OUT)/game.elf
	@mkdir -p $(@D)
	$(EE_STRIP) --strip-all -o $@ $<
$(OUT)/%.o: %.c
	@mkdir -p $(@D)
	$(EE_CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(OUT)/irx/%.c: $(PS2SDK)/iop/irx/%.irx
	@mkdir -p $(@D)
	$(PS2SDK)/bin/bin2c $< $@ $*_irx
# audsrv: o do ps2-port-kit (kit/iop/audsrv, v0.18 em diante), que veio do audsrv/ daqui (PS2SDK com o volume
# do PCM corrigido) e ganhou as correções do kit: fila com menos de um bloco toca silêncio sem passar a leitura
# da escrita (0.3.4, do SOTN), bloco de entrada contíguo na volta da fila nas taxas abaixo de 48 kHz (o Mario
# usa 32 kHz; 0.2.1), tamanho do pacote conferido no RPC e falhas de memória/thread (0.2.1). Mesma regra do kit.mk.
KIT_AUDSRV := $(KIT)/iop/audsrv
# (pasta nova, iop_kit: um audsrv.irx antigo em build/iop, mais novo que as fontes do kit, não fica no lugar; revisão)
$(OUT)/iop_kit/audsrv.irx: $(wildcard $(KIT_AUDSRV)/src/* $(KIT_AUDSRV)/include/*) $(KIT_AUDSRV)/Makefile $(KIT)/ferramentas/confere_irx.py
	@mkdir -p $(@D) $(OUT)/iop_kit/obj
	$(MAKE) -f $(KIT_AUDSRV)/Makefile IOP_BIN=$@ IOP_OBJS_DIR=$(OUT)/iop_kit/obj/ \
	    IOP_SRC_DIR=$(KIT_AUDSRV)/src/ IOP_INC_DIR=$(KIT_AUDSRV)/include/ \
	    IOP_INCS="-I$(KIT_AUDSRV)/src -I$(PS2SDK)/iop/include -I$(PS2SDK)/common/include -I. -I$(KIT_AUDSRV)/include/"
	@# kit 0.3.1: o FileSiz do LOAD tem que ser múltiplo de 4 (o IOP do console travava ao carregar; o PCSX2 aceita)
	@python3 $(KIT)/ferramentas/confere_irx.py $@ || { rm -f $@; exit 1; }
$(OUT)/irx/audsrv.c: $(OUT)/iop_kit/audsrv.irx
	@mkdir -p $(@D)
	$(PS2SDK)/bin/bin2c $< $@ audsrv_irx
$(OUT)/irx/%.o: $(OUT)/irx/%.c
	$(EE_CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
clean:
	rm -rf $(OUT)
.PHONY: all clean
-include $(OBJECTS:.o=.d)
