#include "files.h"
#ifdef _EE
#include JOGO_SNES_ICONE_H
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unzip.h>
#include <zlib.h>
#ifdef _EE
#include <libmc.h>
/* Flags de abertura do IOP usadas pelo MCSERV (nao sao as da newlib). */
enum { CARD_O_RDONLY = 0x0001, CARD_O_RDWR = 0x0003, CARD_O_CREAT = 0x0200 };
/* mcSetFileInfo: muda so os atributos; leitura + escrita + execucao. */
enum { CARD_INFO_ATTR = 0x0004, CARD_ATTR_RWX = 0x0007 };
#endif

/* O jogo nao tem SRAM (o progresso e por senha): so os ajustes do port
   (o .OPT do jogo, JOGO_SNES_ARQ ".OPT") sao gravados. Eles podem ficar ao lado da ROM (pendrive ou outra
   pasta gravavel) ou num Memory Card. Quando o jogo abre por imagem de disco
   (modo ISO do OPL) o pendrive pertence ao driver do OPL, entao so os
   Memory Cards servem. Os cartoes sao acessados direto pelo MCSERV (libmc),
   sem a camada generica de arquivos, como os jogos comerciais fazem. */
enum { STORE_FOLDER, STORE_MC0, STORE_MC1, STORE_COUNT };
typedef enum { CARD_READY, CARD_ABSENT, CARD_UNFORMATTED, CARD_WRONG_TYPE,
               CARD_NO_DRIVER } CardState;

/* Espaco que sobra num Memory Card alem do icone (KB). */
enum { ICON_SPARE_KB = 16 };

static char folder_dir[KSNES_PATH];
static bool rom_on_disc;           /* o jogo veio da ISO (cdrom0:) */
static bool memory_card_ok;
static int active_store = -1;
static int card_free_kb[2];
static const char *const kCardDirs[2] = {"mc0:/" JOGO_SNES_PASTA_MC "/", "mc1:/" JOGO_SNES_PASTA_MC "/"};

void ksnes_enable_memory_card(bool available) { memory_card_ok = available; }

bool ksnes_path_is_disc(const char *path) {
  return path && (strncmp(path, "cdrom", 5) == 0 || strncmp(path, "cdfs", 4) == 0);
}

static bool join_path(char *out, const char *dir, const char *name) {
  size_t n = strlen(dir);
  const char *sep = n && dir[n-1] != '/' && dir[n-1] != ':' ? "/" : "";
  int used = snprintf(out, KSNES_PATH, "%s%s%s", dir, sep, name);
  return used >= 0 && used < KSNES_PATH;
}

bool ksnes_boot_folder(const char *elf, char folder[KSNES_PATH]) {
  if (!elf || strlen(elf) >= KSNES_PATH) return false;
  strcpy(folder, elf);
  for (char *p = folder; *p; ++p)
    if (*p == '\\') *p = '/';
  char *slash = strrchr(folder, '/');
  char *colon = strchr(folder, ':');
  if (slash) slash[1] = '\0';
  else if (colon) colon[1] = '\0';
  else { folder[0] = '\0'; return false; }
  return true;
}

/* ---------------------------------------------------------------- ROM --- */

static RomResult verify_rom(uint8_t *data, uint32_t *crc) {
  *crc = (uint32_t)crc32(0, data, KSNES_ROM_BYTES);
  return *crc == JOGO_SNES_ROM_CRC ? ROM_GOOD : ROM_BAD_CRC;
}

static RomResult read_zip_member(unzFile z, unsigned size, uint8_t **out, uint32_t *crc) {
  if (size != KSNES_ROM_BYTES) return ROM_BAD_SIZE;
  if (unzOpenCurrentFile(z) != UNZ_OK) return ROM_IO_ERROR;
  uint8_t *buf = malloc(size);
  if (!buf) { unzCloseCurrentFile(z); return ROM_NO_MEMORY; }
  unsigned pos = 0;
  while (pos < size) {
    int n = unzReadCurrentFile(z, buf + pos, size - pos);
    if (n <= 0) break;
    pos += (unsigned)n;
  }
  int closed = unzCloseCurrentFile(z);
  RomResult result = ROM_IO_ERROR;
  if (closed == UNZ_OK && pos == size) result = verify_rom(buf, crc);
  if (result == ROM_GOOD) *out = buf;
  else free(buf);
  return result;
}

static RomResult read_zip(const char *path, uint8_t **out, uint32_t *crc) {
  FILE *probe = fopen(path, "rb");
  if (!probe) return ROM_MISSING;
  fclose(probe);
  unzFile z = unzOpen(path);
  if (!z) return ROM_BAD_ZIP;
  RomResult result = ROM_BAD_ZIP;
  for (int step = unzGoToFirstFile(z); step == UNZ_OK; step = unzGoToNextFile(z)) {
    unz_file_info info;
    char name[256];
    if (unzGetCurrentFileInfo(z, &info, name, sizeof(name), NULL, 0, NULL, 0) != UNZ_OK) break;
    if (info.size_filename < 4 || info.size_filename >= sizeof(name)) continue;
    name[info.size_filename] = 0;
    const char *ext = name + info.size_filename - 4;
    if (strcasecmp(ext, ".sfc") != 0 && strcasecmp(ext, ".smc") != 0) continue;
    result = read_zip_member(z, info.uncompressed_size, out, crc);
    if (result == ROM_GOOD || result == ROM_NO_MEMORY) break;
  }
  unzClose(z);
  return result;
}

static RomResult read_rom(const char *path, uint8_t **out, uint32_t *crc) {
  FILE *f = fopen(path, "rb");
  if (!f) return ROM_MISSING;
  RomResult result = ROM_IO_ERROR;
  if (fseek(f, 0, SEEK_END) != 0) goto done;
  long size = ftell(f);
  if (size < 0) goto done;
  if (size != KSNES_ROM_BYTES) {
    result = ROM_BAD_SIZE;
    goto done;
  }
  if (fseek(f, 0, SEEK_SET) != 0) goto done;
  uint8_t *data = malloc(KSNES_ROM_BYTES);
  if (!data) { result = ROM_NO_MEMORY; goto done; }
  if (fread(data, 1, KSNES_ROM_BYTES, f) == KSNES_ROM_BYTES) {
    result = verify_rom(data, crc);
    if (result == ROM_GOOD) {
      *out = data;
      goto done;
    }
  }
  free(data);
done:
  fclose(f);
  return result;
}

/* Tenta todos os nomes conhecidos em todas as pastas. Um arquivo que existe
   mas nao e o cartucho esperado nao interrompe a busca; so e relatado se nao
   aparecer nenhuma copia valida. */
RomResult ksnes_find_rom(const char *boot, uint8_t **rom, char path[KSNES_PATH], uint32_t *crc) {
  const char *folders[] = {boot, "mass:/APPS/" JOGO_SNES_PASTA "/", "mass0:/APPS/" JOGO_SNES_PASTA "/",
                          (boot && *boot) ? NULL : "cdrom0:/"};
  static const char *names[] = {JOGO_SNES_ROM_NOMES};
  RomResult first_error = ROM_MISSING;
  char error_path[KSNES_PATH] = "";
  uint32_t error_crc = 0;
  *rom = NULL;
  for (size_t i = 0; i < sizeof(folders)/sizeof(folders[0]); ++i) {
    const char *dir = folders[i];
    if (!dir || !*dir) continue;
    bool disc = ksnes_path_is_disc(dir);
    for (size_t j = 0; j < sizeof(names)/sizeof(names[0]); ++j) {
      if (!join_path(path, dir, names[j])) continue;
      bool zip = strcasecmp(strrchr(names[j], '.'), ".zip") == 0;
      RomResult result = zip ? read_zip(path, rom, crc) : read_rom(path, rom, crc);
      if (disc && result == ROM_MISSING && strlen(path) + 2 < KSNES_PATH) {
        strcat(path, ";1");
        result = zip ? read_zip(path, rom, crc) : read_rom(path, rom, crc);
      }
      if (result == ROM_GOOD) {
        if (disc) folder_dir[0] = '\0';
        else strcpy(folder_dir, dir);
        rom_on_disc = disc;
        return ROM_GOOD;
      }
      if (result == ROM_NO_MEMORY) return result;
      if (result != ROM_MISSING && first_error == ROM_MISSING) {
        first_error = result;
        strcpy(error_path, path);
        error_crc = *crc;
      }
    }
  }
  if (first_error != ROM_MISSING) {
    strcpy(path, error_path);
    *crc = error_crc;
  }
  return first_error;
}

/* ------------------------------------------------------- file access --- */

/* Resultados de file_read() alem da contagem de bytes. */
enum { FILE_ABSENT = -1, FILE_ERROR = -2 };

#ifdef _EE
static uint8_t card_buf[4096] __attribute__((aligned(64)));

static int card_wait(void) {
  int result = -1;
  mcSync(0, NULL, &result);
  return result;
}

/* "mc0:/<PASTA_MC>/<ARQ>.OPT" -> porta 0, "/<PASTA_MC>/<ARQ>.OPT" (ex.: RNRRPS2/RNRR.OPT) */
static bool card_path(const char *path, int *port, const char **name) {
  if (strncmp(path, "mc", 2) != 0 || (path[2] != '0' && path[2] != '1') || path[3] != ':')
    return false;
  *port = path[2] - '0';
  *name = path + 4;
  return true;
}

/* Alguns arquivos ficam no cartao sem permissao de leitura ou escrita (jeito
   como certos drivers da BIOS criam arquivos): o driver abre, depois recusa
   ler ou gravar com -5. Isto devolve leitura, escrita e execucao ao arquivo,
   mantendo os outros atributos e o conteudo. */
static bool card_set_access(int port, const char *name) {
  static sceMcTblGetDir info __attribute__((aligned(64)));
  memset(&info, 0, sizeof(info));
  unsigned attr = 0;
  if (mcGetDir(port, 0, name, 0, 1, &info) == 0 && card_wait() == 1) attr = info.AttrFile;
  memset(&info, 0, sizeof(info));
  info.AttrFile = (unsigned short)(attr | CARD_ATTR_RWX);
  if (mcSetFileInfo(port, 0, name, &info, CARD_INFO_ATTR) != 0) return false;
  return card_wait() == 0;
}

static int card_delete(int port, const char *name) {
  int submitted = mcDelete(port, 0, name);
  return submitted != 0 ? submitted : card_wait();
}

/* Le no maximo cap bytes, nunca alem do fim do arquivo: alguns drivers da BIOS
   recusam uma leitura que pede mais do que o arquivo tem. */
static int card_read(int port, const char *name, uint8_t *buf, int cap) {
  if (cap > (int)sizeof(card_buf)) return FILE_ERROR;
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (mcOpen(port, 0, name, CARD_O_RDONLY) != 0) return FILE_ERROR;
    int fd = card_wait();
    if (fd == -4) return FILE_ABSENT;
    if (fd == -5 && attempt == 0 && card_set_access(port, name)) continue;
    if (fd < 0) return FILE_ERROR;
    int size = -1, got = -1;
    if (mcSeek(fd, 0, 2) == 0) size = card_wait();         /* SEEK_END */
    if (size >= 0 && mcSeek(fd, 0, 0) == 0 && card_wait() == 0) {
      int want = size < cap ? size : cap;
      got = 0;
      if (want > 0 && mcRead(fd, card_buf, want) == 0) got = card_wait();
      else if (want > 0) got = -1;
    } else if (size < 0) {
      got = size;
    }
    if (mcClose(fd) == 0) card_wait();
    if (got == -5 && attempt == 0 && card_set_access(port, name)) continue;
    if (got < 0) return FILE_ERROR;
    if (got > 0) memcpy(buf, card_buf, got);
    return got;
  }
  return FILE_ERROR;
}

/* Sempre grava um arquivo novo: o antigo pode recusar escrita (veja
   card_set_access). Os dados ficam a salvo: o .TMP do jogo e gravado e conferido
   antes de RNRR.OPT ser trocado. */
static bool card_write(int port, const char *name, const uint8_t *buf, int size) {
  int removed = card_delete(port, name);
  if (removed == -5 && card_set_access(port, name)) removed = card_delete(port, name);
  if (removed != 0 && removed != -4) return false;  /* -4: nao existia */
  for (int attempt = 0; ; ++attempt) {
    if (mcOpen(port, 0, name, CARD_O_RDWR | CARD_O_CREAT) != 0) return false;
    int fd = card_wait();
    if (fd == -5 && attempt == 0 && card_set_access(port, name)) continue;
    if (fd < 0) return false;
    /* Em pedacos do tamanho de card_buf: o icone e maior que um buffer. */
    int put = 0, closed = -1;
    bool denied = false;
    while (put < size) {
      int piece = size - put < (int)sizeof(card_buf) ? size - put : (int)sizeof(card_buf);
      memcpy(card_buf, buf + put, piece);
      int wrote = -1;
      if (mcWrite(fd, card_buf, piece) == 0) wrote = card_wait();
      if (wrote != piece) {
        denied = wrote == -5 && put == 0 && attempt == 0;
        put = -1;
        break;
      }
      put += wrote;
    }
    if (mcClose(fd) == 0) closed = card_wait();
    if (denied) {
      if (card_set_access(port, name)) continue;
      return false;
    }
    return put == size && closed == 0;
  }
}
#endif

static int file_read(const char *path, uint8_t *buf, int cap) {
#ifdef _EE
  int port;
  const char *name;
  if (card_path(path, &port, &name)) return card_read(port, name, buf, cap);
#endif
  errno = 0;
  FILE *f = fopen(path, "rb");
  if (!f) return (errno == ENOENT || errno == 0) ? FILE_ABSENT : FILE_ERROR;
  int n = (int)fread(buf, 1, cap, f);
  bool failed = ferror(f) != 0;
  fclose(f);
  return failed ? FILE_ERROR : n;
}

static bool file_write(const char *path, const uint8_t *buf, int size) {
#ifdef _EE
  int port;
  const char *name;
  if (card_path(path, &port, &name)) return card_write(port, name, buf, size);
#endif
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  bool ok = fwrite(buf, 1, size, f) == (size_t)size;
  bool closed = fclose(f) == 0;
  return closed && ok;
}

static void file_remove(const char *path) {
#ifdef _EE
  int port;
  const char *name;
  if (card_path(path, &port, &name)) {
    card_delete(port, name);
    return;
  }
#endif
  remove(path);
}

/* Renomeia dir/from para dir/to (mesma pasta). */
static bool file_rename(const char *dir, const char *from, const char *to) {
  char a[KSNES_PATH], b[KSNES_PATH];
  if (!join_path(a, dir, from) || !join_path(b, dir, to)) return false;
#ifdef _EE
  int port;
  const char *name;
  if (card_path(a, &port, &name)) {
    if (mcRename(port, 0, name, to) != 0) return false;
    return card_wait() == 0;
  }
#endif
  return rename(a, b) == 0;
}

static void make_folder(const char *dir) {
  char folder[KSNES_PATH];
  snprintf(folder, sizeof(folder), "%s", dir);
  size_t n = strlen(folder);
  if (n && folder[n-1] == '/') folder[n-1] = '\0';
#ifdef _EE
  int port;
  const char *name;
  if (card_path(folder, &port, &name)) {
    if (mcMkDir(port, 0, name) == 0) card_wait();  /* -4 = ja existe */
    return;
  }
#endif
  mkdir(folder, 0777);
}

/* ------------------------------------------------------------ places --- */

static CardState card_state(int port) {
  if (!memory_card_ok) return CARD_NO_DRIVER;
#ifdef _EE
  int type = 0, free_clusters = 0, format = 0, result = -10;
  /* Duas vezes: a primeira chamada depois de trocar o cartao so avisa a troca. */
  for (int i = 0; i < 2; ++i) {
    if (mcGetInfo(port, 0, &type, &free_clusters, &format) != 0) return CARD_ABSENT;
    mcSync(0, NULL, &result);
  }
  if (result < -2 || type == MC_TYPE_NONE) return CARD_ABSENT;
  if (type != MC_TYPE_PS2) return CARD_WRONG_TYPE;
  if (result == -2) return CARD_UNFORMATTED;
  card_free_kb[port] = free_clusters;
  return CARD_READY;
#else
  (void)port;
  return CARD_READY;
#endif
}

static const char *store_dir(int store) {
  return store == STORE_FOLDER ? folder_dir : kCardDirs[store - STORE_MC0];
}

/* true quando o lugar pode ser usado. */
static bool store_ok(int store) {
  if (store == STORE_FOLDER) return folder_dir[0] != '\0';
  return card_state(store - STORE_MC0) == CARD_READY;
}

static const char *const kStoreNames[STORE_COUNT] = {"PENDRIVE", "MEMORY CARD 1", "MEMORY CARD 2"};

/* Ordem de busca e de gravacao: primeiro o lugar ativo. */
static int store_order(int order[STORE_COUNT]) {
  int count = 0;
  if (active_store >= 0) order[count++] = active_store;
  for (int store = 0; store < STORE_COUNT; ++store)
    if (store != active_store) order[count++] = store;
  return count;
}

typedef enum { COPY_ABSENT, COPY_UNREADABLE, COPY_CORRUPT, COPY_VALID } CopyState;

/* O que se achou ao procurar os ajustes, para a tela de partida. */
enum { MAX_BAD = STORE_COUNT * 2 };
static struct {
  int store;               /* lugar de onde veio, ou -1 */
  const char *file;        /* RNRR.OPT ou RNRR.TMP */
  int bad;                 /* arquivos que existem mas estao ilegiveis ou corrompidos */
  int bad_store[MAX_BAD];
  const char *bad_file[MAX_BAD];
  CopyState bad_state[MAX_BAD];
} load_info = {-1, NULL, 0, {0}, {0}, {0}};

static char notice[48];
static unsigned notice_serial;
static void set_notice(const char *text) {
  snprintf(notice, sizeof(notice), "%s", text);
  ++notice_serial;
}

const char *ksnes_save_location(void) {
  int store = active_store;
  if (store < 0) {  /* nenhum RNRR.OPT lido ainda: o primeiro lugar que aceita gravar */
    int order[STORE_COUNT], count = store_order(order);
    for (int i = 0; i < count && store < 0; ++i)
      if (store_ok(order[i])) store = order[i];
  }
  switch (store) {
  case STORE_FOLDER: return strncmp(folder_dir, "mass", 4) == 0 ? "pendrive (APPS/" JOGO_SNES_PASTA ")" : folder_dir;
  case STORE_MC0: return "Memory Card 1 (pasta " JOGO_SNES_PASTA_MC ")";
  case STORE_MC1: return "Memory Card 2 (pasta " JOGO_SNES_PASTA_MC ")";
  default: return "NENHUM - insira um Memory Card formatado";
  }
}

void ksnes_load_report(char *out, size_t size) {
  static const char *const kPlace[STORE_COUNT] = {"pendrive", "Memory Card 1", "Memory Card 2"};
  int used;
  if (load_info.store >= 0)
    used = snprintf(out, size, "Ajustes carregados de: %s, %s\n", kPlace[load_info.store], load_info.file);
  else if (load_info.bad)
    used = snprintf(out, size, "Ajustes: ARQUIVO ENCONTRADO, MAS NENHUMA COPIA PODE SER LIDA.\n"
                               "Valem os padroes e os arquivos sao preservados (.BAD).\n");
  else
    used = snprintf(out, size, "Ajustes: nenhum arquivo salvo (valem os padroes).\n");
  for (int i = 0; i < load_info.bad && used >= 0 && (size_t)used < size; ++i)
    used += snprintf(out + used, size - used, "  ATENCAO: %s %s %s\n", kPlace[load_info.bad_store[i]],
                     load_info.bad_file[i],
                     load_info.bad_state[i] == COPY_UNREADABLE ? "nao pode ser lido" : "corrompido");
}

void ksnes_storage_report(char *out, size_t size) {
  static const char *const kState[] = {"pronto", "sem cartao", "nao formatado",
                                       "cartao de PS1 (nao serve)", "driver nao carregou"};
  int used = snprintf(out, size, "Pendrive: %s\n",
                      folder_dir[0] ? "em uso" : "nao usado (jogo aberto pela ISO)");
  for (int port = 0; port < 2 && used >= 0 && (size_t)used < size; ++port)
    used += snprintf(out + used, size - used, "Memory Card %d: %s\n", port + 1,
                     kState[card_state(port)]);
}

const char *ksnes_notice(unsigned *serial) {
  if (serial) *serial = notice_serial;
  return notice;
}

/* icon.sys + icone 3D, para o navegador do PS2 mostrar "Rock n' Roll Racing"
   em vez de "dados corrompidos". Gravado depois dos ajustes, so se o cartao
   tiver espaco, e nunca bloqueia nem desfaz uma gravacao. */
static void write_card_icon(const char *dir, int port) {
#ifdef _EE
  char path[KSNES_PATH];
  uint8_t probe[sizeof(JOGO_SNES_ICONE_SYS) + 1];
  /* Regrava se faltar ou se for de uma versao anterior (desenho antigo). */
  if (join_path(path, dir, "icon.sys") &&
      (file_read(path, probe, sizeof(probe)) != (int)sizeof(JOGO_SNES_ICONE_SYS) ||
       memcmp(probe, JOGO_SNES_ICONE_SYS, sizeof(JOGO_SNES_ICONE_SYS)) != 0)) {
    char icon[KSNES_PATH];
    int iport;
    const char *name;
    int need_kb = (int)((sizeof(JOGO_SNES_ICONE) + 1023) / 1024 + 2);
    bool named = join_path(icon, dir, JOGO_SNES_ICONE_NOME);
    card_state(port);  /* atualiza o espaco livre */
    if (named && card_free_kb[port] >= need_kb + ICON_SPARE_KB) {
      /* Apaga o icone antigo antes: a gravacao nao trunca arquivos maiores. */
      if (card_path(icon, &iport, &name)) card_delete(iport, name);
      if (file_write(icon, JOGO_SNES_ICONE, sizeof(JOGO_SNES_ICONE)) &&
          file_write(path, JOGO_SNES_ICONE_SYS, sizeof(JOGO_SNES_ICONE_SYS))) {
        /* Versoes antigas usavam o icone do Mario com este nome. So apaga depois
           que o icon.sys novo ja aponta para o rnrrps2.icn (falha antes = fica o antigo). */
#ifdef JOGO_SNES_ICONE_ANTIGO
        char old[KSNES_PATH];
        int oport;
        const char *oname;
        if (join_path(old, dir, JOGO_SNES_ICONE_ANTIGO) && card_path(old, &oport, &oname))
          card_delete(oport, oname);
#endif
      }
    }
  }
#else
  (void)dir;
  (void)port;
#endif
}

/* ------------------------------------------------------- options --- */

/* RNRR.CFG: feito pelo Gravador no PC, ao lado do jogo (APPS/RNRR) ou dentro
   da ISO. So e lido. RNRR.OPT: a escolha feita no PS2 (tela AJUSTES, L2+R2+X
   ou L2+R2+CIRCULO), gravada no pendrive ou no Memory Card. Os dois sao
   texto, uma linha "chave=valor" cada; linhas com # e chaves desconhecidas
   sao ignoradas.

   O RNRR.OPT gravado pelo port termina com uma linha "crc=XXXXXXXX" (CRC32
   de todo o texto antes dela). Um arquivo sem essa linha (feito a mao ou
   pelo Gravador) vale sem conferencia; com a linha e CRC errado, e corrompido.
   Gravacao em etapas: RNRR.TMP (conferido) -> RNRR.OPT (conferido) -> apaga
   RNRR.TMP. Se a troca falhar no meio, o RNRR.TMP guarda o ajuste novo. */

static bool same_word(const char *a, const char *b) { return strcasecmp(a, b) == 0; }

static char *trim(char *s) {
  while (*s == ' ' || *s == '\t' || *s == '\r') ++s;
  size_t n = strlen(s);
  while (n && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\r')) s[--n] = '\0';
  return s;
}

void ksnes_options_clear(KsnesOptions *o) {
  o->tela = o->video = o->idioma = o->suave = o->compat = KSNES_OPT_ASK;
}

static void parse_options(char *text, KsnesOptions *o) {
  char *line = text;
  while (line && *line) {
    char *next = strchr(line, '\n');
    if (next) *next++ = '\0';
    char *eq = strchr(line, '=');
    if (eq && *trim(line) != '#') {
      *eq = '\0';
      const char *key = trim(line), *value = trim(eq + 1);
      if (same_word(key, "tela")) {
        if (same_word(value, "4:3")) o->tela = 0;
        else if (same_word(value, "16:9")) o->tela = 1;
        else if (same_word(value, "perguntar")) o->tela = KSNES_OPT_ASK;
      } else if (same_word(key, "video")) {
        if (same_word(value, "240p")) o->video = KSNES_VIDEO_240P;
        else if (same_word(value, "480p")) o->video = KSNES_VIDEO_480P;
        else if (same_word(value, "480i")) o->video = KSNES_VIDEO_480I;   /* v4m: o main.c troca por 240p, sem confirmar */
        else if (same_word(value, "perguntar")) o->video = KSNES_OPT_ASK;
      } else if (same_word(key, "idioma")) {
        if (same_word(value, "pt") || same_word(value, "portugues")) o->idioma = 0;
        else if (same_word(value, "en") || same_word(value, "ingles")) o->idioma = 1;
      } else if (same_word(key, "saida")) {
        if (same_word(value, "1280")) o->compat = 0;
        else if (same_word(value, "512")) o->compat = 1;
      }
    }
    line = next;
  }
}

/* Confere a linha "crc=" (8 digitos hexa) no fim do texto. exige: o RNRR.OPT e o
   RNRR.TMP sempre tem a linha (sem ela o arquivo foi cortado no meio da gravacao);
   o RNRR.CFG do Gravador nao tem. */
static bool text_crc_ok(const char *text, int n, bool exige) {
  int end = n;
  while (end && (text[end-1] == '\n' || text[end-1] == '\r')) --end;
  int start = end;
  while (start > 0 && text[start-1] != '\n') --start;
  if (strncmp(text + start, "crc", (size_t)(end - start < 3 ? end - start : 3)) != 0 || end == start)
    return !exige;              /* a ultima linha nao e (nem o comeco de) uma linha crc= */
  if (end - start != 12 || strncmp(text + start, "crc=", 4) != 0) return false;
  uint32_t value = 0;
  for (int i = start + 4; i < end; ++i) {
    char c = text[i];
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
          : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return false;
    value = value << 4 | (uint32_t)d;
  }
  return value == (uint32_t)crc32(0, (const Bytef *)text, (uInt)start);
}

/* Le e classifica um arquivo de ajustes; text sai terminado em zero. */
static CopyState read_text_file(const char *path, char *text, int cap, bool exige_crc) {
  int n = file_read(path, (uint8_t *)text, cap - 1);
  if (n == FILE_ABSENT) return COPY_ABSENT;
  if (n < 0) return COPY_UNREADABLE;
  text[n] = '\0';
  if (n == 0 || !text_crc_ok(text, n, exige_crc)) return COPY_CORRUPT;
  return COPY_VALID;
}

/* So para o RNRR.CFG (sem linha crc=). */
static bool read_options(const char *path, KsnesOptions *o) {
  char text[512];
  if (read_text_file(path, text, sizeof(text), false) != COPY_VALID) return false;
  parse_options(text, o);
  return true;
}

void ksnes_read_config(KsnesOptions *o) {
  char path[KSNES_PATH];
  ksnes_options_clear(o);
  if (rom_on_disc) {
    if (!read_options("cdrom0:/" JOGO_SNES_ARQ ".CFG", o)) read_options("cdrom0:/" JOGO_SNES_ARQ ".CFG;1", o);
  }
  else if (folder_dir[0] && join_path(path, folder_dir, JOGO_SNES_ARQ ".CFG")) read_options(path, o);
}

static void note_bad(int store, const char *file, CopyState state) {
  if (load_info.bad >= MAX_BAD) return;
  int i = load_info.bad++;
  load_info.bad_store[i] = store, load_info.bad_file[i] = file, load_info.bad_state[i] = state;
}

bool ksnes_read_saved_options(KsnesOptions *o) {
  static const char *const kFiles[2] = {JOGO_SNES_ARQ ".OPT", JOGO_SNES_ARQ ".TMP"};
  int order[STORE_COUNT], count = store_order(order);
  load_info.store = -1, load_info.file = NULL, load_info.bad = 0;
  for (int i = 0; i < count; ++i) {
    int store = order[i];
    if (!store_ok(store)) continue;
    for (int f = 0; f < 2; ++f) {
      char path[KSNES_PATH], text[512];
      if (!join_path(path, store_dir(store), kFiles[f])) continue;
      CopyState state = read_text_file(path, text, sizeof(text), true);
      if (state == COPY_ABSENT) continue;
      if (state != COPY_VALID) { note_bad(store, kFiles[f], state); continue; }
      parse_options(text, o);
      load_info.store = store, load_info.file = kFiles[f];
      active_store = store;
      char msg[48];
      snprintf(msg, sizeof(msg), "AJUSTES CARREGADOS: %s", kStoreNames[store]);
      set_notice(msg);
      return true;
    }
  }
  return false;
}

/* Texto do RNRR.OPT: so os campos com valor, mais a linha do CRC. */
static int options_text(const KsnesOptions *o, char *text, size_t size) {
  static const char *const videos[] = {"240p", "480p"};   /* v4m: sem 480i e sem suavizacao */
  int n = 0;
  if (o->tela >= 0) n += snprintf(text + n, size - n, "tela=%s\n", o->tela ? "16:9" : "4:3");
  if (o->video >= 0 && o->video <= 1) n += snprintf(text + n, size - n, "video=%s\n", videos[o->video]);
  if (o->idioma >= 0) n += snprintf(text + n, size - n, "idioma=%s\n", o->idioma ? "en" : "pt");
  /* saida=1280 tambem: senao um saida=512 do RNRR.CFG voltaria por cima. */
  if (o->compat >= 0) n += snprintf(text + n, size - n, "saida=%s\n", o->compat == 1 ? "512" : "1280");
  n += snprintf(text + n, size - n, "crc=%08lx\n", (unsigned long)crc32(0, (const Bytef *)text, (uInt)n));
  return n;
}

/* Grava e le de volta, conferindo o conteudo. */
static bool write_checked(const char *path, const uint8_t *data, int n) {
  uint8_t back[256];
  if (n <= 0 || n >= (int)sizeof(back) || !file_write(path, data, n)) return false;
  return file_read(path, back, sizeof(back)) == n && memcmp(back, data, n) == 0;
}

/* Um arquivo que existe mas esta ilegivel ou corrompido vira
   KSNES_<O|T><1-9>.BAD em vez de ser sobrescrito. */
static bool preserve_bad(const char *dir, const char *file, char letter) {
  for (int i = 1; i <= 9; ++i) {
    char name[16], path[KSNES_PATH];
    snprintf(name, sizeof(name), JOGO_SNES_ARQ "_%c%d.BAD", letter, i);
    uint8_t probe[1];
    if (!join_path(path, dir, name) || file_read(path, probe, sizeof(probe)) != FILE_ABSENT) continue;
    return file_rename(dir, file, name);
  }
  return false;
}

static bool write_options_to(int store, const KsnesOptions *o) {
  char opt[KSNES_PATH], tmp[KSNES_PATH], text[192], scratch[512];
  const char *dir = store_dir(store);
  if (!join_path(opt, dir, JOGO_SNES_ARQ ".OPT") || !join_path(tmp, dir, JOGO_SNES_ARQ ".TMP")) return false;
  if (store != STORE_FOLDER) make_folder(dir);
  int n = options_text(o, text, sizeof(text));
  CopyState opt_state = read_text_file(opt, scratch, sizeof(scratch), true);
  if ((opt_state == COPY_UNREADABLE || opt_state == COPY_CORRUPT) && !preserve_bad(dir, JOGO_SNES_ARQ ".OPT", 'O'))
    return false;
  CopyState tmp_state = read_text_file(tmp, scratch, sizeof(scratch), true);
  if (opt_state != COPY_VALID && tmp_state == COPY_VALID) {
    /* O RNRR.TMP e a unica copia boa (gravacao anterior interrompida): grava o
       RNRR.OPT primeiro e so depois mexe no TMP, para nunca ficar sem nenhuma. */
    if (!write_checked(opt, (const uint8_t *)text, n)) return false;
  } else {
    /* O RNRR.TMP e so rascunho: um TMP quebrado (gravacao que falhou) e
       sobrescrito, nao vira .BAD. */
    if (!write_checked(tmp, (const uint8_t *)text, n)) return false;
    if (!write_checked(opt, (const uint8_t *)text, n)) return false;
  }
  file_remove(tmp);  /* Se nao apagar, guarda o mesmo conteudo de RNRR.OPT (ou um mais velho
                        que o RNRR.OPT bom, que e lido primeiro). */
  if (store != STORE_FOLDER) write_card_icon(dir, store - STORE_MC0);
  return true;
}

static KsnesOptions pending_options;
static bool options_pending;

/* Tenta gravar pending_options no primeiro lugar que aceitar. */
static bool write_pending(void) {
  int order[STORE_COUNT], count = store_order(order);
  for (int i = 0; i < count; ++i) {
    int store = order[i];
    if (!store_ok(store) || !write_options_to(store, &pending_options)) continue;
    active_store = store;
    options_pending = false;
    char msg[48];
    snprintf(msg, sizeof(msg), "AJUSTES SALVOS: %s", kStoreNames[store]);
    set_notice(msg);
    return true;
  }
  return false;
}

bool ksnes_save_options(const KsnesOptions *o) {
  pending_options = *o;
  options_pending = true;
  return write_pending();
}

void ksnes_options_changed(const KsnesOptions *o) {
  pending_options = *o;
  options_pending = true;
}

bool ksnes_options_flush(void) {
  if (options_pending) write_pending();
  return !options_pending;
}

/* ------------------------------------------------------ texto (v4m) --- */

/* v4m (trapacas, como o smw_read_text do Mario): le um arquivo de texto do primeiro lugar que o
   tiver, na ordem do save (pendrive, Memory Card 1 e 2), e, com disc_too, do CD da ISO. Devolve os
   bytes lidos (ate cap) ou -1; lugar recebe de onde veio. */
int ksnes_read_text(const char *name, char *buf, int cap, bool disc_too, char *lugar, size_t lugar_n) {
  static const char *const kPlace[STORE_COUNT] = {"pendrive (APPS/" JOGO_SNES_PASTA ")", "Memory Card 1", "Memory Card 2"};
  int order[STORE_COUNT], count = store_order(order);
  int n = -1;
  for (int i = 0; i < count && n < 0; ++i) {
    char path[KSNES_PATH];
    if (!store_ok(order[i]) || !join_path(path, store_dir(order[i]), name)) continue;
    /* revisao: o Memory Card le no maximo um card_buf (4 KB) de uma vez; mais que isso o
       card_read recusa. Um arquivo maior sai cortado na ultima linha inteira. */
    const int pede = order[i] != STORE_FOLDER && cap > (int)sizeof(card_buf) ? (int)sizeof(card_buf) : cap;
    n = file_read(path, (uint8_t *)buf, pede);
    if (n == pede && pede < cap) {
      while (n > 0 && buf[n - 1] != '\n') --n;
    }
    if (n >= 0 && lugar) snprintf(lugar, lugar_n, "%s", kPlace[order[i]]);
  }
  if (n < 0 && disc_too && rom_on_disc) {
    char path[KSNES_PATH];
    snprintf(path, sizeof(path), "cdrom0:/%s", name);
    n = file_read(path, (uint8_t *)buf, cap);
    if (n < 0) {
      snprintf(path, sizeof(path), "cdrom0:/%s;1", name);
      n = file_read(path, (uint8_t *)buf, cap);
    }
    if (n >= 0 && lugar) snprintf(lugar, lugar_n, "CD (ISO)");
  }
  return n;
}

/* Grava no primeiro lugar que der (o do save primeiro). */
bool ksnes_write_text(const char *name, const char *text, int n) {
  int order[STORE_COUNT], count = store_order(order);
  bool ok = false;
  for (int i = 0; i < count && !ok; ++i) {
    char path[KSNES_PATH];
    int store = order[i];
    if (!store_ok(store) || !join_path(path, store_dir(store), name)) continue;
    if (store != STORE_FOLDER) make_folder(store_dir(store));
    ok = file_write(path, (const uint8_t *)text, n);
    if (ok && store != STORE_FOLDER) write_card_icon(store_dir(store), store - STORE_MC0);
  }
  return ok;
}
