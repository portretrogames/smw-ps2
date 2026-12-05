#ifndef KSNES_PORT_FILES_H
#define KSNES_PORT_FILES_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { KSNES_PATH = 512 };
/* ROM do jogo: 1 MB, sem cabecalho, LoROM. */
/* Tambem em jogo.h (os dois podem ser incluidos juntos). */
#include "jogo_snes.h"   /* do jogo: nomes, pastas, tamanho e CRC da ROM */
#define KSNES_ROM_BYTES JOGO_SNES_ROM_BYTES
typedef enum { ROM_MISSING, ROM_GOOD, ROM_BAD_SIZE, ROM_BAD_CRC,
               ROM_IO_ERROR, ROM_BAD_ZIP, ROM_NO_MEMORY } RomResult;
bool ksnes_boot_folder(const char *elf, char folder[KSNES_PATH]);
/* Procura RNRR.SFC (ou dentro de RNRR.ZIP) e confere tamanho e CRC32. */
RomResult ksnes_find_rom(const char *boot, uint8_t **rom, char path[KSNES_PATH], uint32_t *crc);
bool ksnes_path_is_disc(const char *path);
/* Chame uma vez depois de mcman/mcserv e mcInit, com o resultado. */
void ksnes_enable_memory_card(bool available);
/* O jogo nao tem SRAM (o progresso e por senha): so os ajustes do port sao gravados. */
/* Lugar onde os ajustes estao sendo guardados (depois de ksnes_read_saved_options
   ou ksnes_save_options). */
const char *ksnes_save_location(void);
/* Uma linha por lugar possivel (pendrive, Memory Cards), para a tela de partida. */
void ksnes_storage_report(char *out, size_t size);
/* De onde os ajustes foram lidos, ou por que nada foi lido (tela de partida). */
void ksnes_load_report(char *out, size_t size);
/* Mensagem curta ("AJUSTES SALVOS: ..."); serial muda a cada mensagem nova. */
const char *ksnes_notice(unsigned *serial);

/* Ajustes (tela AJUSTES na abertura, RNRR.CFG do Gravador e RNRR.OPT).
   tela: 0 = 4:3, 1 = 16:9. video: KSNES_VIDEO_*. idioma: 0 = portugues,
   1 = ingles. suave: nao e mais usado (v4m; a linha antiga do RNRR.OPT e ignorada). compat: 1 = saida
   de 512 colunas (TV ou adaptador que nao aceitou a de 1280).
   KSNES_OPT_ASK = sem valor (o jogador escolhe na tela de ajustes). */
enum { KSNES_OPT_ASK = -1 };
enum { KSNES_VIDEO_240P = 0, KSNES_VIDEO_480P = 1, KSNES_VIDEO_480I = 2 };
typedef struct { int tela, video, idioma, suave, compat; } KsnesOptions;
/* Todos os campos em KSNES_OPT_ASK. */
void ksnes_options_clear(KsnesOptions *o);
/* RNRR.CFG do Gravador (pasta do jogo ou ISO). Depois de ksnes_find_rom. */
void ksnes_read_config(KsnesOptions *o);
/* RNRR.OPT (pendrive ou Memory Card): preenche so os campos que estao no
   arquivo. Depois de ksnes_find_rom. true se achou um arquivo valido. */
bool ksnes_read_saved_options(KsnesOptions *o);
/* Grava agora. Se nao der, fica pendente para ksnes_options_flush. */
bool ksnes_save_options(const KsnesOptions *o);
/* Troca feita no jogo (L2+R2+X, L2+R2+CIRCULO): fica pendente ate
   ksnes_options_flush gravar. */
void ksnes_options_changed(const KsnesOptions *o);
/* Tenta gravar o que estiver pendente (chame de vez em quando, fora do laco
   quente). true se nao sobrou nada pendente. */
bool ksnes_options_flush(void);

/* v4m (trapacas): texto lido do primeiro lugar do save que o tiver (e do CD, com disc_too);
   bytes lidos ou -1, e lugar = de onde veio. ksnes_write_text grava no lugar do save. */
int ksnes_read_text(const char *name, char *buf, int cap, bool disc_too, char *lugar, size_t lugar_n);
bool ksnes_write_text(const char *name, const char *text, int n);
#endif
