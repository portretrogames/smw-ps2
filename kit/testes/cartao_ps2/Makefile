# make -C testes/cartao_ps2 -> teste_cartao.elf (bancada: rgforge console testes/cartao_ps2/teste_cartao.elf)
EE_BIN = teste_cartao.elf
# O kit.mk entra antes do "all:" e a regra do audsrv.irx virava o alvo padrão (K10, 0.7.0)
.DEFAULT_GOAL := all
EE_OBJS = build/main.o
KIT_DIR := ../..
KIT_BUILD := build
include $(KIT_DIR)/kit.mk
KIT_CFLAGS_EXTRA += -DKIT_CARTAO_TESTE   # a releitura que "não confere" pode ser forçada (main.c)
EE_OBJS += $(KIT_OBJS)
EE_INCS += $(KIT_INCS)
EE_LIBS += $(KIT_LIBS)

all: $(EE_BIN)
build/main.o: main.c
	@mkdir -p build
	$(EE_CC) -D_EE -G0 -O2 -Wall $(KIT_INCS) -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -c $< -o $@

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
