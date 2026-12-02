/* Conta, linha por linha, o que um desenho pelo GS como o do port do Rock n' Roll
   Racing (gs/desenho_gs.c, funcao suportada()) teria de deixar para o desenhador de
   software no Mario. So mede: nada aqui muda o desenho do port.

   Regras (a primeira que falha decide o motivo; "aparece" conta todas):
     tela apagada (INIDISP bit 7)              -> GS (preto)
     modo 7; outro modo que nao 0, 1 e 3        -> software
     tiles 16x16 ($2105 bits 4-7)               -> software
     mosaico: tamanho > 1 numa camada da tela principal (e da secundaria, quando a
       mistura soma a secundaria)
     janela: numa camada da tela principal ligada em $212E (TMW), ou da secundaria em
       $212F (TSW) quando a mistura a soma, com a janela 1 ou 2 ligada para a camada em
       $2123-$2125 e nao vazia (esquerda <= direita) ou invertida (como o PpuWindows_Calc:
       vazia e invertida cobre a linha inteira)
     recorte para preto ($2130 bits 6-7, janela de cor)
     mistura de cor ($2131, so as camadas que estao na tela principal e o fundo; $2130
       bits 4-5 != 3), quando muda a cor: com a cor fixa 0, sem metade e sem a tela
       secundaria nao muda nada (o mesmo atalho do PpuDrawWholeLine). Separada em:
         mistura_fundo: so no fundo (0x20), somando a tela secundaria, sem janela de
           cor: o desenhador ja faz com uma paleta pre-misturada
           (PpuPrepareBackdropPalette); um GS faria igual, com uma CLUT pre-misturada;
         mistura_fixa: so com a cor fixa (sem somar a tela secundaria), sem janela de
           cor: a cor de cada ponto depende so do indice da paleta, entao tambem cabe
           numa CLUT pre-misturada (uma por camada);
         mistura_fundo_bg3: fundo e camada 3 (0x24) somando a secundaria, no modo 1: o
           desenhador usa uma tabela de 32 x 256 cores (PpuPrepareLayer3Palette); uma CLUT
           so nao basta (o GS teria de misturar as duas camadas);
         mistura: o resto (mistura ponto a ponto).
     cor direta no modo 3 ($2130 bit 0); hires, entrelacado ou overscan ($2133 bits 0-3)
   Diferencas para o suportada() do RnRR, porque o SMW usa a PPU de outro jeito:
     - o SMW grava $212E igual a $212C (smw_05.c, "RtlPpuWrite(TMW, v2)"): so o $212E
       marcaria janela em todas as linhas; aqui a janela so conta se estiver ligada;
     - o RnRR manda para o software qualquer mistura ligada; o SMW deixa a mistura do
       fundo ligada na maior parte das fases, e a conta separa os casos acima.
   O estado e o do momento em que o motor desenha a linha (ppu_runLine), ja com o HDMA e
   a interrupcao da barra de status das linhas de cima.

   Uso: contar_linhas_gs <pasta com o jogo> <quadros por sala> <sala> [<sala>...]
   Compilar com -Wl,--wrap=ppu_runLine (testes/contar_linhas_gs.py faz tudo).
   SMW_CONTAR_REGS=N mostra os registros da linha 112 a cada N quadros (diagnostico).
   Saida: uma linha "INICIO ..." (titulo, arquivo 1 e a primeira fase, o roteiro do
   salas.c) e uma "SALA <hex> ..." por sala. */
#include "files.h"
#include "src/common_rtl.h"
#include "src/variables.h"
#include "src/snes/snes.h"
#include "src/snes/ppu.h"
#include "src/snes/dma.h"
#include "src/ptbr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;
static uint32_t pixels[SMW_MAX_PITCH * SMW_HEIGHT] __attribute__((aligned(64)));
static int16_t amostras[SMW_MAX_SAMPLES * 2];
static uint8_t ram_base[sizeof(g_ram)];
static Snes snes_base;
static Ppu ppu_base;
static Dma dma_base;

void Die(const char *msg) {
  fprintf(stderr, "Falha no motor: %s\n", msg);
  exit(EXIT_FAILURE);
}

enum {
  M_MODO7, M_MODO_OUTRO, M_16X16, M_MOSAICO, M_JANELA, M_RECORTE, M_MISTURA,
  M_MISTURA_FUNDO_BG3, M_MISTURA_FUNDO, M_MISTURA_FIXA, M_COR_DIRETA, M_HIRES, M_TOTAL
};
static const char *const kMotivos[M_TOTAL] = {
  "modo7", "modo_outro", "tiles16", "mosaico", "janela", "recorte", "mistura",
  "mistura_fundo_bg3", "mistura_fundo", "mistura_fixa", "cor_direta", "hires"
};
/* Motivos que um GS com CLUT pre-misturada tambem faria. */
enum { M_CLUT = (1u << M_MISTURA_FUNDO) | (1u << M_MISTURA_FIXA) };

typedef struct {
  unsigned long linhas, gs, gs_clut, apagadas;
  unsigned long primeiro[M_TOTAL];   /* motivo que decide (o primeiro que falha) */
  unsigned long qualquer[M_TOTAL];   /* a linha tem esse motivo (podem ser varios) */
  unsigned long quadros, quadros_so_gs, quadros_so_gs_clut;
} Conta;

static Conta conta;
static unsigned long regs_a_cada;    /* SMW_CONTAR_REGS (0 = nao mostra) */
static bool quadro_aberto;           /* um quadro comecou (linha 0) e ainda nao foi somado */
static unsigned soft_no_quadro;      /* bits: 1 = linha que nem o GS com CLUT faz; 2 = linha de software */

static void fecha_quadro(void) {
  if (quadro_aberto) {
    if (soft_no_quadro == 0) conta.quadros_so_gs++;
    if ((soft_no_quadro & 1) == 0) conta.quadros_so_gs_clut++;
  }
  quadro_aberto = false;
}

/* A janela 1 ou 2 recorta algo da camada (0-3 BG, 4 OBJ)? Como o PpuWindows_Calc:
   ligada e nao vazia, ou ligada e invertida (vazia e invertida = a linha inteira). */
static bool janela_ligada(const Ppu *p, unsigned layer) {
  uint32_t flags = GET_WINDOW_FLAGS(p, layer);
  return ((flags & kWindow1Enabled) && (p->window1left <= p->window1right || (flags & kWindow1Inversed))) ||
         ((flags & kWindow2Enabled) && (p->window2left <= p->window2right || (flags & kWindow2Inversed)));
}

static bool janela_em(const Ppu *p, unsigned camadas) {
  for (unsigned l = 0; l < 5; ++l)
    if ((camadas & (1u << l)) && janela_ligada(p, l)) return true;
  return false;
}

/* Os motivos da linha, em bits (1 << M_...); 0 = o GS desenha. */
static unsigned motivos(const Ppu *p) {
  unsigned mode = p->bgmode & 7u, main = p->screenEnabled[0] & 0x1fu, sub = p->screenEnabled[1] & 0x1fu;
  unsigned cgw = p->cgwsel, cga = p->cgadsub, m = 0;
  if (mode == 7u) m |= 1u << M_MODO7;
  else if (mode != 0u && mode != 1u && mode != 3u) m |= 1u << M_MODO_OUTRO;
  if (p->bgmode & 0xf0u) m |= 1u << M_16X16;
  unsigned math = cga & 0x3fu & (main | 0x20u), prevent = (cgw >> 4) & 3u;
  bool soma_sub = (cgw & 2u) && sub != 0;
  bool mistura = math && prevent != 3u && (p->fixedColor != 0 || (cga & 0x40u) || soma_sub);
  /* camadas que entram na imagem: as da principal e, se a mistura soma, as da secundaria */
  unsigned usadas = main | (mistura && soma_sub ? sub : 0u);
  if ((p->mosaic & 0xf0u) && (p->mosaic & usadas & 0x0fu)) m |= 1u << M_MOSAICO;
  if (janela_em(p, main & p->screenWindowed[0]) ||
      (mistura && soma_sub && janela_em(p, sub & p->screenWindowed[1])))
    m |= 1u << M_JANELA;
  if ((cgw >> 6) & 3u) m |= 1u << M_RECORTE;
  if (mistura) {
    if (prevent == 0u && soma_sub && math == 0x20u) m |= 1u << M_MISTURA_FUNDO;
    else if (prevent == 0u && !soma_sub) m |= 1u << M_MISTURA_FIXA;
    else if (prevent == 0u && soma_sub && math == 0x24u && mode == 1u) m |= 1u << M_MISTURA_FUNDO_BG3;
    else m |= 1u << M_MISTURA;
  }
  if (mode == 3u && (cgw & 1u)) m |= 1u << M_COR_DIRETA;
  if (p->setini & 0x0fu) m |= 1u << M_HIRES;
  return m;
}

void __real_ppu_runLine(Ppu *ppu, int line);
void __wrap_ppu_runLine(Ppu *ppu, int line) {
  if (line == 0) {
    /* comeco de um quadro desenhado (a linha 0 so prepara) */
    fecha_quadro();
    conta.quadros++;
    quadro_aberto = true;
    soft_no_quadro = 0;
  } else {
    if (regs_a_cada && (line == 20 || line == 112 || line == 200) && (conta.quadros - 1) % regs_a_cada == 0)
      fprintf(stderr, "REGS quadro %lu linha %d: modo %02x mosaico %02x TM %02x TS %02x TMW %02x TSW %02x "
              "janelas %06x j1 %u-%u j2 %u-%u cgwsel %02x cgadsub %02x fixa %04x inidisp %02x motivos %03x\n",
              conta.quadros, line, ppu->bgmode, ppu->mosaic, ppu->screenEnabled[0], ppu->screenEnabled[1],
              ppu->screenWindowed[0], ppu->screenWindowed[1], (unsigned)ppu->windowsel & 0xffffffu,
              ppu->window1left, ppu->window1right, ppu->window2left, ppu->window2right,
              ppu->cgwsel, ppu->cgadsub, ppu->fixedColor, ppu->inidisp, motivos(ppu));
    conta.linhas++;
    if (ppu->inidisp & 0x80u) {
      conta.apagadas++;
      conta.gs++;
      conta.gs_clut++;
    } else {
      unsigned m = motivos(ppu);
      if (m == 0) conta.gs++;
      if ((m & ~(unsigned)M_CLUT) == 0) conta.gs_clut++;
      else soft_no_quadro |= 1;
      if (m) {
        soft_no_quadro |= 2;
        for (int i = 0; i < M_TOTAL; ++i)
          if (m & (1u << i)) conta.qualquer[i]++;
        for (int i = 0; i < M_TOTAL; ++i)
          if (m & (1u << i)) { conta.primeiro[i]++; break; }
      }
    }
  }
  __real_ppu_runLine(ppu, line);
}

static void imprime(const char *rotulo) {
  fecha_quadro();
  printf("%s linhas=%lu gs=%lu gs_clut=%lu apagadas=%lu soft=%lu quadros=%lu quadros_so_gs=%lu "
         "quadros_so_gs_clut=%lu", rotulo, conta.linhas, conta.gs, conta.gs_clut, conta.apagadas,
         conta.linhas - conta.gs, conta.quadros, conta.quadros_so_gs, conta.quadros_so_gs_clut);
  for (int i = 0; i < M_TOTAL; ++i) printf(" %s=%lu/%lu", kMotivos[i], conta.primeiro[i], conta.qualquer[i]);
  printf("\n");
  memset(&conta, 0, sizeof(conta));
}

/* Mesmo roteiro do salas.c: titulo, arquivo 1 e a primeira fase. */
static const struct { unsigned inicio, fim; uint16_t botoes; } roteiro[] = {
  {200, 204, 0x008}, {245, 249, 0x008}, {365, 369, 0x008},
  {700, 705, 0x001}, {760, 765, 0x001}, {975, 1000, 0x040},
  {1030, 1038, 0x001}, {1300, 1302, 0x002}, {1450, 1485, 0x040},
  {1580, 1588, 0x001}
};

static uint16_t entrada_no_passo(unsigned passo) {
  uint16_t botoes = 0;
  for (size_t i = 0; i < sizeof(roteiro) / sizeof(roteiro[0]); ++i)
    if (passo >= roteiro[i].inicio && passo <= roteiro[i].fim) botoes |= roteiro[i].botoes;
  return botoes;
}

static void quadro(uint16_t botoes) {
  smw_frame(botoes, 0, 1, amostras, SMW_SAMPLES, true);
}

int main(int argc, char **argv) {
  if (argc < 4) {
    fprintf(stderr, "uso: %s <pasta com o jogo> <quadros por sala> <sala> [<sala>...]\n", argv[0]);
    return EXIT_FAILURE;
  }
  setbuf(stdout, NULL);
  uint8_t *rom;
  uint32_t crc;
  char arquivo[SMW_PATH];
  if (smw_find_rom(argv[1], &rom, arquivo, &crc) != ROM_GOOD) {
    fprintf(stderr, "O carregador rejeitou a cópia do jogo.\n");
    return EXIT_FAILURE;
  }
  unsigned quadros = strtoul(argv[2], NULL, 0);
  if (getenv("SMW_CONTAR_REGS")) regs_a_cada = strtoul(getenv("SMW_CONTAR_REGS"), NULL, 0);
  g_ptbr = getenv("SMW_INGLES") == NULL;
  smw_start(rom, pixels);
  free(rom);
  if (getenv("SMW_LARGO")) smw_set_widescreen(true, pixels, SMW_MAX_PITCH);
  memset(&conta, 0, sizeof(conta));
  for (unsigned passo = 0; passo < 1800; ++passo) quadro(entrada_no_passo(passo));
  if (misc_game_mode != 0x14) {
    fprintf(stderr, "O roteiro inicial não chegou numa fase (modo %02x).\n", misc_game_mode);
    return EXIT_FAILURE;
  }
  imprime("INICIO");
  memcpy(ram_base, g_ram, sizeof(g_ram));
  snes_base = *g_snes;
  ppu_base = *g_snes->ppu;
  dma_base = *g_snes->dma;

  for (int a = 3; a < argc; ++a) {
    unsigned sala = strtoul(argv[a], NULL, 0);
    memcpy(g_ram, ram_base, sizeof(g_ram));
    *g_snes = snes_base;
    *g_snes->ppu = ppu_base;
    *g_snes->dma = dma_base;
    player_xpos = player_ypos = 0;
    player_current_state = 0;
    misc_intro_level_flag = 0;
    flag_use_secondary_entrance = 0;
    counter_sublevels_entered = 1;
    ow_players_map[0] = sala >> 8;
    misc_subscreen_exit_entrance_number_lo[0] = sala & 0xff;
    misc_game_mode = 0x11;
    /* Como no jogo: o apagar do mapa (mosaico crescendo) deixa 0xF0, e o acender da
       sala desce ate 0x00. A copia da RAM e de dentro de uma fase (0x00): sem isto o
       acender terminava em 0x10 e a sala inteira ficava com mosaico 2 (so no teste;
       o salas.c entra nas salas do mesmo jeito). */
    mirror_mosaic_size_and_bgenable = 0xF0;
    unsigned chegou = 0, f;
    uint32_t aleatorio = 0x19b35a2du ^ (sala * 1013u);
    for (f = 0; f < quadros; ++f) {
      aleatorio ^= aleatorio << 13;
      aleatorio ^= aleatorio >> 17;
      aleatorio ^= aleatorio << 5;
      uint16_t botoes = ((f / (quadros / 4 + 1)) & 1 ? 0x040 : 0x080) | 0x002 |
                        ((f % 90) < 24 ? 0x001 : 0);
      if ((aleatorio & 255) == 0) botoes |= 0x100;
      if ((aleatorio & 511) == 1) botoes |= 0x200;
      quadro(botoes);
      if (misc_game_mode == 0x14) chegou = 1;
      else if (chegou) break;
    }
    char rotulo[32];
    snprintf(rotulo, sizeof(rotulo), "SALA %03X chegou=%u", sala, chegou);
    imprime(rotulo);
  }
  return EXIT_SUCCESS;
}
