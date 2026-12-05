"""prepara_fonte.py <cópia do engine/src do Mario>: põe os ganchos de teste na CÓPIA (nunca no port).
Pode rodar de novo: cada troca tem uma marca e não repete. Sem as definições abaixo o código fica igual ao do port.
 -DTESTE_ROMS     roda ROM comum: NMI, APU de verdade nas portas $2140-$2143 andando a cada linha, WAI, e sem os
                  "32 ciclos de APU" forçados a cada acesso às portas (o atalho do snesrev deixa o relógio da APU errado)
 -DTESTE_SOM      apu.c/dsp.c avisam cada escrita do SPC700 na RAM de som / no DSP e cada amostra gerada
 -DTESTE_SOM_DSP  dsp_write avisa cada escrita de registrador (caminho do player C, sem SPC700)
 -DCORRIGE_KON    a correção proposta do KON (nota começa na amostra 0 do BRR, fase zerada), para medir"""
import sys
base = sys.argv[1].rstrip("/") + "/snes/"

def edita(arq, pares):
    p = base + arq
    s = open(p, encoding="utf-8").read()
    for marca, a, b in pares:
        if marca in s:
            continue
        if s.count(a) != 1:
            raise SystemExit(f"prepara_fonte: {arq} mudou, trecho não achado uma vez só: {a[:60]!r}")
        s = s.replace(a, b)
    open(p, "w", encoding="utf-8").write(s)

edita("snes.c", [
    ("#ifdef TESTE_ROMS\n        snes->cpu->nmiWanted = true;",
     "        //snes->cpu->nmiWanted = true; // request NMI on CPU",
     "#ifdef TESTE_ROMS\n        snes->cpu->nmiWanted = true;\n#endif\n        //snes->cpu->nmiWanted = true; // request NMI on CPU"),
    ("#ifndef TESTE_ROMS\n    if (!g_is_uploading_apu)",
     "    if (!g_is_uploading_apu)\n      return 0;",
     "#ifndef TESTE_ROMS\n    if (!g_is_uploading_apu)\n      return 0;\n#endif"),
    ("#ifndef TESTE_ROMS\n    snes->apuCatchupCycles = 32;",
     "    snes->apuCatchupCycles = 32;\n    snes_catchupApu(snes); // catch up the apu before reading",
     "#ifndef TESTE_ROMS\n    snes->apuCatchupCycles = 32;\n#endif\n    snes_catchupApu(snes); // catch up the apu before reading"),
    ("snes->apu->inPorts[adr & 3] = val;",
     "    RtlApuWrite(0x2100 + adr, val);\n    return;",
     "#ifdef TESTE_ROMS\n    snes_catchupApu(snes);\n    snes->apu->inPorts[adr & 3] = val;\n#else\n"
     "    RtlApuWrite(0x2100 + adr, val);\n#endif\n    return;"),
    ("    snes->vPos++;\n#ifdef TESTE_ROMS",
     "    snes->vPos++;",
     "    snes->vPos++;\n#ifdef TESTE_ROMS\n    snes_catchupApu(snes);\n#endif"),
])
edita("cpu.c", [
    ("repete o WAI",
     "    case 0xcb: { // wai imp\n",
     "    case 0xcb: { // wai imp\n#ifdef TESTE_ROMS\n"
     "      if (!cpu->nmiWanted && !cpu->irqWanted) cpu->pc--;   /* espera a interrupção: repete o WAI */\n"
     "      break;\n#endif\n"),
])
edita("apu.c", [
    ("teste_evento(1, apu->dspAdr", "      if(apu->dspAdr < 0x80) dsp_write(apu->dsp, apu->dspAdr, val);",
     "#ifdef TESTE_SOM\n      { extern void teste_evento(int, unsigned, unsigned); if(apu->dspAdr < 0x80) teste_evento(1, apu->dspAdr, val); }\n#endif\n"
     "      if(apu->dspAdr < 0x80) dsp_write(apu->dsp, apu->dspAdr, val);"),
    ("teste_evento(0, adr", "  apu->ram[adr] = val;",
     "#ifdef TESTE_SOM\n  { extern void teste_evento(int, unsigned, unsigned); teste_evento(0, adr, val); }\n#endif\n  apu->ram[adr] = val;"),
])
edita("dsp.c", [
    ("teste_amostra(totalL", "  dsp->evenCycle = !dsp->evenCycle;\n}",
     "#ifdef TESTE_SOM\n  { extern void teste_amostra(int, int); teste_amostra(totalL, totalR); }\n#endif\n  dsp->evenCycle = !dsp->evenCycle;\n}"),
    ("TESTE_SOM_DSP", "void dsp_write(Dsp* dsp, uint8_t adr, uint8_t val) {\n",
     "void dsp_write(Dsp* dsp, uint8_t adr, uint8_t val) {\n#ifdef TESTE_SOM_DSP\n  { extern void teste_evento(int, unsigned, unsigned); teste_evento(1, adr, val); }\n#endif\n"),
    ("dsp->channel[ch].konPula = true",
     "          dsp->channel[ch].adsrState = dsp->channel[ch].useGain ? 3 : 0;\n        }\n#endif",
     "          dsp->channel[ch].adsrState = dsp->channel[ch].useGain ? 3 : 0;\n#ifdef CORRIGE_KON\n"
     "          /* como no hardware: a nota começa na amostra 0 do BRR com a fase zerada */\n"
     "          dsp_decodeBrr(dsp, ch);\n          dsp->channel[ch].pitchCounter = 0x0fff;\n          dsp->channel[ch].konPula = true;\n#endif\n        }\n#endif"),
    ("if(dsp->channel[ch].konPula)",
     "  int newCounter = dsp->channel[ch].pitchCounter + pitch;\n  if(newCounter > 0xffff) {",
     "  int newCounter = dsp->channel[ch].pitchCounter + pitch;\n#ifdef CORRIGE_KON\n"
     "  if(dsp->channel[ch].konPula) { dsp->channel[ch].konPula = false; newCounter = dsp->channel[ch].pitchCounter; }\n#endif\n"
     "  if(newCounter > 0xffff) {"),
])
edita("dsp.h", [("konPula", "  bool keyOff;\n", "  bool keyOff;\n  bool konPula; /* só com CORRIGE_KON (teste) */\n")])

# os 64 bytes do IPL (ROM de partida do SPC700) saem do apu.c da cópia para o ipl.h do ref_driver
import re
a = open(base + "apu.c", encoding="utf-8").read()
m = re.search(r"bootRom\[0x40\]\s*=\s*\{([^}]*)\}", a)
if not m:
    raise SystemExit("prepara_fonte: bootRom não achado no apu.c")
open(sys.argv[2] if len(sys.argv) > 2 else "ipl.h", "w").write(
    "static const uint8_t ipl[64] = {" + m.group(1).strip() + "};\n")
print("ok")
