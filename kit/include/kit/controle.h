/*
 * kit/controle.h — controle do PS2 via libpad (módulo "controle" do kit).
 *
 * Carrega rom0:SIO2MAN e rom0:PADMAN (presentes em toda BIOS de PS2) e abre
 * até 2 portas. Os botões vêm ATIVOS EM 0, no layout do PS1/PS2:
 *   bit 0 Select, 1 L3, 2 R3, 3 Start, 4 Cima, 5 Direita, 6 Baixo,
 *   7 Esquerda, 8 L2, 9 R2, 10 L1, 11 R1, 12 Triângulo, 13 Círculo,
 *   14 X, 15 Quadrado.
 * 0.3.3: analógico. Um DualShock (2) conectado é posto em modo analógico sem
 * trava (o botão ANALOG continua trocando o modo); com o modo analógico ligado
 * os sticks vêm em lx/ly/rx/ry (0-255, 128 = centro; y cresce para baixo).
 * Sem vibração.
 */
#ifndef KIT_CONTROLE_H
#define KIT_CONTROLE_H

#include <stdint.h>

#define KIT_BOTAO_SELECT   0x0001u
#define KIT_BOTAO_L3       0x0002u
#define KIT_BOTAO_R3       0x0004u
#define KIT_BOTAO_START    0x0008u
#define KIT_BOTAO_CIMA     0x0010u
#define KIT_BOTAO_DIREITA  0x0020u
#define KIT_BOTAO_BAIXO    0x0040u
#define KIT_BOTAO_ESQUERDA 0x0080u
#define KIT_BOTAO_L2       0x0100u
#define KIT_BOTAO_R2       0x0200u
#define KIT_BOTAO_L1       0x0400u
#define KIT_BOTAO_R1       0x0800u
#define KIT_BOTAO_TRIANGULO 0x1000u
#define KIT_BOTAO_CIRCULO  0x2000u
#define KIT_BOTAO_X        0x4000u
#define KIT_BOTAO_QUADRADO 0x8000u

typedef struct {
    int      conectado;     /* 1 = controle pronto nesta porta */
    uint16_t botoes;        /* ativo em 0; 0xFFFF se desconectado */
    int      analogico;     /* 1 = modo analógico ligado: lx..ry valem */
    uint8_t  lx, ly;        /* stick esquerdo (128 = centro) */
    uint8_t  rx, ry;        /* stick direito */
} kit_controle_estado;

/* Abre 'portas' portas (1 ou 2). Devolve quantas abriram (0 = nenhuma:
 * o programa decide se segue sem controle). */
/* 0.9.1: chamar ANTES de kit_controle_iniciar. 1 = módulos X da BIOS (rom0:XSIO2MAN e rom0:XPADMAN; o cartão
 * passa a usar rom0:XMCMAN/XMCSERV e mcInit(MC_TYPE_XMC)), como os jogos comerciais carregam e o modo ISO do
 * OPL espera (exigência medida no RnRR). Se a BIOS não tiver o XSIO2MAN, cai nos comuns (SIO2MAN/PADMAN).
 * Padrão 0: tudo como antes. */
void kit_controle_modulos_x(int sim);
/* 1 = XSIO2MAN carregado (o cartão usa XMCMAN/XMCSERV, mesmo se o XPADMAN tiver falhado: os dois
 * combinam com o XSIO2MAN); 0 = módulos comuns; -1 = X pedido e kit_controle_iniciar ainda não carregou o
 * SIO2MAN (o cartão recusa: chame o controle antes, como sempre foi a regra). */
int kit_controle_usa_x(void);
int kit_controle_iniciar(int portas);

/* Lê a porta (0 ou 1); chamar uma vez por quadro. Devolve e->conectado. */
int kit_controle_ler(int porta, kit_controle_estado *e);

/* Máscara ATIVA EM 1 (como KIT_BOTAO_*) das direções que o stick esquerdo
 * aponta além da zona morta 'zona' (distância do centro, 1..127; ex.: 64).
 * 0 = nada ou sem analógico. Para somar a e->botoes (ativo em 0), inverta:
 * botoes & ~mascara. */
static inline uint16_t kit_controle_stick_direcional(const kit_controle_estado *e, int zona)
{
    uint16_t d = 0;
    int dx, dy;
    if (!e->conectado || !e->analogico) return 0;
    if (zona < 1) zona = 1;
    if (zona > 127) zona = 127;
    dx = (int)e->lx - 128; dy = (int)e->ly - 128;
    if (dx < -zona) d |= KIT_BOTAO_ESQUERDA;
    if (dx > zona) d |= KIT_BOTAO_DIREITA;
    if (dy < -zona) d |= KIT_BOTAO_CIMA;
    if (dy > zona) d |= KIT_BOTAO_BAIXO;
    return d;
}

/* 0.15.0 (teste no RnRR, 04/12/2026), ideia do zelda3-ps2 (gogeta456, ps2_pad.c, MIT): stick como direcional de 8 direções
 * com zona morta REDONDA e histerese (entra a partir de 'entra', só sai abaixo de 'sai'; 1 <= sai <= entra <= 127),
 * e setores iguais de 45°: reto quando o outro eixo é menor que tan(22,5°) ≈ 106/256 deste.
 * O estado (um por stick) guarda se está fora da zona. Máscara ativa em 1, como a de cima. */
typedef struct { uint8_t fora; } kit_stick_estado;
static inline uint16_t kit_controle_stick_8dir(const kit_controle_estado *e, kit_stick_estado *s, int entra, int sai)
{
    int dx, dy, ax, ay, r2;
    uint16_t d = 0;
    if (!e->conectado || !e->analogico) { s->fora = 0; return 0; }
    /* revisão: raios de 1 a 127 e sai <= entra (sai 0 nunca soltava; o centro dava Baixo+Direita) */
    if (entra < 1) entra = 1;
    if (entra > 127) entra = 127;
    if (sai < 1) sai = 1;
    if (sai > entra) sai = entra;
    dx = (int)e->lx - 128; dy = (int)e->ly - 128;
    r2 = dx * dx + dy * dy;
    if (s->fora) { if (r2 < sai * sai) s->fora = 0; }
    else if (r2 >= entra * entra) s->fora = 1;   /* >=: com entra 127, Direita e Baixo puros (127) também entram */
    if (!s->fora) return 0;
    ax = dx < 0 ? -dx : dx; ay = dy < 0 ? -dy : dy;
    if (ay * 256 >= ax * 106) d |= dy < 0 ? KIT_BOTAO_CIMA : KIT_BOTAO_BAIXO;
    if (ax * 256 >= ay * 106) d |= dx < 0 ? KIT_BOTAO_ESQUERDA : KIT_BOTAO_DIREITA;
    return d;
}

/* Direções opostas apertadas juntas (direcional + stick, ou controle gasto) se cancelam: muitos jogos
 * de SNES nunca viram Esquerda+Direita juntas e fazem coisas estranhas. Máscara ativa em 1. */
static inline uint16_t kit_controle_cancela_opostos(uint16_t m)
{
    if ((m & (KIT_BOTAO_ESQUERDA | KIT_BOTAO_DIREITA)) == (KIT_BOTAO_ESQUERDA | KIT_BOTAO_DIREITA))
        m &= (uint16_t)~(KIT_BOTAO_ESQUERDA | KIT_BOTAO_DIREITA);
    if ((m & (KIT_BOTAO_CIMA | KIT_BOTAO_BAIXO)) == (KIT_BOTAO_CIMA | KIT_BOTAO_BAIXO))
        m &= (uint16_t)~(KIT_BOTAO_CIMA | KIT_BOTAO_BAIXO);
    return m;
}

#endif
