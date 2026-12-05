# kit.mk — inclua no Makefile do projeto (ps2sdk) ANTES de montar EE_OBJS:
#   KIT_DIR := ../kit
#   KIT_BUILD := build
#   include $(KIT_DIR)/kit.mk
#   EE_OBJS += $(KIT_OBJS)
#   EE_INCS += $(KIT_INCS)
#   EE_LIBS += $(KIT_LIBS)
# Requer PS2SDK. Os módulos do IOP vão embutidos no ELF (bin2c).
# Use KIT_DIR e KIT_BUILD relativos e sem espaço (a pasta do projeto pode ter
# espaços: o make separa caminhos absolutos em palavras).

KIT_DIR   ?= kit
KIT_BUILD ?= build
KIT_INCS  := -I$(KIT_DIR)/include
KIT_LIBS  := -lpad -lmc -lfileXio -lpatches -laudsrv
KIT_IRX_NOMES := iomanX fileXio usbd bdm bdmfs_fatfs usbmass_bd freesd
KIT_IRX_OBJS  := $(addprefix $(KIT_BUILD)/kit_irx_,$(addsuffix .o,$(KIT_IRX_NOMES))) \
                 $(KIT_BUILD)/kit_irx_audsrv.o
# 0.8.0: kit/iop.c (reiniciar/preparar/carregar o IOP) entra no KIT_OBJS e no KIT_MONITOR_OBJS.
# Quem soma os dois leva o mesmo .o duas vezes: as funções são fracas (weak), então o ld aceita.
# Não vai como biblioteca .a: Makefiles de port que fazem -include $(EE_OBJS:.o=.d) tentariam ler
# o .a como Makefile (achado no teste do Tekken 3).
KIT_IOP_OBJ := $(KIT_BUILD)/kit_iop.o
KIT_OBJS  := $(KIT_BUILD)/kit_controle.o $(KIT_BUILD)/kit_cartao.o $(KIT_BUILD)/kit_armazenamento.o \
             $(KIT_BUILD)/kit_diagnostico.o $(KIT_BUILD)/kit_som.o $(KIT_IRX_OBJS) $(KIT_IOP_OBJ)
# 0.11.0: telas iguais em todos os ports (abertura com a logo 3D e o QR, AJUSTES, trapaças), opcionais:
#   EE_OBJS += $(KIT_TELAS_OBJS)   e   EE_LIBS += -ldebug   (a fonte 8x8 msx)
# (a logo 3D, 0.10.0, saiu do KIT_OBJS: o z-buffer dela tem 300 KB de .bss e só a abertura usa)
KIT_TELAS_OBJS := $(KIT_BUILD)/kit_abertura.o $(KIT_BUILD)/kit_ajustes.o $(KIT_BUILD)/kit_trapacas.o \
                  $(KIT_BUILD)/kit_logo3d.o

# 0.9.4: KIT_SEM_PRINTF=1 cala as mensagens dos módulos do kit (ELF de lançamento sem log; kit/saida.h)
KIT_CFLAGS_EXTRA := $(if $(filter 1,$(KIT_SEM_PRINTF)),-DKIT_SEM_PRINTF)
# (src/*.h: os dados gerados da logo 3D; regra de padrão para não virar o alvo padrão do Makefile do port)
$(KIT_BUILD)/kit_%.o: $(KIT_DIR)/src/%.c $(wildcard $(KIT_DIR)/include/kit/*.h) $(wildcard $(KIT_DIR)/src/*.h)
	@mkdir -p $(@D)
	$(EE_CC) -D_EE -G0 -O2 -Wall $(KIT_CFLAGS_EXTRA) $(KIT_INCS) -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -c $< -o $@

$(KIT_BUILD)/kit_irx_%.c: $(PS2SDK)/iop/irx/%.irx
	@mkdir -p $(@D)
	$(PS2SDK)/bin/bin2c $< $@ $*_irx

# audsrv: compilado de kit/iop/audsrv (PS2SDK com o volume do PCM corrigido).
KIT_AUDSRV := $(KIT_DIR)/iop/audsrv
$(KIT_BUILD)/kit_iop/audsrv.irx: $(wildcard $(KIT_AUDSRV)/src/* $(KIT_AUDSRV)/include/*) $(KIT_AUDSRV)/Makefile
	@mkdir -p $(KIT_BUILD)/kit_iop/obj
	$(MAKE) -f $(KIT_AUDSRV)/Makefile IOP_BIN=$@ IOP_OBJS_DIR=$(KIT_BUILD)/kit_iop/obj/ \
	    IOP_SRC_DIR=$(KIT_AUDSRV)/src/ IOP_INC_DIR=$(KIT_AUDSRV)/include/ \
	    IOP_INCS="-I$(KIT_AUDSRV)/src -I$(PS2SDK)/iop/include -I$(PS2SDK)/common/include -I. -I$(KIT_AUDSRV)/include/"
	@# 0.3.1: a parte com conteúdo (FileSiz do LOAD) tem que ser múltiplo de 4: o IOP do
	@# console zera a .bss a partir dali com escritas de 4 bytes e travava ao carregar
	@# (um u16 com valor inicial no fim da .data; o PCSX2 aceita).
	@python3 $(KIT_DIR)/ferramentas/confere_irx.py $@ || { rm -f $@; exit 1; }
$(KIT_BUILD)/kit_irx_audsrv.c: $(KIT_BUILD)/kit_iop/audsrv.irx
	$(PS2SDK)/bin/bin2c $< $@ audsrv_irx

$(KIT_BUILD)/kit_irx_%.o: $(KIT_BUILD)/kit_irx_%.c
	$(EE_CC) -D_EE -G0 -O2 -c $< -o $@

.PRECIOUS: $(KIT_BUILD)/kit_irx_%.c

# ---- Monitor pela rede (opcional, 0.7.0) ------------------------------------------------------
# Só entra no ELF de quem pedir:  EE_OBJS += $(KIT_MONITOR_OBJS)  e  EE_CFLAGS += -DKIT_MONITOR
# (ver include/kit/monitor.h). Embute ps2dev9, netman, smap, ps2ip-nm e o rgmon.irx do kit.
# Padrões da bancada (0.7.1): lidos do ~/.config/retrogames/bancada.conf, se existir (modelo em
# ferramentas/bancada/bancada.conf.exemplo); só o monitor.o usa.
KIT_BANCADA_CONF ?= $(HOME)/.config/retrogames/bancada.conf
ifneq ($(wildcard $(KIT_BANCADA_CONF)),)
KIT_BANCADA_VAL = $(strip $(shell sed -n 's/^$(1)=\([^ ]*\)$$/\1/p' '$(KIT_BANCADA_CONF)' | tail -n 1))
KIT_MON_DEFS := $(if $(call KIT_BANCADA_VAL,PS2_IP),-DKIT_MON_IP_PS2='"$(call KIT_BANCADA_VAL,PS2_IP)"') \
                $(if $(call KIT_BANCADA_VAL,PS2_MASCARA),-DKIT_MON_MASCARA='"$(call KIT_BANCADA_VAL,PS2_MASCARA)"') \
                $(if $(call KIT_BANCADA_VAL,PS2_GATEWAY),-DKIT_MON_GATEWAY='"$(call KIT_BANCADA_VAL,PS2_GATEWAY)"') \
                $(if $(call KIT_BANCADA_VAL,PC_IP),-DKIT_MON_IP_PC='"$(call KIT_BANCADA_VAL,PC_IP)"') \
                $(if $(call KIT_BANCADA_VAL,MONITOR_PORTA),-DKIT_MON_PORTA=$(call KIT_BANCADA_VAL,MONITOR_PORTA))
endif
$(KIT_BUILD)/kit_monitor.o: $(KIT_DIR)/src/monitor.c $(wildcard $(KIT_DIR)/include/kit/*.h) $(wildcard $(KIT_BANCADA_CONF))
	@mkdir -p $(@D)
	$(EE_CC) -D_EE -G0 -O2 -Wall $(KIT_INCS) $(KIT_MON_DEFS) -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -c $< -o $@
KIT_MONITOR_OBJS := $(KIT_BUILD)/kit_monitor.o $(KIT_BUILD)/kit_irx_ps2dev9.o $(KIT_BUILD)/kit_irx_netman.o \
                    $(KIT_BUILD)/kit_irx_smap.o $(KIT_BUILD)/kit_irx_ps2ip_nm.o $(KIT_BUILD)/kit_irx_rgmon.o \
                    $(KIT_IOP_OBJ)
# 0.9.1: para quem monta o monitor sem o kit.mk (script do port), a lista vem daqui:
#   make -s -f kit/kit.mk KIT_DIR=kit kit-lista-monitor   -> uma linha por item: "fonte <c>", "irx_sdk <nome>",
#   "irx_kit rgmon" (o rgmon.irx sai de iop/rgmon); conferência do FileSiz: kit/ferramentas/confere_irx.py
KIT_MONITOR_FONTES  := src/monitor.c src/iop.c
KIT_MONITOR_IRX_SDK := ps2dev9 netman smap ps2ip-nm
.PHONY: kit-lista-monitor
kit-lista-monitor:
	@for f in $(KIT_MONITOR_FONTES); do echo "fonte $$f"; done
	@for f in $(KIT_MONITOR_IRX_SDK); do echo "irx_sdk $$f"; done
	@echo "irx_kit rgmon"
# ps2ip-nm tem hífen: o nome no C vira ps2ip_nm_irx
$(KIT_BUILD)/kit_irx_ps2ip_nm.c: $(PS2SDK)/iop/irx/ps2ip-nm.irx
	@mkdir -p $(@D)
	$(PS2SDK)/bin/bin2c $< $@ ps2ip_nm_irx
KIT_RGMON := $(KIT_DIR)/iop/rgmon
$(KIT_BUILD)/kit_iop/rgmon.irx: $(wildcard $(KIT_RGMON)/src/*) $(KIT_RGMON)/Makefile $(KIT_DIR)/include/kit/monitor.h
	@mkdir -p $(KIT_BUILD)/kit_iop/rgmon_obj
	$(MAKE) -f $(KIT_RGMON)/Makefile IOP_BIN=$@ IOP_OBJS_DIR=$(KIT_BUILD)/kit_iop/rgmon_obj/ \
	    IOP_SRC_DIR=$(KIT_RGMON)/src/ \
	    IOP_INCS="-I$(KIT_RGMON)/src -I$(PS2SDK)/iop/include -I$(PS2SDK)/common/include"
	@# mesmo cuidado do audsrv (0.3.1): FileSiz do LOAD múltiplo de 4, senão o IOP do console trava;
	@# IRX reprovado é apagado, para o próximo make não embutir (revisão 03/12)
	@python3 $(KIT_DIR)/ferramentas/confere_irx.py $@ || { rm -f $@; exit 1; }
$(KIT_BUILD)/kit_irx_rgmon.c: $(KIT_BUILD)/kit_iop/rgmon.irx
	$(PS2SDK)/bin/bin2c $< $@ rgmon_irx
