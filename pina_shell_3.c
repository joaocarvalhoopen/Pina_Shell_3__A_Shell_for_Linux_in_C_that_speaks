// Pina_Shell_3 - A Shell for Linux that speaks
//
// A Shell for Linux that speaks using the espeak-ng tts - Text To Speach.
//
// This shell, maybe can be used by Visually Impaired persons.
// (Currenctly its in a very experimental stage)
//
// The speach speed rate can be channged in a global variable at the beginning of the code,
// from very slow to very fast.
//
//
// Keybindings (chosen to avoid tmux prefix conflicts)
//
// These are all function keys (tmux rarely binds them without prefix):
//
// F1  : Help (also speaks the bindings)
// F2  : Cycle echo mode: OFF → CHAR → WORD
// F3  : STOP speech immediately (kills current espeak + clears queue)
// F4  : Toggle “speak new output lines” (OFF by default)
// F5  : Speak current line (NORMAL + REVIEW)
// F6  : Toggle REVIEW mode (scrollback navigator)
// F7  : Start/clear selection (in REVIEW mode)
// F8  : Copy selection to system clipboard (REVIEW mode)
// F9  : Paste from system clipboard into shell (NORMAL mode)
// F10 : HISTORY browser (read ~/.bash_history, speak & insert)
//
// In REVIEW mode extra keys:
//   / : Search (type query, Enter = find next, Esc = cancel)
//   n : Search next
//   N : Search previous
//   S : Toggle search scope (command output / whole buffer)
//   [ : Jump to previous command output start (speaks command)
//   ] : Jump to next command output start (speaks command)
//   a : Select ALL review buffer
//   A : Select current command output block
//
// In HISTORY mode extra keys:
//   /     : Filter by substring
//   ESC   : To remove the filter
//   Enter : To select
//
//
// Arrows : move cursor and speak line (or char, if echo=CHAR)
// PgUp/PgDn : page scroll
// Home/End : start/end of line
// Ctrl-Home / Ctrl-End : top/bottom of buffer
// Enter : speak current line again
//
// To compile this shell you need to to install the following packages:
//
// ARCH or Omarchy:
//
//      sudo pacman -S --needed base-devel pkgconf ncurses libvterm
//
//      sudo pacman -S --needed espeak-ng   # or: espeak
//      sudo pacman -S --needed wl-clipboard  # Wayland clipboard helpers (wl-copy/wl-paste)
//      # or if you’re on X11:
//      sudo pacman -S --needed xclip
//
// (Not tested)
// Ubuntu:
//
//      sudo apt update
//      sudo apt install -y build-essential pkg-config libncurses-dev libvterm-dev
//
//      sudo apt install -y espeak-ng   # or: espeak
//      sudo apt install -y wl-clipboard
//      # or if you’re on X11:
//      sudo apt install -y xclip
//
// (Not tested)
// Raspberry Pi:
//
//      sudo apt update
//      sudo apt install -y build-essential pkg-config libncurses-dev libvterm-dev
//      sudo apt install -y espeak-ng wl-clipboard   # (or espeak / xclip depending on your setup)
//
//
// How to Compile
//
//
// make clean
// make
// ./pina_shell_3.exe
//
//
// License: Mit Open Source License
//
// Have fun,
// Best regards,
//




// #define _XOPEN_SOURCE 600

#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <locale.h>

#include <limits.h>   /* PATH_MAX */

// #include <ncursesw/ncurses.h>

#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include <ncurses.h>


#include <pthread.h>
#include <pty.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <vterm.h>

/* ----------------------------- Tuning ----------------------------- */
/* Default espeak rate (-s). Change this and recompile if you want.   */
// static int g_default_speech_rate = 175;

static int g_default_speech_rate = 275;

#define SUB_PROMPT "$ "
// #define SUB_PROMPT "❯ "

/* ----------------------------- CP name map ----------------------------- */

typedef struct { uint32_t cp; const char *name; } CpName;

/* Your mapping (kept intact) */
static const CpName CP_NAMES[] = {
  { '|', "pipe" }, { '\\', "backslash" }, { '!', "exclamation mark" },
  { '"', "double quote" }, { '@', "at sign" }, { '#', "hash" },
  { '$', "dollar sign" }, { '%', "percent" }, { '&', "ampersand" },
  { '/', "slash" }, { '(', "left parenthesis" }, { ')', "right parenthesis" },
  { '[', "left bracket" }, { ']', "right bracket" },
  { '{', "left brace" }, { '}', "right brace" },
  { '=', "equals" }, { '?', "question mark" }, { '\'', "apostrophe" },
  { '+', "plus" }, { '*', "asterisk" },
  { '`', "grave accent" }, { '~', "tilde" }, { '^', "caret" },
  { '-', "hyphen" }, { '_', "underscore" },
  { '.', "dot" }, { ':', "colon" }, { ',', "comma" }, { ';', "semicolon" },
  { '<', "less than" }, { '>', "greater than" }, { ' ', "space" }, { '\t', "tab" },

  { 0x00A3, "pound sign" }, { 0x00A7, "section sign" },
  { 0x00BB, "right guillemet" }, { 0x00AB, "left guillemet" },
  { 0x00B4, "acute accent" }, { 0x00BA, "masculine ordinal" }, { 0x00AA, "feminine ordinal" },

  { 0x00E7, "c cedilla" }, { 0x00E3, "a tilde" }, { 0x00F5, "o tilde" },
  { 0x00E2, "a circumflex" }, { 0x00EA, "e circumflex" }, { 0x00EE, "i circumflex" },
  { 0x00F4, "o circumflex" }, { 0x00E1, "a acute" }, { 0x00E0, "a grave" },
  { 0x00E8, "e grave" }, { 0x00E9, "e acute" }, { 0x00EC, "i grave" },
  { 0x00ED, "i acute" }, { 0x00F2, "o grave" }, { 0x00F3, "o acute" },
  { 0x00F9, "u grave" }, { 0x00FA, "u acute" }, { 0x00DA, "capital u acute" },

  { 0x2026, "ellipsis" },
  { 0, NULL }
};


static int cp_to_utf8(uint32_t cp, char out[8]) {
  if (cp <= 0x7F) { out[0] = (char)cp; out[1] = 0; return 1; }
  if (cp <= 0x7FF) {
    out[0] = (char)(0xC0 | (cp >> 6));
    out[1] = (char)(0x80 | (cp & 0x3F));
    out[2] = 0; return 2;
  }
  if (cp <= 0xFFFF) {
    /* skip UTF-16 surrogate range */
    if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
    out[0] = (char)(0xE0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F));
    out[3] = 0; return 3;
  }
  if (cp <= 0x10FFFF) {
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    out[4] = 0; return 4;
  }
  cp = 0xFFFD;
  out[0] = (char)0xEF; out[1] = (char)0xBF; out[2] = (char)0xBD; out[3] = 0;
  return 3;
}


/* -------------------------- UTF-8 helpers ---------------------------- */

static size_t utf8_decode_one(const char *s, size_t len, size_t *i, uint32_t *cp) {
  if (*i >= len) return 0;
  unsigned char c = (unsigned char)s[*i];

  if (c < 0x80) { *cp = c; (*i)++; return 1; }

  if ((c & 0xE0) == 0xC0 && *i + 1 < len) {
    unsigned char c1 = (unsigned char)s[*i + 1];
    if ((c1 & 0xC0) != 0x80) { (*i)++; *cp = 0xFFFD; return 1; }
    uint32_t v = ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(c1 & 0x3F);
    (*i) += 2;
    *cp = (v < 0x80) ? 0xFFFD : v;
    return 2;
  }

  if ((c & 0xF0) == 0xE0 && *i + 2 < len) {
    unsigned char c1 = (unsigned char)s[*i + 1];
    unsigned char c2 = (unsigned char)s[*i + 2];
    if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) { (*i)++; *cp = 0xFFFD; return 1; }
    uint32_t v = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(c1 & 0x3F) << 6) | (uint32_t)(c2 & 0x3F);
    (*i) += 3;
    if (v < 0x800 || (v >= 0xD800 && v <= 0xDFFF)) v = 0xFFFD;
    *cp = v;
    return 3;
  }

  if ((c & 0xF8) == 0xF0 && *i + 3 < len) {
    unsigned char c1 = (unsigned char)s[*i + 1];
    unsigned char c2 = (unsigned char)s[*i + 2];
    unsigned char c3 = (unsigned char)s[*i + 3];
    if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80) { (*i)++; *cp = 0xFFFD; return 1; }
    uint32_t v = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(c1 & 0x3F) << 12) |
                 ((uint32_t)(c2 & 0x3F) << 6) | (uint32_t)(c3 & 0x3F);
    (*i) += 4;
    if (v < 0x10000 || v > 0x10FFFF) v = 0xFFFD;
    *cp = v;
    return 4;
  }

  (*i)++;
  *cp = 0xFFFD;
  return 1;
}

static int cellw(uint32_t cp) {
  int w = wcwidth((wchar_t)cp);
  if (w < 1) w = 1;
  if (w > 2) w = 1;
  return w;
}

static int utf8_cols_limit(const char *s, int max_cols) {
  if (!s) return 0;
  size_t i = 0, n = strlen(s);
  int col = 0;
  while (i < n && col < max_cols) {
    uint32_t cp = 0;
    (void)utf8_decode_one(s, n, &i, &cp);
    col += cellw(cp);
  }
  return col;
}

/*

static int utf8_cols(const char *s) {
  return utf8_cols_limit(s, 1000000);
}

*/

/* Get codepoint at terminal column (0-based). Returns false if beyond line. */
static bool utf8_cp_at_col(const char *s, int target_col, uint32_t *out_cp) {
  if (!s || target_col < 0) return false;
  size_t i = 0, n = strlen(s);
  int col = 0;
  while (i < n) {
    uint32_t cp = 0;
    (void)utf8_decode_one(s, n, &i, &cp);
    int w = cellw(cp);
    if (target_col >= col && target_col < col + w) {
      *out_cp = (cp == 0 ? (uint32_t)' ' : cp);
      return true;
    }
    col += w;
  }
  return false;
}

/* Simple growable string */
typedef struct { char *buf; size_t len, cap; } Str;

static void str_init(Str *s) { memset(s, 0, sizeof(*s)); }
static void str_free(Str *s) { free(s->buf); s->buf = NULL; s->len = s->cap = 0; }

static void str_ensure(Str *s, size_t add) {
  if (s->len + add + 1 <= s->cap) return;
  size_t nc = s->cap ? s->cap * 2 : 256;
  while (nc < s->len + add + 1) nc *= 2;
  char *nb = (char *)realloc(s->buf, nc);
  if (!nb) return;
  s->buf = nb; s->cap = nc;
}

static void str_add_n(Str *s, const char *p, size_t n) {
  if (!p || n == 0) return;
  str_ensure(s, n);
  if (!s->buf) return;
  memcpy(s->buf + s->len, p, n);
  s->len += n;
  s->buf[s->len] = 0;
}

static void str_add_cstr(Str *s, const char *p) {
  if (!p) return;
  str_add_n(s, p, strlen(p));
}

static void str_add_cp(Str *s, uint32_t cp) {
  char tmp[8] = {0};
  int n = cp_to_utf8(cp, tmp);
  if (n > 0) str_add_n(s, tmp, (size_t)n);
}


static const char *lookup_cp_name(uint32_t cp) {
  for (size_t i = 0; CP_NAMES[i].name; i++) {
    if (CP_NAMES[i].cp == cp) return CP_NAMES[i].name;
  }
  return NULL;
}

static void uhex(uint32_t cp, char *out, size_t outsz) {
  snprintf(out, outsz, "U plus %X", cp);
}

static void char_name(uint32_t cp, char *out, size_t outsz) {
  const char *m = lookup_cp_name(cp);
  if (m) { snprintf(out, outsz, "%s", m); return; }

  if (cp == 0x7F) { snprintf(out, outsz, "backspace"); return; }
  if (cp == '\n' || cp == '\r') { snprintf(out, outsz, "enter"); return; }

  if (cp < 128) {
    unsigned char c = (unsigned char)cp;
    if (c >= 'A' && c <= 'Z') { snprintf(out, outsz, "capital %c", c); return; }
    if (c >= 'a' && c <= 'z') { snprintf(out, outsz, "%c", c); return; }
    if (c >= '0' && c <= '9') { snprintf(out, outsz, "digit %c", c); return; }
    if (isprint(c)) { snprintf(out, outsz, "%c", c); return; }
  }

  uhex(cp, out, outsz);
}




/* ----------------------------- Clipboard ------------------------------ */

static bool have_cmd(const char *cmd) {
  char buf[512];
  snprintf(buf, sizeof(buf), "command -v %s >/dev/null 2>&1", cmd);
  return system(buf) == 0;
}

static bool clipboard_set(const char *utf8) {
  const bool wayland = getenv("WAYLAND_DISPLAY") != NULL;
  const char *cmd = NULL;

  if (wayland && have_cmd("wl-copy")) cmd = "wl-copy";
  else if (have_cmd("xclip")) cmd = "xclip -selection clipboard";
  else return false;

  FILE *p = popen(cmd, "w");
  if (!p) return false;
  fwrite(utf8, 1, strlen(utf8), p);
  int rc = pclose(p);
  return rc == 0;
}

static char *clipboard_get(void) {
  const bool wayland = getenv("WAYLAND_DISPLAY") != NULL;
  const char *cmd = NULL;

  if (wayland && have_cmd("wl-paste")) cmd = "wl-paste -n";
  else if (have_cmd("xclip")) cmd = "xclip -selection clipboard -o";
  else return NULL;

  FILE *p = popen(cmd, "r");
  if (!p) return NULL;

  size_t cap = 4096, len = 0;
  char *buf = (char *)malloc(cap);
  if (!buf) { pclose(p); return NULL; }

  int ch;
  while ((ch = fgetc(p)) != EOF) {
    if (len + 2 > cap) {
      cap *= 2;
      char *nb = (char *)realloc(buf, cap);
      if (!nb) { free(buf); pclose(p); return NULL; }
      buf = nb;
    }
    buf[len++] = (char)ch;
  }
  buf[len] = 0;
  pclose(p);
  return buf;
}

/* ------------------------------ Speaker ------------------------------ */

typedef struct SpeakItem {
  char *text;
  struct SpeakItem *next;
} SpeakItem;

typedef struct {
  pthread_t th;
  pthread_mutex_t mtx;
  pthread_cond_t cv;

  SpeakItem *head, *tail;
  bool running;

  pid_t current_pid;
  char tts_cmd[64];
  char voice[64];
  int rate;
} Speaker;

static void speaker_kill_current(Speaker *sp) {
  if (sp->current_pid > 0) {
    kill(sp->current_pid, SIGKILL);
    sp->current_pid = -1;
  }
}

static pid_t spawn_tts(Speaker *sp, const char *text) {
  int inpipe[2];
  if (pipe(inpipe) != 0) return -1;

  pid_t pid = fork();
  if (pid == 0) {
    dup2(inpipe[0], STDIN_FILENO);
    close(inpipe[0]);
    close(inpipe[1]);

    char ratebuf[16];
    snprintf(ratebuf, sizeof(ratebuf), "%d", sp->rate);

    execlp(sp->tts_cmd, sp->tts_cmd,
           "--stdin",
           "-s", ratebuf,
           "-v", sp->voice,
           (char *)NULL);
    _exit(127);
  }

  close(inpipe[0]);
  if (pid > 0) {
    (void)write(inpipe[1], text, strlen(text));
    (void)write(inpipe[1], "\n", 1);
  }
  close(inpipe[1]);
  return pid;
}

static void *speaker_thread(void *arg) {
  Speaker *sp = (Speaker *)arg;

  while (1) {
    pthread_mutex_lock(&sp->mtx);
    while (sp->running && sp->head == NULL) {
      pthread_cond_wait(&sp->cv, &sp->mtx);
    }
    if (!sp->running) {
      pthread_mutex_unlock(&sp->mtx);
      break;
    }

    SpeakItem *it = sp->head;
    sp->head = it->next;
    if (!sp->head) sp->tail = NULL;
    pthread_mutex_unlock(&sp->mtx);

    pid_t pid = spawn_tts(sp, it->text);
    pthread_mutex_lock(&sp->mtx);
    sp->current_pid = pid;
    pthread_mutex_unlock(&sp->mtx);

    if (pid > 0) (void)waitpid(pid, NULL, 0);

    pthread_mutex_lock(&sp->mtx);
    if (sp->current_pid == pid) sp->current_pid = -1;
    pthread_mutex_unlock(&sp->mtx);

    free(it->text);
    free(it);
  }
  return NULL;
}

static void speaker_init(Speaker *sp) {
  memset(sp, 0, sizeof(*sp));
  pthread_mutex_init(&sp->mtx, NULL);
  pthread_cond_init(&sp->cv, NULL);
  sp->running = true;
  sp->current_pid = -1;

  /* Pick espeak-ng if present, else espeak */
  if (access("/usr/bin/espeak-ng", X_OK) == 0 || have_cmd("espeak-ng")) {
    snprintf(sp->tts_cmd, sizeof(sp->tts_cmd), "espeak-ng");
  } else {
    snprintf(sp->tts_cmd, sizeof(sp->tts_cmd), "espeak");
  }

  const char *v = getenv("PINA_SHELL_3_VOICE");
  snprintf(sp->voice, sizeof(sp->voice), "%s", v ? v : "en");

  const char *r = getenv("PINA_SHELL_3_RATE");
  sp->rate = r ? atoi(r) : g_default_speech_rate;
  if (sp->rate < 80) sp->rate = 80;
  if (sp->rate > 450) sp->rate = 450;

  pthread_create(&sp->th, NULL, speaker_thread, sp);
}

static void speaker_shutdown(Speaker *sp) {
  pthread_mutex_lock(&sp->mtx);
  sp->running = false;
  speaker_kill_current(sp);

  /* clear queue */
  SpeakItem *it = sp->head;
  while (it) {
    SpeakItem *nx = it->next;
    free(it->text);
    free(it);
    it = nx;
  }
  sp->head = sp->tail = NULL;

  pthread_cond_broadcast(&sp->cv);
  pthread_mutex_unlock(&sp->mtx);

  pthread_join(sp->th, NULL);
  pthread_mutex_destroy(&sp->mtx);
  pthread_cond_destroy(&sp->cv);
}

static void speak(Speaker *sp, const char *fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);

  SpeakItem *it = (SpeakItem *)calloc(1, sizeof(*it));
  if (!it) return;
  it->text = strdup(buf);
  if (!it->text) { free(it); return; }

  pthread_mutex_lock(&sp->mtx);
  if (sp->tail) sp->tail->next = it;
  else sp->head = it;
  sp->tail = it;
  pthread_cond_signal(&sp->cv);
  pthread_mutex_unlock(&sp->mtx);
}

static void speak_stop_now(Speaker *sp) {
  pthread_mutex_lock(&sp->mtx);
  speaker_kill_current(sp);

  SpeakItem *it = sp->head;
  while (it) {
    SpeakItem *nx = it->next;
    free(it->text);
    free(it);
    it = nx;
  }
  sp->head = sp->tail = NULL;
  pthread_mutex_unlock(&sp->mtx);
}

static void speak_line_punct_expanded(Speaker *sp, const char *line) {
  Str out; str_init(&out);

  size_t i = 0, n = strlen(line);
  while (i < n) {
    uint32_t cp = 0;
    (void)utf8_decode_one(line, n, &i, &cp);
    if (cp == 0) cp = ' ';

    const char *nm = lookup_cp_name(cp);

    if (cp == '\t') {
      str_add_cstr(&out, " tab ");
    } else if (nm) {
      str_add_cstr(&out, " ");
      str_add_cstr(&out, nm);
      str_add_cstr(&out, " ");
    } else if (cp < 128 && ispunct((unsigned char)cp)) {
      char tmp[128];
      char_name(cp, tmp, sizeof(tmp));
      str_add_cstr(&out, " ");
      str_add_cstr(&out, tmp);
      str_add_cstr(&out, " ");
    } else {
      str_add_cp(&out, cp);
    }
  }

  speak(sp, "%s", out.buf ? out.buf : "");
  str_free(&out);
}






/* --------------------------- Scrollback ------------------------------ */

typedef struct {
  char **lines;
  size_t len, cap;
} Scrollback;

static void sb_init(Scrollback *sb) { memset(sb, 0, sizeof(*sb)); }

static void sb_push(Scrollback *sb, const char *s) {
  if (sb->len + 1 > sb->cap) {
    size_t ncap = sb->cap ? sb->cap * 2 : 1024;
    char **nl = (char **)realloc(sb->lines, ncap * sizeof(char *));
    if (!nl) return;
    sb->lines = nl;
    sb->cap = ncap;
  }
  sb->lines[sb->len++] = strdup(s ? s : "");
}

static void sb_free(Scrollback *sb) {
  for (size_t i = 0; i < sb->len; i++) free(sb->lines[i]);
  free(sb->lines);
  sb->lines = NULL; sb->len = sb->cap = 0;
}

/* ------------------------------ App ---------------------------------- */

typedef enum { ECHO_OFF=0, ECHO_CHAR=1, ECHO_WORD=2 } EchoMode;
typedef enum { MODE_NORMAL=0, MODE_REVIEW=1, MODE_HELP=2, MODE_HISTORY=3 } UiMode;

typedef struct {
  Speaker sp;

  int pty_fd;
  pid_t child;

  VTerm *vt;
  VTermScreen *vts;
  VTermPos cursor;
  bool dirty;

  int rows, cols;

  Scrollback sb;

  UiMode mode;
  EchoMode echo_mode;
  bool speak_new_output;

  /* REVIEW cursor (global lines = scrollback + visible screen) */
  long view_top;      /* first visible global line */
  long review_line;   /* cursor global line */
  int  review_col;

  bool selecting;
  long sel_line_a, sel_line_b;
  int  sel_col_a, sel_col_b;

  /* HISTORY */
  char **hist;
  size_t hist_len;
  long hist_idx;
  char hist_filter[256];
  bool hist_filter_on;

  /* After cursor moves, speak char under cursor (for arrow keys in CHAR mode) */
  bool pending_speak_cursor;

  /* Output speech (F4) helpers */
  int suppress_out_speech;     /* >0 means “cursor moves are from user edits” */
  int last_spoken_row;         /* last terminal row we spoke from output */

  /* REVIEW search */
  bool search_entry;
  char search_q[256];
  size_t search_len;
  bool search_scope_all;       /* false = current command output, true = whole buffer */

  /* Command markers in scrollback (prompt lines) */
  long *cmd_marks;
  size_t cmd_marks_len, cmd_marks_cap;

  char rcfile_path[PATH_MAX];
} App;


#define PROMPT_PREFIX "[pina_shell_3]$"

/* ------------------------- libvterm callbacks ------------------------- */

static void screen_row_text(App *a, int row, char *out, size_t outsz);

static void global_line_text(App *a, long gline, char *out, size_t outsz);


static void review_clamp_cursor(App *a) {
  char line[4096];
  global_line_text(a, a->review_line, line, sizeof(line));

  int cols = utf8_cols_limit(line, a->cols);
  if (cols <= 0) {
    a->review_col = 0;
    return;
  }
  if (a->review_col < 0) a->review_col = 0;
  if (a->review_col >= cols) a->review_col = cols - 1;
}


static int term_rows(const App *a);


/* Find the column immediately AFTER PROMPT_PREFIX in a given vterm row.
   Returns -1 if not found on that row. Works in terminal columns (cells),
   so Unicode byte-length never matters. */
static int prompt_end_col_in_row(App *a, int row) {
  const char *pfx = PROMPT_PREFIX;              /* ASCII marker */
  int plen = (int)strlen(pfx);
  if (plen <= 0) return -1;
  if (row < 0 || row >= term_rows(a)) return -1;

  for (int c = 0; c <= a->cols - plen; c++) {
    bool ok = true;
    for (int j = 0; j < plen; j++) {
      VTermPos p = { .row = row, .col = c + j };
      VTermScreenCell cell;
      if (!vterm_screen_get_cell(a->vts, p, &cell)) { ok = false; break; }
      uint32_t r = (uint32_t)cell.chars[0];
      if (r == 0) { ok = false; break; }  /* blank cell can't match */
      if (r != (uint32_t)(unsigned char)pfx[j]) { ok = false; break; }
    }
    if (ok) return c + plen; /* column right after the marker */
  }
  return -1;
}




/* ---- forward declarations (needed because callbacks come before helpers) ---- */
static void command_bounds(App *a, int *start_col, int *end_col);

static int utf8_col_from_byte_index(const char *s, size_t byte_index);



static int term_rows(const App *a) {
  return (a->rows > 1) ? (a->rows - 1) : 1; /* reserve last row for status */
}

static int cb_damage(VTermRect rect, void *user) {
  (void)rect;
  App *a = (App *)user;
  a->dirty = true;
  return 0;
}

static int cb_moverect(VTermRect dest, VTermRect src, void *user) {
  (void)dest; (void)src;
  App *a = (App *)user;
  a->dirty = true;
  return 0;
}

static int cb_movecursor(VTermPos pos, VTermPos oldpos, int visible, void *user) {
  (void)oldpos; (void)visible;
  App *a = (App *)user;
  a->cursor = pos;
  a->dirty = true;   /* IMPORTANT: redraw so cursor highlight updates */


  if (a->suppress_out_speech > 0) a->suppress_out_speech--;

  /* Speak new output lines when cursor goes to start of a new row (newline). */

  /*
  if (a->speak_new_output && a->mode == MODE_NORMAL && a->suppress_out_speech == 0) {
    if (pos.row != oldpos.row && pos.col == 0) {
      if (oldpos.row >= 0 && oldpos.row < term_rows(a) && oldpos.row != a->last_spoken_row) {
        char line[4096];
        screen_row_text(a, oldpos.row, line, sizeof(line));
        if (line[0]) speak_line_punct_expanded(&a->sp, line);
        a->last_spoken_row = oldpos.row;
      }
    }
  }

  */




  // if (a->pending_speak_cursor && a->echo_mode == ECHO_CHAR && a->mode == MODE_NORMAL) {
  // if (a->pending_speak_cursor && a->mode == MODE_NORMAL) {

  if (a->pending_speak_cursor && a->mode == MODE_NORMAL && a->echo_mode == ECHO_CHAR) {


    /*

    VTermScreenCell cell;
    if (vterm_screen_get_cell(a->vts, pos, &cell)) {
      uint32_t cp = (cell.chars[0] == 0 ? ' ' : (uint32_t)cell.chars[0]);
      char nm[128];
      char_name(cp, nm, sizeof(nm));
      speak(&a->sp, "%s", nm);
    }
    a->pending_speak_cursor = false;

    */


    int sc, ec;
    command_bounds(a, &sc, &ec);

    /* sc = first command column, ec = end insertion column */
    if (pos.col < sc) {
      speak(&a->sp, "beginning of command");
    } else if (pos.col >= ec) {
      speak(&a->sp, "end of command");
    } else if (ec == sc) {
      /* empty command line */
      speak(&a->sp, "beginning of command");
    } else {
      VTermScreenCell cell;
      if (vterm_screen_get_cell(a->vts, pos, &cell)) {
        uint32_t cp = (cell.chars[0] == 0 ? ' ' : (uint32_t)cell.chars[0]);
        char nm[128];
        char_name(cp, nm, sizeof(nm));
        speak(&a->sp, "%s", nm);
      }
    }


    a->pending_speak_cursor = false;



  }
  return 0;
}

static int cb_settermprop(VTermProp prop, VTermValue *val, void *user) {
  (void)prop; (void)val;
  App *a = (App *)user;
  a->dirty = true;
  return 0;
}

static int cb_bell(void *user) {
  App *a = (App *)user;
  speak(&a->sp, "bell");
  return 0;
}

/* output callback: vterm generates escape sequences for keys; we write them to the PTY */
static void cb_output(const char *s, size_t len, void *user) {
  int fd = *(int *)user;
  (void)write(fd, s, len);
}

/* Convert a single line of cells to UTF-8 for scrollback storage */
static int cb_sb_pushline(int cols, const VTermScreenCell *cells, void *user) {
  App *a = (App *)user;

  /* 4 bytes per cell is safe-ish for UTF-8, plus terminator */
  size_t cap = (size_t)cols * 4 + 8;
  char *buf = (char *)calloc(1, cap);
  if (!buf) return 0;

  size_t off = 0;
  for (int c = 0; c < cols; c++) {
    uint32_t r = (uint32_t)cells[c].chars[0];

    if (r == 0) r = ' ';
    char tmp[8] = {0};
    int n = cp_to_utf8(r, tmp);

    if (n < 0) continue;
    if (off + (size_t)n + 1 >= cap) break;
    memcpy(buf + off, tmp, (size_t)n);
    off += (size_t)n;
  }

  /* trim trailing spaces */
  while (off > 0 && (unsigned char)buf[off-1] == ' ') off--;
  buf[off] = 0;

  sb_push(&a->sb, buf);

  // if (a->speak_new_output && a->mode == MODE_NORMAL && buf[0]) {
  //    speak_line_punct_expanded(&a->sp, buf);
  // }

  if (a->speak_new_output && a->mode == MODE_NORMAL && a->suppress_out_speech == 0) {
    /* Avoid reading the prompt as "program output" */
    if (strstr(buf, PROMPT_PREFIX) == NULL) {
      speak_line_punct_expanded(&a->sp, buf);
    }
  }

  free(buf);
  return 1;
}

static int cb_sb_popline(int cols, VTermScreenCell *cells, void *user) {
  (void)cols; (void)cells; (void)user;
  return 0; /* we don't feed scrollback back into vterm */
}

static void vterm_setup(App *a) {
  a->vt  = vterm_new(term_rows(a), a->cols);
  vterm_set_utf8(a->vt, 1);
  vterm_output_set_callback(a->vt, cb_output, &a->pty_fd);

  a->vts = vterm_obtain_screen(a->vt);
  vterm_screen_reset(a->vts, 1);

  static VTermScreenCallbacks cbs;
  memset(&cbs, 0, sizeof(cbs));
  cbs.damage     = cb_damage;
  cbs.moverect   = cb_moverect;
  cbs.movecursor = cb_movecursor;
  cbs.settermprop= cb_settermprop;
  cbs.bell       = cb_bell;
  cbs.sb_pushline= cb_sb_pushline;
  cbs.sb_popline = cb_sb_popline;

  vterm_screen_set_callbacks(a->vts, &cbs, a);
  vterm_screen_enable_altscreen(a->vts, 1);
}

/* ------------------------- Screen text helpers ------------------------ */

static void screen_row_text(App *a, int row, char *out, size_t outsz) {
  if (outsz == 0) return;
  out[0] = 0;
  size_t off = 0;

  for (int col = 0; col < a->cols; col++) {

    VTermPos p = { .row = row, .col = col };

    VTermScreenCell cell;
    if (!vterm_screen_get_cell(a->vts, p, &cell)) continue;

    // VTermRune r = cell.chars[0];

    uint32_t r = (uint32_t)cell.chars[0];


    if (r == 0) r = ' ';

    char tmp[8] = {0};

    // int n = vterm_unicode_to_utf8(r, tmp);

    int n = cp_to_utf8(r, tmp);

    if (n < 0) continue;
    if (off + (size_t)n + 1 >= outsz) break;
    memcpy(out + off, tmp, (size_t)n);
    off += (size_t)n;
  }

  while (off > 0 && out[off-1] == ' ') off--;
  out[off] = 0;
}


static void command_bounds(App *a, int *start_col, int *end_col) {
  int start = 0;

  /* Prefer cell-based detection (robust against UTF-8 bytes, trimming, etc.) */
  int pe = prompt_end_col_in_row(a, a->cursor.row);
  if (pe >= 0) {
    start = pe;

    /* Skip ONLY printed spaces/tabs after the marker.
       IMPORTANT: stop on blank (cell.chars[0]==0), because that's where the input begins
       when the line is otherwise empty. */
    for (; start < a->cols; start++) {
      VTermPos p = { .row = a->cursor.row, .col = start };
      VTermScreenCell cell;
      if (!vterm_screen_get_cell(a->vts, p, &cell)) break;

      uint32_t r = (uint32_t)cell.chars[0];
      if (r == ' ' || r == '\t') continue;
      /* r==0 (blank) or any other char => input area starts here */
      break;
    }
  } else {
    /* Fallback: old string method (best-effort) */
    char line[4096];
    screen_row_text(a, a->cursor.row, line, sizeof(line));

    const char *m = strstr(line, PROMPT_PREFIX);
    if (m) {
      size_t bi_end = (size_t)(m - line) + strlen(PROMPT_PREFIX);
      start = utf8_col_from_byte_index(line, bi_end);

      uint32_t cp;
      while (utf8_cp_at_col(line, start, &cp) && (cp == ' ' || cp == '\t'))
        start++;
    } else {
      start = 0;
    }
  }

  /* End = insertion point after last non-space cell on the row (in columns) */
  char line2[4096];
  screen_row_text(a, a->cursor.row, line2, sizeof(line2));
  int end = utf8_cols_limit(line2, a->cols);
  if (end < start) end = start;

  *start_col = start;
  *end_col   = end;
}





static long total_global_lines(App *a) {
    return (long)a->sb.len + (long)term_rows(a);
}

static void global_line_text(App *a, long gline, char *out, size_t outsz) {
  if (gline < 0) { /*snprintf(out, outsz, "");*/ if (outsz) out[0] = 0; return; }
  if (gline < (long)a->sb.len) {
    snprintf(out, outsz, "%s", a->sb.lines[gline]);
    return;
  }
  long sr = gline - (long)a->sb.len;
  if (sr >= 0 && sr < term_rows(a)) screen_row_text(a, (int)sr, out, outsz);
  else /* snprintf(out, outsz, ""); */ if (outsz) out[0] = 0;
}



static void cmd_marks_reset(App *a) {
  a->cmd_marks_len = 0;
}

static void cmd_marks_ensure(App *a, size_t need) {
  if (a->cmd_marks_cap >= need) return;
  size_t nc = a->cmd_marks_cap ? a->cmd_marks_cap * 2 : 64;
  while (nc < need) nc *= 2;
  long *nb = (long *)realloc(a->cmd_marks, nc * sizeof(long));
  if (!nb) return;
  a->cmd_marks = nb;
  a->cmd_marks_cap = nc;
}

static void build_cmd_marks(App *a) {
  cmd_marks_reset(a);
  long total = total_global_lines(a);
  // size_t pfx = strlen(PROMPT_PREFIX);

  for (long gl = 0; gl < total; gl++) {
    char line[4096];
    global_line_text(a, gl, line, sizeof(line));
    if (line[0] && strstr(line, PROMPT_PREFIX) != NULL) {
      cmd_marks_ensure(a, a->cmd_marks_len + 1);
      if (a->cmd_marks) a->cmd_marks[a->cmd_marks_len++] = gl; /* global line index */
    }
  }
}


/* Find index in cmd_marks of last mark <= gline. Returns -1 if none. */
static long cmdmark_index_for_line(App *a, long gline) {
  if (a->cmd_marks_len == 0) return -1;
  long lo = 0, hi = (long)a->cmd_marks_len - 1, ans = -1;
  while (lo <= hi) {
    long mid = (lo + hi) / 2;
    if (a->cmd_marks[mid] <= gline) { ans = mid; lo = mid + 1; }
    else hi = mid - 1;
  }
  return ans;
}

static void cmd_output_range(App *a, long gline, long *out_start, long *out_end,
                             char *cmd, size_t cmdsz) {
  build_cmd_marks(a);
  long total = total_global_lines(a);

  if (total <= 0) {
    *out_start = 0; *out_end = 0;
    if (cmd && cmdsz) cmd[0] = 0;
    return;
  }

  long idx = cmdmark_index_for_line(a, gline);
  if (idx < 0) {
    /* No prompt markers found: treat as whole buffer */
    *out_start = 0;
    *out_end = total - 1;
    if (cmd && cmdsz) cmd[0] = 0;
    return;
  }

  long mark = a->cmd_marks[idx]; /* prompt line (global) */
  long next_mark = (idx + 1 < (long)a->cmd_marks_len) ? a->cmd_marks[idx + 1] : total;

  long start = mark + 1;
  if (start >= total) start = total - 1;

  long end = next_mark - 1;
  if (end < start) end = start;           /* empty output => clamp to start */
  if (end >= total) end = total - 1;

  *out_start = start;
  *out_end   = end;

  if (cmd && cmdsz) {
      char pline[4096];
      global_line_text(a, mark, pline, sizeof(pline));

      const char *m = strstr(pline, PROMPT_PREFIX);
      if (!m) { cmd[0] = 0; return; }

      const char *p = m + strlen(PROMPT_PREFIX);
      while (*p == ' ' || *p == '\t') p++;

      if (cmdsz > 0) snprintf(cmd, cmdsz, "%.*s", (int)(cmdsz - 1), p);
  }


}

static void review_speak_where(App *a, bool include_cmd) {
  long total = total_global_lines(a);
  if (total <= 0) return;

  speak(&a->sp, "line %ld of %ld, column %d", a->review_line + 1, total, a->review_col + 1);

  if (!include_cmd) return;

  char cmd[512];
  long s,e;
  cmd_output_range(a, a->review_line, &s, &e, cmd, sizeof(cmd));
  if (cmd[0]) {
    speak(&a->sp, "command");
    speak_line_punct_expanded(&a->sp, cmd);
  } else {
    speak(&a->sp, "no command");
  }
}


/*

static void review_speak_where_col(App *a, bool include_cmd) {
  long total = total_global_lines(a);
  if (total <= 0) return;

  speak(&a->sp, "column %d", a->review_line + 1, total, a->review_col + 1);

  if (!include_cmd) return;

  char cmd[512];
  long s,e;
  cmd_output_range(a, a->review_line, &s, &e, cmd, sizeof(cmd));
  if (cmd[0]) {
    speak(&a->sp, "command");
    speak_line_punct_expanded(&a->sp, cmd);
  } else {
    speak(&a->sp, "no command");
  }
}

*/


static void review_ensure_visible(App *a) {
  if (a->review_line < a->view_top) a->view_top = a->review_line;
  if (a->review_line >= a->view_top + (a->rows - 1)) a->view_top = a->review_line - (a->rows - 2);
  if (a->view_top < 0) a->view_top = 0;
}

static void review_jump_cmd(App *a, int dir) {
  build_cmd_marks(a);
  long total = total_global_lines(a);

  if (a->cmd_marks_len == 0) {
    speak(&a->sp, "no commands in buffer");
    return;
  }

  long idx = cmdmark_index_for_line(a, a->review_line);
  if (idx < 0) idx = 0;

  long nidx = idx + dir;
  if (nidx < 0) { speak(&a->sp, "at first command"); return; }
  if (nidx >= (long)a->cmd_marks_len) { speak(&a->sp, "at last command"); return; }

  long mark = a->cmd_marks[nidx];

  char pline[4096];
  global_line_text(a, mark, pline, sizeof(pline));

  char cmd[512]; cmd[0] = 0;
  const char *m = strstr(pline, PROMPT_PREFIX);
  const char *p = m ? (m + strlen(PROMPT_PREFIX)) : pline;
  while (*p == ' ') p++;
  snprintf(cmd, sizeof(cmd), "%.*s", (int)(sizeof(cmd) - 1), p);


  long target = mark + 1;
  if (target >= total) target = total - 1;

  a->review_line = target;
  a->review_col = 0;
  review_clamp_cursor(a);
  review_ensure_visible(a);
  a->dirty = true;

  if (cmd[0]) {
    speak(&a->sp, "command");
    speak_line_punct_expanded(&a->sp, cmd);
  } else {
    speak(&a->sp, "command");
  }
  speak(&a->sp, "start of output");
}


/* Convert byte index in UTF-8 string to terminal column */
static int utf8_col_from_byte_index(const char *s, size_t byte_index) {
  size_t i = 0, n = strlen(s);
  int col = 0;
  while (i < n && i < byte_index) {
    uint32_t cp = 0;
    size_t before = i;
    (void)before;
    (void)utf8_decode_one(s, n, &i, &cp);
    col += cellw(cp ? cp : (uint32_t)' ');
  }
  return col;
}

static const char *strrstr_simple(const char *hay, const char *needle) {
  if (!hay || !needle || !needle[0]) return NULL;
  const char *last = NULL;
  for (const char *p = hay; (p = strstr(p, needle)) != NULL; p++) last = p;
  return last;
}

static bool review_search_do(App *a, int dir) {
  if (!a->search_q[0]) { speak(&a->sp, "no search"); return false; }

  long total = total_global_lines(a);
  if (total <= 0) return false;

  long rs = 0, re = total - 1;
  if (!a->search_scope_all) {
    char cmd[256];
    cmd_output_range(a, a->review_line, &rs, &re, cmd, sizeof(cmd));
  }

  /* two-pass wrap search */
  for (int pass = 0; pass < 2; pass++) {
    if (dir > 0) {
      long start = (pass == 0) ? (a->review_line + 1) : rs;
      if (start < rs) start = rs;
      for (long L = start; L <= re; L++) {
        char line[4096];
        global_line_text(a, L, line, sizeof(line));
        char *m = strstr(line, a->search_q);
        if (m) {
          a->review_line = L;
          a->review_col = utf8_col_from_byte_index(line, (size_t)(m - line));
          review_clamp_cursor(a);
          review_ensure_visible(a);
          a->dirty = true;
          speak(&a->sp, "match");
          speak_line_punct_expanded(&a->sp, line);
          review_speak_where(a, true);
          return true;
        }
      }
    } else {
      long start = (pass == 0) ? (a->review_line - 1) : re;
      if (start > re) start = re;
      for (long L = start; L >= rs; L--) {
        char line[4096];
        global_line_text(a, L, line, sizeof(line));
        const char *m = strrstr_simple(line, a->search_q);
        if (m) {
          a->review_line = L;
          a->review_col = utf8_col_from_byte_index(line, (size_t)(m - line));
          review_clamp_cursor(a);
          review_ensure_visible(a);
          a->dirty = true;
          speak(&a->sp, "match");
          speak_line_punct_expanded(&a->sp, line);
          review_speak_where(a, true);
          return true;
        }
      }
    }
  }

  speak(&a->sp, "not found");
  return false;
}

/* Copy by *columns* (Unicode-safe), not by bytes */
static void utf8_append_cols(const char *line, int c0, int c1, Str *out) {
  if (!line || !out) return;
  if (c1 < c0) { int t=c0; c0=c1; c1=t; }

  size_t i = 0, n = strlen(line);
  int col = 0;

  while (i < n) {
    size_t b0 = i;
    uint32_t cp = 0;
    (void)utf8_decode_one(line, n, &i, &cp);
    if (cp == 0) cp = ' ';
    int w = cellw(cp);
    int col0 = col;
    int col1 = col + w - 1;

    if (col1 >= c0 && col0 <= c1) {
      str_add_n(out, line + b0, i - b0);
    }
    if (col0 > c1) break;
    col += w;
  }
}

/* Speak current line (NORMAL: cursor row, REVIEW: review line) */
static void speak_current_line(App *a) {
  char line[4096];
  if (a->mode == MODE_REVIEW) global_line_text(a, a->review_line, line, sizeof(line));
  else screen_row_text(a, a->cursor.row, line, sizeof(line));
  if (!line[0]) { speak(&a->sp, "blank"); return; }
  speak_line_punct_expanded(&a->sp, line);
}







static void speak_last_word_before_cursor(App *a) {
  /* Use cursor row only (simple but useful in practice) */
  char line[4096];
  screen_row_text(a, a->cursor.row, line, sizeof(line));
  if (!line[0]) return;

  /* Try to skip prompt by finding last "$ " */
  char *start = line;
  char *ps = strstr(line, "$ ");
  if (ps) start = ps + 2;

  /* Now take up to cursor.col in terminal columns (best-effort) */
  /* We approximate by truncating to length; for many prompts it’s fine. */
  size_t n = strlen(start);
  while (n > 0 && isspace((unsigned char)start[n-1])) n--;
  start[n] = 0;

  if (!start[0]) return;

  /* Find last word */
  char *end = start + strlen(start);
  while (end > start && isspace((unsigned char)end[-1])) end--;
  char *p = end;
  while (p > start && !isspace((unsigned char)p[-1])) p--;

  if (p < end) {
    char word[512];
    size_t wl = (size_t)(end - p);
    if (wl >= sizeof(word)) wl = sizeof(word)-1;
    memcpy(word, p, wl);
    word[wl] = 0;
    speak_line_punct_expanded(&a->sp, word);
  }
}

/* ------------------------------ UI ----------------------------------- */

static void draw_status(App *a, const char *msg) {
  attron(A_REVERSE);
  mvhline(a->rows-1, 0, ' ', a->cols);
  mvaddnstr(a->rows-1, 0, msg, a->cols-1);
  attroff(A_REVERSE);
}

static void render_normal(App *a) {
  // for (int r = 0; r < a->rows-1; r++) {
  for (int r = 0; r < term_rows(a); r++) {
    move(r, 0);
    for (int c = 0; c < a->cols; c++) {
      VTermPos p = { .row = r, .col = c };
      VTermScreenCell cell;
      vterm_screen_get_cell(a->vts, p, &cell);

      // VTermRune r0 = cell.chars[0];

      uint32_t r0 = (uint32_t)cell.chars[0];


      if (r0 == 0) r0 = ' ';

      bool cur = (r == a->cursor.row && c == a->cursor.col);
      if (cur) attron(A_REVERSE);

      cchar_t cc;
      wchar_t wch[2] = { (wchar_t)r0, 0 };
      setcchar(&cc, wch, 0, 0, NULL);
      add_wch(&cc);

      if (cur) attroff(A_REVERSE);
    }
  }

  const char *emode =
    (a->echo_mode == ECHO_OFF)  ? "echo:OFF" :
    (a->echo_mode == ECHO_CHAR) ? "echo:CHAR" : "echo:WORD";
  char st[256];
  snprintf(st, sizeof(st), "NORMAL | %s | speak-output:%s | F1 help",
           emode, a->speak_new_output ? "ON" : "OFF");
  draw_status(a, st);
}

static bool in_sel(App *a, long line, int col) {
  if (!a->selecting) return false;
  long la=a->sel_line_a, lb=a->sel_line_b;
  int  ca=a->sel_col_a,  cb=a->sel_col_b;

  /* normalize */
  if (la > lb || (la==lb && ca > cb)) { long tl=la; la=lb; lb=tl; int tc=ca; ca=cb; cb=tc; }

  if (line < la || line > lb) return false;
  if (la==lb) return (col >= ca && col <= cb);
  if (line==la) return col >= ca;
  if (line==lb) return col <= cb;
  return true;
}

static void render_review(App *a) {
  long total = total_global_lines(a);
  if (a->view_top < 0) a->view_top = 0;
  if (a->view_top > total - (a->rows-1)) a->view_top = total - (a->rows-1);
  if (a->view_top < 0) a->view_top = 0;

  for (int r = 0; r < a->rows-1; r++) {
    long gl = a->view_top + r;
    char line[4096];
    global_line_text(a, gl, line, sizeof(line));

    mvhline(r, 0, ' ', a->cols);
    move(r, 0);

    size_t i = 0, n = strlen(line);
    int col = 0;

    while (i < n && col < a->cols) {
      uint32_t cp = 0;
      (void)utf8_decode_one(line, n, &i, &cp);
      if (cp == 0) cp = ' ';

      int w = cellw(cp);
      if (col + w > a->cols) break;

      bool cur = (gl == a->review_line && a->review_col >= col && a->review_col < col + w);

      bool sel = false;
      for (int k = 0; k < w; k++) {
        if (in_sel(a, gl, col + k)) { sel = true; break; }
      }

      if (cur || sel) attron(A_REVERSE);

      cchar_t cc;
      wchar_t wch[2] = { (wchar_t)cp, 0 };
      setcchar(&cc, wch, 0, 0, NULL);
      add_wch(&cc);

      if (cur || sel) attroff(A_REVERSE);

      col += w;
    }

    /* fill remainder so cursor/selection can be shown even past short text */
    while (col < a->cols) {
      bool cur = (gl == a->review_line && col == a->review_col);
      bool sel = in_sel(a, gl, col);
      if (cur || sel) attron(A_REVERSE);
      addch(' ');
      if (cur || sel) attroff(A_REVERSE);
      col++;
    }
  }

  char st[256];
  snprintf(st, sizeof(st),
           "REVIEW | line %ld/%ld | arrows move | PgUp/PgDn scroll | F7 select | F8 copy | F6 exit",
           (total ? a->review_line + 1 : 0), total);
  draw_status(a, st);
}

/*/

static void speak_keybindings(App *a) {
  speak(&a->sp, "Key bindings.");
  speak(&a->sp, "F1 help. F2 cycle echo mode. F3 stop speech. F4 toggle speaking new output lines.");
  speak(&a->sp, "F6 review mode. In review: arrows move, page up and down scroll.");
  speak(&a->sp, "F5 speaks the current line in normal and review.");
  speak(&a->sp, "F7 select, F8 copy.");
  speak(&a->sp, "F9 paste clipboard. F10 history browser.");
  speak(&a->sp, "In review: slash searches, n next, capital N previous, S toggles search scope.");
  speak(&a->sp, "In review: left bracket and right bracket jump by command output blocks.");
  speak(&a->sp, "In review: a selects all, capital A selects current command output.");
}

*/


static const char *HELP_LINES[] = {
  "Pina Shell 3 - speaking terminal shell",
  "",
  "F1  Help + speak key list",
  "F2  Echo mode: OFF -> CHAR -> WORD",
  "F3  STOP speech (kills current espeak immediately)",
  "F4  Toggle speak-new-output-lines",
  "F5  Speak current line (NORMAL + REVIEW)",
  "F6  Toggle REVIEW mode (scrollback navigator)",
  "F7  Start/clear selection (REVIEW)",
  "F8  Copy selection to clipboard (REVIEW)",
  "F9  Paste clipboard into shell (NORMAL)",
  "F10 History browser (~/.bash_history)",
  "",
  "REVIEW extra keys:",
  "/     search, n next, N previous, S scope toggle",
  "[ / ] previous/next command output start",
  "a     select all buffer, A select this command output",
  "",
  "REVIEW: arrows move (speaks), PgUp/PgDn scroll, Home/End line, Ctrl-Home/End buffer",
  "",
  "In HISTORY mode extra keys:",
  "/     : Filter by substring",
  "ESC   : To remove the filter",
  "Enter : To select",
  "",
  "Tip: echo=CHAR speaks character names (pipe, backslash, etc). echo=WORD speaks last word on space/tab/enter.",
  "",
  "Press F1 to close."
};

static void speak_help(App *a) {
  // speak_keybindings(a);          /* <-- add this line */
  speak(&a->sp, "Help.");
  for (int i = 0; i < (int)(sizeof(HELP_LINES)/sizeof(HELP_LINES[0])); i++) {
    // if (HELP_LINES[i][0]) speak(&a->sp, "%s", HELP_LINES[i]);
    if (HELP_LINES[i][0]) speak_line_punct_expanded(&a->sp, HELP_LINES[i]);
  }
}



static void render_help(App *a) {

  /*
  const char *lines[] = {
    "pina_shell_3 - speaking terminal shell",
    "",
    "F1  Help + speak key list",
    "F2  Echo mode: OFF -> CHAR -> WORD",
    "F3  STOP speech (kills current espeak immediately)",
    "F4  Toggle speak-new-output-lines",
    "F6  Toggle REVIEW mode (scrollback navigator)",
    "F7  Start/clear selection (REVIEW)",
    "F8  Copy selection to clipboard (REVIEW)",
    "F9  Paste clipboard into shell (NORMAL)",
    "F10 History browser (~/.bash_history)",
    "",
    "REVIEW: arrows move (speaks), PgUp/PgDn scroll, Home/End line, Ctrl-Home/End buffer",
    "",
    "Tip: echo=CHAR speaks character names (pipe, backslash, etc). echo=WORD speaks last word on space/tab/enter.",
    "",
    "Press F1 to close."
  };
*/

  erase();

  /*
  for (int i = 0; i < (int)(sizeof(lines)/sizeof(lines[0])); i++) {
    if (i >= a->rows-1) break;
    mvaddnstr(i, 0, lines[i], a->cols-1);
  }

  */


  for (int i = 0; i < (int)(sizeof(HELP_LINES)/sizeof(HELP_LINES[0])); i++) {
    if (i >= a->rows-1) break;
    mvaddnstr(i, 0, HELP_LINES[i], a->cols-1);
  }

  draw_status(a, "HELP | F1 close");
}

/* ------------------------------ History ------------------------------- */

static void history_free(App *a) {
  if (!a->hist) return;
  for (size_t i = 0; i < a->hist_len; i++) free(a->hist[i]);
  free(a->hist);
  a->hist = NULL; a->hist_len = 0;
}

static void history_load(App *a) {
  history_free(a);

  const char *home = getenv("HOME");
  if (!home) return;

  char path[512];
  snprintf(path, sizeof(path), "%s/.bash_history", home);

  FILE *f = fopen(path, "r");
  if (!f) return;

  size_t cap = 1024;
  a->hist = (char **)calloc(cap, sizeof(char *));
  a->hist_len = 0;

  char *line = NULL;
  size_t n = 0;
  ssize_t r;
  while ((r = getline(&line, &n, f)) != -1) {
    while (r > 0 && (line[r-1] == '\n' || line[r-1] == '\r')) line[--r] = 0;
    if (r == 0) continue;

    if (a->hist_len + 1 > cap) {
      cap *= 2;
      char **nh = (char **)realloc(a->hist, cap * sizeof(char *));
      if (!nh) break;
      a->hist = nh;
    }
    a->hist[a->hist_len++] = strdup(line);
  }
  free(line);
  fclose(f);

  a->hist_idx = (long)a->hist_len - 1;
  if (a->hist_idx < 0) a->hist_idx = 0;
  a->hist_filter_on = false;
  a->hist_filter[0] = 0;
}

static bool hist_match(App *a, const char *s) {
  if (!a->hist_filter_on || !a->hist_filter[0]) return true;
  return strstr(s, a->hist_filter) != NULL;
}

static void render_history(App *a) {
  erase();

  /* Build list of matching indices (oldest->newest) */
  long *idxs = NULL;
  size_t mlen = 0;
  if (a->hist_len) {
    idxs = (long *)malloc(a->hist_len * sizeof(long));
    if (idxs) {
      for (long i = 0; i < (long)a->hist_len; i++) {
        if (hist_match(a, a->hist[i])) idxs[mlen++] = i;
      }
    }
  }

  if (!idxs || mlen == 0) {
    mvaddnstr(0, 0, "(no history matches)", a->cols - 1);
    char st[256];
    snprintf(st, sizeof(st),
             "HISTORY | Up/Down select | Enter insert | / filter | F10 exit | filter:%.120s",
             a->hist_filter_on ? a->hist_filter : "(off)");
    draw_status(a, st);
    free(idxs);
    return;
  }

  /* Find selected position in match list */
  long selpos = 0;
  for (long p = 0; p < (long)mlen; p++) {
    if (idxs[p] == a->hist_idx) { selpos = p; break; }
  }

  int list_rows = a->rows - 1;
  if (list_rows < 1) list_rows = 1;

  long win_start = selpos - list_rows / 2;
  if (win_start < 0) win_start = 0;
  long max_start = (long)mlen - list_rows;
  if (max_start < 0) max_start = 0;
  if (win_start > max_start) win_start = max_start;

  for (int r = 0; r < list_rows; r++) {
    long p = win_start + r;
    mvhline(r, 0, ' ', a->cols);

    if (p >= (long)mlen) continue;

    long idx = idxs[p];

    /* numbering: most recent = 1 */
    long num = (long)a->hist_len - idx;

    char linebuf[4096];
    snprintf(linebuf, sizeof(linebuf), "%4ld  %s", num, a->hist[idx]);

    if (idx == a->hist_idx) attron(A_REVERSE);
    mvaddnstr(r, 0, linebuf, a->cols - 1);
    if (idx == a->hist_idx) attroff(A_REVERSE);
  }

  char st[256];
  snprintf(st, sizeof(st),
           "HISTORY | Up/Down select | Enter insert | / filter | F10 exit | filter:%.120s",
           a->hist_filter_on ? a->hist_filter : "(off)");
  draw_status(a, st);

  free(idxs);
}

/* ------------------------- Key handling helpers ----------------------- */

static void send_paste(App *a, const char *utf8) {
  if (!utf8 || !utf8[0]) return;
  /* bracketed paste */
  const char *beg = "\033[200~";
  const char *end = "\033[201~";
  write(a->pty_fd, beg, strlen(beg));
  write(a->pty_fd, utf8, strlen(utf8));
  write(a->pty_fd, end, strlen(end));
}

static void speak_key_name(App *a, int keycode, wchar_t wc) {

  if (a->mode == MODE_NORMAL &&
        (keycode == KEY_LEFT || keycode == KEY_RIGHT || keycode == KEY_UP || keycode == KEY_DOWN)) {
      return; /* we speak the character instead */
  }

  (void)wc;
  switch (keycode) {
    case KEY_LEFT:  speak(&a->sp, "left arrow"); return;
    case KEY_RIGHT: speak(&a->sp, "right arrow"); return;
    case KEY_UP:    speak(&a->sp, "up arrow"); return;
    case KEY_DOWN:  speak(&a->sp, "down arrow"); return;
    case KEY_HOME:  speak(&a->sp, "home"); return;
    case KEY_END:   speak(&a->sp, "end"); return;
    case KEY_NPAGE: speak(&a->sp, "page down"); return;
    case KEY_PPAGE: speak(&a->sp, "page up"); return;
    case KEY_IC:    speak(&a->sp, "insert"); return;
    case KEY_DC:    speak(&a->sp, "delete"); return;
    default: break;
  }
}


static void handle_help_key(App *a, int k, wchar_t wc) {
  (void)wc;
  if (k == KEY_F(1)) {
    a->mode = MODE_NORMAL;
    a->dirty = true;
    speak(&a->sp, "normal mode");
    return;
  }
  if (k == KEY_F(3)) {
    speak_stop_now(&a->sp);
    return;
  }
}



static void handle_normal_key(App *a, int k, wchar_t wc) {
  /* App-level keys */
  if (k == KEY_F(5)) { speak_current_line(a); return; }

  if (k == KEY_F(1)) {
    a->mode = MODE_HELP;
    a->dirty = true;
    speak_help(a);
    return;
  }
  if (k == KEY_F(2)) {
    a->echo_mode = (EchoMode)((a->echo_mode + 1) % 3);
    speak(&a->sp, "echo %s", a->echo_mode==ECHO_OFF?"off":a->echo_mode==ECHO_CHAR?"character":"word");
    a->dirty = true;
    return;
  }
  if (k == KEY_F(3)) { speak_stop_now(&a->sp); return; }
  if (k == KEY_F(4)) { a->speak_new_output = !a->speak_new_output; speak(&a->sp, "speak output %s", a->speak_new_output?"on":"off"); a->dirty = true; return; }
  if (k == KEY_F(6)) {
    a->mode = (a->mode == MODE_REVIEW) ? MODE_NORMAL : MODE_REVIEW;
    a->dirty = true; /* IMPORTANT: redraw immediately */
    if (a->mode == MODE_REVIEW) {
      long total = total_global_lines(a);

      /* go to last non-empty line */
      long L = (total > 0) ? (total - 1) : 0;
      char line[4096];
      while (L > 0) {
        global_line_text(a, L, line, sizeof(line));
        if (line[0]) break;
        L--;
      }

      a->review_line = L;

      /* put cursor at end of that line */
      global_line_text(a, a->review_line, line, sizeof(line));
      int cols = utf8_cols_limit(line, a->cols);
      a->review_col = (cols > 0) ? (cols - 1) : 0;

      a->selecting = false;

      a->view_top = total - (a->rows - 1);
      if (a->view_top < 0) a->view_top = 0;
      review_ensure_visible(a);
      review_clamp_cursor(a);

      speak(&a->sp, "review mode");
      speak(&a->sp, "end of buffer");
    } else {
      speak(&a->sp, "normal mode");
    }
    return;
  }

  if (k == KEY_F(9)) {
    char *clip = clipboard_get();
    if (clip) { send_paste(a, clip); free(clip); speak(&a->sp, "paste"); }
    else speak(&a->sp, "clipboard unavailable");
    return;
  }
  if (k == KEY_F(10)) {
    history_load(a);
    a->mode = (a->mode == MODE_HISTORY) ? MODE_NORMAL : MODE_HISTORY;
    speak(&a->sp, a->mode==MODE_HISTORY ? "history" : "normal mode");
    if (a->mode == MODE_HISTORY && a->hist_len) {
      speak_line_punct_expanded(&a->sp, a->hist[a->hist_idx]);
    }
    a->dirty = true;
    return;
  }

  /* Speech for special keys */
  speak_key_name(a, k, wc);

  /* Echo logic */
  if (a->echo_mode == ECHO_CHAR) {
    if (k == '\n' || k == '\r' || k == KEY_ENTER) speak(&a->sp, "enter");
    else if (k == KEY_BACKSPACE || k == 127) speak(&a->sp, "backspace");
    else if (k == '\t') speak(&a->sp, "tab");
    else if (k == ' ') speak(&a->sp, "space");
    else if (wc >= 32) {
      char nm[128];
      char_name((uint32_t)wc, nm, sizeof(nm));
      speak(&a->sp, "%s", nm);
    }
  } else if (a->echo_mode == ECHO_WORD) {
    if (k == ' ' || k == '\t' || k == '\n' || k == '\r' || k == KEY_ENTER) {
      speak_last_word_before_cursor(a);
    }
  }

  /* Arrow keys: speak char under cursor AFTER bash moves it */
  if (a->echo_mode == ECHO_CHAR) {

    // if (k == KEY_LEFT || k == KEY_RIGHT || k == KEY_UP || k == KEY_DOWN || k == KEY_HOME || k == KEY_END) {
    //    a->pending_speak_cursor = true;
    // }

    if (k == KEY_LEFT || k == KEY_RIGHT || k == KEY_UP || k == KEY_DOWN || k == KEY_HOME || k == KEY_END) {
      a->pending_speak_cursor = true;

      /* If bash won't move (already at edge), callback won't fire — speak edge now */
      if (k == KEY_LEFT || k == KEY_RIGHT) {
        int sc, ec;
        command_bounds(a, &sc, &ec);
        if (k == KEY_LEFT && a->cursor.col <= sc) speak(&a->sp, "beginning of command");
        if (k == KEY_RIGHT && a->cursor.col >= ec) speak(&a->sp, "end of command");
      }
    }

  }

  a->suppress_out_speech = 2;

  /* Forward to the child via vterm keyboard helper when possible */
  if (k == KEY_LEFT)  { vterm_keyboard_key(a->vt, VTERM_KEY_LEFT, 0); return; }
  if (k == KEY_RIGHT) { vterm_keyboard_key(a->vt, VTERM_KEY_RIGHT,0); return; }
  if (k == KEY_UP)    { vterm_keyboard_key(a->vt, VTERM_KEY_UP,   0); return; }
  if (k == KEY_DOWN)  { vterm_keyboard_key(a->vt, VTERM_KEY_DOWN, 0); return; }
  if (k == KEY_HOME)  { vterm_keyboard_key(a->vt, VTERM_KEY_HOME, 0); return; }
  if (k == KEY_END)   { vterm_keyboard_key(a->vt, VTERM_KEY_END,  0); return; }
  if (k == KEY_PPAGE) { vterm_keyboard_key(a->vt, VTERM_KEY_PAGEUP,0); return; }
  if (k == KEY_NPAGE) { vterm_keyboard_key(a->vt, VTERM_KEY_PAGEDOWN,0); return; }
  if (k == KEY_DC)    { vterm_keyboard_key(a->vt, VTERM_KEY_DEL,  0); return; }
  if (k == KEY_BACKSPACE) { vterm_keyboard_key(a->vt, VTERM_KEY_BACKSPACE,0); return; }

  /* Unicode printable (wide) */
  if (wc != 0) {
    if (wc == 27) { vterm_keyboard_key(a->vt, VTERM_KEY_ESCAPE, 0); return; }
    if (wc == '\n' || wc == '\r') { vterm_keyboard_key(a->vt, VTERM_KEY_ENTER, 0); return; }
    if (wc == '\t') { vterm_keyboard_key(a->vt, VTERM_KEY_TAB, 0); return; }

    /* Ctrl-A..Ctrl-Z arrives as 1..26 */
    if (wc >= 1 && wc <= 26) {
      char b = (char)wc;
      write(a->pty_fd, &b, 1);
      return;
    }

    /* Normal character */
    vterm_keyboard_unichar(a->vt, (uint32_t)wc, 0);
  }
}

static void handle_review_key(App *a, int k, wchar_t wc) {
  // (void)wc;

  if (k == KEY_F(2)) {
    a->echo_mode = (EchoMode)((a->echo_mode + 1) % 3);
    speak(&a->sp, "echo %s", a->echo_mode==ECHO_OFF?"off":a->echo_mode==ECHO_CHAR?"character":"word");
    a->dirty = true;
    return;
  }

  if (k == KEY_F(5)) { speak_current_line(a); return; }


  if (k == KEY_F(3)) { speak_stop_now(&a->sp); return; }
  // if (k == KEY_F(6)) { a->mode = MODE_NORMAL; speak(&a->sp, "normal mode"); return; }
  if (k == KEY_F(6)) { a->mode = MODE_NORMAL; a->dirty = true; speak(&a->sp, "normal mode"); return; }

  if (a->search_entry) {
    /* Esc cancels */
    if (k == 27) {
      a->search_entry = false;
      speak(&a->sp, "search cancelled");
      a->dirty = true;
      return;
    }
    /* Enter applies + finds next */
    if (k == '\n' || k == '\r' || k == KEY_ENTER) {
      review_speak_where(a, true);
      a->search_entry = false;
      a->search_q[a->search_len] = 0;
      speak(&a->sp, "search");
      review_search_do(a, +1);
      a->dirty = true;
      return;
    }
    /* Backspace */
    if (k == KEY_BACKSPACE || k == 127) {
      if (a->search_len > 0) a->search_len--;
      a->search_q[a->search_len] = 0;
      a->dirty = true;
      speak(&a->sp, "backspace");
      return;
    }
    /* Add printable characters */
    if (wc >= 32 && wc < 127) {
      if (a->search_len + 1 < sizeof(a->search_q)) {
        a->search_q[a->search_len++] = (char)wc;
        a->search_q[a->search_len] = 0;

        char nm[128];
        char_name((uint32_t)wc, nm, sizeof(nm));
        speak(&a->sp, "%s", nm);
      }
      a->dirty = true;
      return;
    }
    return;
  }


  if (k == KEY_F(7)) {
    if (!a->selecting) {
      a->selecting = true;
      a->sel_line_a = a->sel_line_b = a->review_line;
      a->sel_col_a  = a->sel_col_b  = a->review_col;
      speak(&a->sp, "selection start");
    } else {
      a->selecting = false;
      speak(&a->sp, "selection cleared");
    }
    a->dirty = true;
    return;
  }
  if (k == KEY_F(8)) {
    if (!a->selecting) { speak(&a->sp, "no selection"); return; }

    long la=a->sel_line_a, lb=a->sel_line_b;
    int ca=a->sel_col_a, cb=a->sel_col_b;
    if (la > lb || (la==lb && ca > cb)) { long tl=la; la=lb; lb=tl; int tc=ca; ca=cb; cb=tc; }

    Str out; str_init(&out);

    for (long L = la; L <= lb; L++) {
      char line[4096];
      global_line_text(a, L, line, sizeof(line));

      int s = (L==la) ? ca : 0;
      int e = (L==lb) ? cb : 1000000;

      utf8_append_cols(line, s, e, &out);
      str_add_cstr(&out, "\n");
    }

    if (clipboard_set(out.buf ? out.buf : "")) speak(&a->sp, "copied");
    else speak(&a->sp, "copy failed");
    str_free(&out);
    return;

  }

  /* Search controls */
  if (k == '/') {
    a->search_entry = true;
    a->search_len = 0;
    a->search_q[0] = 0;
    speak(&a->sp, "search. type and press enter");
    speak(&a->sp, a->search_scope_all ? "scope whole buffer" : "scope command output");
    review_speak_where(a, true);
    a->dirty = true;
    return;
  }
  if (k == 'n') { review_search_do(a, +1); return; }
  if (k == 'N') { review_search_do(a, -1); return; }
  if (k == 'S') {
    a->search_scope_all = !a->search_scope_all;
    speak(&a->sp, a->search_scope_all ? "search scope whole buffer" : "search scope command output");
    a->dirty = true;
    return;
  }

  /* Jump by command output blocks */
  if (k == '[' || k == KEY_F(11)) { review_jump_cmd(a, -1); return; }
  if (k == ']' || k == KEY_F(12)) { review_jump_cmd(a, +1); return; }

  /* Select all */
  if (k == 'a') {
    long total = total_global_lines(a);
    a->selecting = true;
    a->sel_line_a = 0; a->sel_col_a = 0;
    a->sel_line_b = (total > 0) ? (total - 1) : 0;
    a->sel_col_b  = 1000000;
    speak(&a->sp, "selected all");
    a->dirty = true;
    return;
  }
  if (k == 'A') {
    long s,e; char cmd[256];
    cmd_output_range(a, a->review_line, &s, &e, cmd, sizeof(cmd));
    a->selecting = true;
    a->sel_line_a = s; a->sel_col_a = 0;
    a->sel_line_b = e; a->sel_col_b = 1000000;
    speak(&a->sp, "selected command output");
    a->dirty = true;
    return;
  }

  /* Go top/bottom (more reliable than ctrl-home/end in terminals) */
  if (k == 'g') {
    a->view_top = 0; a->review_line = 0; a->review_col = 0;
    review_clamp_cursor(a);
    a->dirty = true;
    speak(&a->sp, "top");
    return;
  }
  if (k == 'G') {
    long total = total_global_lines(a);
    a->review_line = (total > 0) ? (total - 1) : 0;
    a->review_col = 0;
    a->view_top = total - (a->rows - 1);
    if (a->view_top < 0) a->view_top = 0;
    review_clamp_cursor(a);
    a->dirty = true;
    speak(&a->sp, "bottom");
    return;
  }


  long total = total_global_lines(a);
  int page = a->rows - 2;

  /* current line max col (for left/right/end) */
  char curline[4096];
  global_line_text(a, a->review_line, curline, sizeof(curline));
  int curcols = utf8_cols_limit(curline, a->cols);
  int curmaxcol = (curcols > 0) ? (curcols - 1) : 0;

  long old_line = a->review_line;
  int  old_col  = a->review_col;

  if (k == KEY_UP) {
    if (a->review_line <= 0) {
      speak(&a->sp, "beginning of buffer");
    } else {
      a->review_line--;
    }
  } else if (k == KEY_DOWN) {
    if (a->review_line + 1 >= total) {
      speak(&a->sp, "end of current buffer");
    } else {
      a->review_line++;
    }
  } else if (k == KEY_LEFT) {
    if (a->review_col <= 0) speak(&a->sp, "beginning of line");
    else a->review_col--;
  } else if (k == KEY_RIGHT) {
    if (a->review_col >= curmaxcol) speak(&a->sp, "end of line");
    else a->review_col++;
  } else if (k == KEY_PPAGE) {
    a->view_top -= page;
    if (a->view_top < 0) a->view_top = 0;
    a->review_line -= page;
    if (a->review_line < 0) { a->review_line = 0; speak(&a->sp, "beginning of buffer"); }
  } else if (k == KEY_NPAGE) {
    a->view_top += page;
    long max_top = total - (a->rows - 1);
    if (max_top < 0) max_top = 0;
    if (a->view_top > max_top) a->view_top = max_top;
    a->review_line += page;
    if (a->review_line >= total) { a->review_line = total - 1; speak(&a->sp, "end of current buffer"); }
  } else if (k == KEY_HOME) {
    if (a->review_col == 0) speak(&a->sp, "beginning of line");
    a->review_col = 0;
  } else if (k == KEY_END) {
    global_line_text(a, a->review_line, curline, sizeof(curline));
    curcols = utf8_cols_limit(curline, a->cols);
    curmaxcol = (curcols > 0) ? (curcols - 1) : 0;
    if (a->review_col == curmaxcol) speak(&a->sp, "end of line");
    a->review_col = curmaxcol;
  }


  if (a->selecting) {
    a->sel_line_b = a->review_line;
    a->sel_col_b  = a->review_col;
  }

  /* Speak current line / char */
  a->dirty = true;           /* IMPORTANT: redraw on every move/select */
  review_clamp_cursor(a);


  if (a->review_line != old_line || ( a->review_col != old_col && (k != KEY_LEFT &&k != KEY_RIGHT) )) {
    /* short orientation info */
    speak(&a->sp, "line %ld column %d", a->review_line + 1, a->review_col + 1);
  } else {
      if (a->review_col != old_col) {
        /* short orientation info */
        speak(&a->sp, "col %d", a->review_col + 1);
      }
  }

  char line[4096];
  global_line_text(a, a->review_line, line, sizeof(line));

  if (k == '\n' || k == '\r' || k == KEY_ENTER) {
    /* Speak current line again */
    if (a->echo_mode == ECHO_CHAR) {
      uint32_t cp;
      if (utf8_cp_at_col(line, a->review_col, &cp)) {
        char nm[128]; char_name(cp, nm, sizeof(nm));
        speak(&a->sp, "%s", nm);
      } else {
        speak(&a->sp, "blank");
      }
    } else {
        speak_line_punct_expanded(&a->sp, line);
    }
    return;
  }

  if (a->echo_mode == ECHO_CHAR) {
    uint32_t cp;
    if (utf8_cp_at_col(line, a->review_col, &cp)) {
      char nm[128]; char_name(cp, nm, sizeof(nm));
      speak(&a->sp, "%s", nm);
    } else {
      speak(&a->sp, "blank");
    }
  } else {
      speak_line_punct_expanded(&a->sp, line);
  }

}

static void handle_history_key(App *a, int k, wchar_t wc) {
  if (k == KEY_F(3)) { speak_stop_now(&a->sp); return; }
  if (k == KEY_F(10)) { a->mode = MODE_NORMAL; a->dirty = true; speak(&a->sp, "normal mode"); return; }

  if (k == KEY_UP) {
    long old = a->hist_idx;
    for (long i = a->hist_idx - 1; i >= 0; i--) {
      if (hist_match(a, a->hist[i])) { a->hist_idx = i; break; }
    }
    if (a->hist_idx == old) speak(&a->sp, "beginning of history");
    a->dirty = true;
  } else if (k == KEY_DOWN) {
    long old = a->hist_idx;
    for (long i = a->hist_idx + 1; i < (long)a->hist_len; i++) {
      if (hist_match(a, a->hist[i])) { a->hist_idx = i; break; }
    }
    if (a->hist_idx == old) speak(&a->sp, "end of history");
    a->dirty = true;
  } else if (k == '\n' || k == '\r' || k == KEY_ENTER) {
    if (a->hist_len) {
      send_paste(a, a->hist[a->hist_idx]);
      speak(&a->sp, "inserted");
      a->mode = MODE_NORMAL;
      a->dirty = true;
    }

    return;
  } else if (k == '/') {
    a->hist_filter_on = true;
    a->hist_filter[0] = 0;
    speak(&a->sp, "filter on. type text, enter to apply, escape to clear");
    a->dirty = true;
    return;
  } else if (k == 27) { /* ESC clears filter */
    a->hist_filter_on = false;
    a->hist_filter[0] = 0;
    speak(&a->sp, "filter off");
    a->dirty = true;
    return;
  } else if (a->hist_filter_on && wc >= 32 && wc < 127) {
    size_t L = strlen(a->hist_filter);
    if (L + 1 < sizeof(a->hist_filter)) {
      a->hist_filter[L] = (char)wc;
      a->hist_filter[L+1] = 0;
    }
    a->dirty = true;
  }

  // if (a->hist_len) speak(&a->sp, "%s", a->hist[a->hist_idx]);
  if (a->hist_len) speak_line_punct_expanded(&a->sp, a->hist[a->hist_idx]);
}

/* ------------------------------ PTY / bash ---------------------------- */

static void write_bash_rcfile(App *a) {
  a->rcfile_path[0] = 0;

  char tmpl[] = "/tmp/pina_shell_3_rc_XXXXXX";
  int fd = mkstemp(tmpl);
  if (fd < 0) return;

  snprintf(a->rcfile_path, sizeof(a->rcfile_path), "%s", tmpl);

  /* NOTE:
     - We source ~/.bashrc so the user keeps aliases/env (optional; remove if you want “clean bash”).
     - Then we FORCE PS1 to our stable marker + a trimmed path using ASCII "..." (never U+2026).
     - Path updates automatically because it uses $PWD each prompt.
     - Trim width uses $COLUMNS so it won’t wrap and trigger terminal “ellipsis” behavior.
  */
  const char *rc =
    "if [ -r \"$HOME/.bashrc\" ]; then . \"$HOME/.bashrc\"; fi\n"
    "\n"
    "shopt -s histappend\n"
    "export HISTFILE=\"$HOME/.bash_history\"\n"
    "export HISTSIZE=100000\n"
    "export HISTFILESIZE=200000\n"
    "PROMPT_COMMAND='history -a; history -n'\n"
    "\n"
    "__pina_pwd() {\n"
    "  local p=\"${PWD/#$HOME/~}\"\n"
    "  local keep=$(( COLUMNS>30 ? COLUMNS-20 : 10 ))\n"
    "  if (( keep < 10 )); then keep=10; fi\n"
    "  if (( ${#p} > keep )); then\n"
    "    p=\"...${p: - (keep-3)}\"\n"
    "  fi\n"
    "  printf '%s' \"$p\"\n"
    "}\n"
    "\n"
    "export PS1='$(__pina_pwd) [pina_shell_3]$ '\n"
    "bind 'set enable-bracketed-paste on'\n";

  (void)write(fd, rc, strlen(rc));
  close(fd);
}




static void spawn_bash(App *a) {
  write_bash_rcfile(a);

  struct winsize ws;
  ws.ws_row = (unsigned short)term_rows(a);
  ws.ws_col = (unsigned short)a->cols;
  ws.ws_xpixel = 0;
  ws.ws_ypixel = 0;

  pid_t pid = forkpty(&a->pty_fd, NULL, NULL, &ws);
  if (pid < 0) {
    endwin();
    perror("forkpty");
    exit(1);
  }

  if (pid == 0) {
    setenv("TERM", "xterm-256color", 1);

    if (a->rcfile_path[0]) {
      execlp("bash", "bash",
             "--noprofile",
             "--rcfile", a->rcfile_path,
             "-i",
             (char *)NULL);
    } else {
      /* Fallback */
      execlp("bash", "bash", "-i", (char *)NULL);
    }
    _exit(127);
  }

  a->child = pid;

  /* Make PTY nonblocking */
  int fl = fcntl(a->pty_fd, F_GETFL, 0);
  fcntl(a->pty_fd, F_SETFL, fl | O_NONBLOCK);

  /* IMPORTANT: delete/remove the old block that wrote `init` to the PTY.
     (Your old `const char *init = ...; write(a->pty_fd, init, ...)` must go away.) */
}





/* ------------------------------ Main loop ----------------------------- */

static void on_resize(App *a) {
  int r, c;
  getmaxyx(stdscr, r, c);
  a->rows = r;
  a->cols = c;

  struct winsize ws;
  ws.ws_row = (unsigned short)term_rows(a);
  ws.ws_col = (unsigned short)a->cols;
  ws.ws_xpixel = 0;
  ws.ws_ypixel = 0;
  ioctl(a->pty_fd, TIOCSWINSZ, &ws);

  if (a->vt) {
    vterm_set_size(a->vt, term_rows(a), a->cols);
    a->dirty = true;
  }
}

static void reap_child(App *a) {
  int st = 0;
  pid_t r = waitpid(a->child, &st, WNOHANG);
  if (r == a->child) {
    endwin();
    fprintf(stderr, "bash exited.\n");
    exit(0);
  }
}

int main(void) {
  setlocale(LC_ALL, "");

  App a;
  memset(&a, 0, sizeof(a));

  a.last_spoken_row = -1;
  a.suppress_out_speech = 0;
  a.search_entry = false;
  a.search_scope_all = false; /* default: search current command output */
  sb_init(&a.sb);

  speaker_init(&a.sp);

  initscr();
  raw();
  noecho();
  keypad(stdscr, TRUE);
  nodelay(stdscr, TRUE);
  curs_set(0);
#ifdef NCURSES_VERSION
  set_escdelay(25);
#endif

  getmaxyx(stdscr, a.rows, a.cols);

  spawn_bash(&a);
  vterm_setup(&a);

  a.mode = MODE_NORMAL;
  a.echo_mode = ECHO_CHAR;
  a.speak_new_output = false;

  speak(&a.sp, "Pina Shell 3 started. Press F1 for help.");

  while (1) {
    /* read output from PTY */
    char buf[8192];
    ssize_t n;
    while ((n = read(a.pty_fd, buf, sizeof(buf))) > 0) {
      vterm_input_write(a.vt, buf, (size_t)n);
      vterm_screen_flush_damage(a.vts);
      a.dirty = true;
    }

    /* handle child exit */
    reap_child(&a);

    /* input */
    wint_t wch = 0;
    int rc = get_wch(&wch);

    if (rc == ERR) {
      /* no input */
    } else if (rc == KEY_CODE_YES) {
      int key = (int)wch;          /* KEY_F(n), KEY_UP, etc */
      wchar_t wc = 0;

      if (key == KEY_RESIZE) on_resize(&a);
      else {
          if (a.mode == MODE_HELP) handle_help_key(&a, key, wc);
          else if (a.mode == MODE_REVIEW) handle_review_key(&a, key, wc);
          else if (a.mode == MODE_HISTORY) handle_history_key(&a, key, wc);
          else handle_normal_key(&a, key, wc);

      }
    } else { /* rc == OK => it's a wide character */
      int key = (int)wch;
      wchar_t wc = (wchar_t)wch;

      if (a.mode == MODE_HELP) handle_help_key(&a, key, wc);
      else if (a.mode == MODE_REVIEW) handle_review_key(&a, key, wc);
      else if (a.mode == MODE_HISTORY) handle_history_key(&a, key, wc);
      else handle_normal_key(&a, key, wc);

    }


    /* render */
    if (a.dirty) {
      if (a.mode == MODE_HELP) render_help(&a);
      else if (a.mode == MODE_REVIEW) render_review(&a);
      else if (a.mode == MODE_HISTORY) render_history(&a);
      else render_normal(&a);

      refresh();
      a.dirty = false;
    }

    /* tiny sleep to avoid pegging CPU */
    usleep(2000);
  }

  /* not reached */
  speaker_shutdown(&a.sp);
  sb_free(&a.sb);
  free(a.cmd_marks);
  history_free(&a);
  endwin();
  return 0;
}
