/*
  SPDX-License-Identifier: CC0-1.0
  Generato interamente con Anthropic Claude - Rilasciato nel pubblico dominio (CC0 1.0).
  
M-5 Computer Display - emulazione (Star Trek TOS "Il computer che uccide")
  Hardware: M5Stack Cardputer (NON ADV)
  Libreria:  M5Cardputer (installare da Library Manager, include M5Unified e M5GFX)
  Scheda:    M5Stack -> M5Cardputer

  - Schermo 240x135 pixel (orizzontale), usato per intero
  - Segmenti, colori e fotogrammi presi dalla lista fornita
    (coordinate normalizzate 0..1 rispetto a larghezza e altezza dello schermo)
  - Segmenti solo orizzontali o verticali, con dissolvenza
  - Animazione sempre a velocita' lenta; diventa veloce solo mentre
    viene riprodotto un file audio
  - Tasto OPT: cambia lingua Italiano / English (scritta a schermo ruotata
    di 90 gradi in senso antiorario)
  - Frecce su / giu' (tasti ; e . del Cardputer, con o senza Fn): volume + / -
  - Tasto Z: animazione speciale. La velocita' cala progressivamente fino a
    zero, poi le luci si spengono del tutto in concomitanza con la fine del
    file audio "z". Qualunque tasto fa ripartire l'animazione.
  - Riproduzione di file .wav da SD associati ai tasti alfanumerici:
      Italiano: premendo il tasto A parte /multitronic/a.wav
      English:  premendo il tasto A parte /multitronic/a_eng.wav
      (idem per b..z e 0..9)
      Backspace ferma la riproduzione.
    La riproduzione e' a blocchi (non bloccante), quindi l'animazione continua.
    Formati supportati: WAV PCM 8 o 16 bit, mono o stereo.
    Consigliato: 16 bit mono, 22050 o 44100 Hz.
    La SD deve essere formattata FAT32.
*/

#include "M5Cardputer.h"
#include <SPI.h>
#include <SD.h>

// ---------------------------------------------------------------------------
// Dati del pannello
// ---------------------------------------------------------------------------

#define NUM_SEG      27
#define NUM_FRAMES   12
#define MAX_LIT      12     // lunghezza massima di un fotogramma + terminatore -1

// 0 = red, 1 = orange, 2 = green, 3 = yellow
enum { C_RED = 0, C_ORANGE = 1, C_GREEN = 2, C_YELLOW = 3 };

const uint8_t PALETTE[4][3] = {
  {255,   0,   0},   // red
  {180,  91,  30},   // orange
  {146, 255,   1},   // green
  {255, 255,   0}    // yellow (giallo standard VB6)
};

struct LineDef {
  uint8_t color;
  float x, y;     // punto di partenza (frazione della larghezza / altezza)
  float dx, dy;   // spostamento (frazione della larghezza / altezza)
};

const LineDef LINES[NUM_SEG] = {
  {C_RED,    0.006493506f, 0.05035971f,  0.3668831f,   0.0f},        // 0
  {C_RED,    0.3311688f,   0.1654676f,  -0.1623377f,   0.0f},        // 1
  {C_ORANGE, 0.2207792f,   0.4748201f,   0.0f,         0.4100719f},  // 2
  {C_ORANGE, 0.1038961f,   0.2805755f,  -0.09740259f,  0.0f},        // 3
  {C_RED,    0.1720779f,   0.3884892f,   0.3311688f,   0.0f},        // 4
  {C_RED,    0.1915584f,   0.6043165f,  -0.1103896f,   0.0f},        // 5
  {C_GREEN,  0.1883117f,   0.7266187f,  -0.1038961f,   0.0f},        // 6
  {C_GREEN,  0.1883117f,   0.8489209f,  -0.1785714f,   0.0f},        // 7
  {C_GREEN,  0.3668831f,   0.4964029f,  -0.1071429f,   0.0f},        // 8
  {C_GREEN,  0.3668831f,   0.7410072f,  -0.1071429f,   0.0f},        // 9
  {C_ORANGE, 0.4025974f,   0.03597122f,  0.0f,         0.266187f},   // 10
  {C_ORANGE, 0.4025974f,   0.4604317f,   0.0f,         0.5251799f},  // 11
  {C_GREEN,  0.5487013f,   0.1582734f,  -0.1103896f,   0.0f},        // 12
  {C_GREEN,  0.5454546f,   0.2733813f,  -0.1103896f,   0.0f},        // 13
  {C_GREEN,  0.6396104f,   0.8345324f,  -0.2012987f,   0.0f},        // 14
  {C_GREEN,  0.4318182f,   0.9568346f,   0.2987013f,   0.0f},        // 15
  {C_RED,    0.5779221f,   0.381295f,    0.0f,        -0.3956835f},  // 16
  {C_YELLOW, 0.6136364f,   0.04316547f,  0.1071429f,   0.0f},        // 17
  {C_RED,    0.6753247f,   0.07913669f,  0.0f,         0.323741f},   // 18
  {C_GREEN,  0.7889611f,   0.1582734f,   0.1915584f,   0.0f},        // 19
  {C_YELLOW, 0.7922078f,   0.2589928f,   0.1688312f,   0.0f},        // 20
  {C_YELLOW, 0.7954546f,   0.3956835f,   0.1688312f,   0.0f},        // 21
  {C_GREEN,  0.7922078f,   0.4964029f,   0.1168831f,   0.0f},        // 22
  {C_GREEN,  0.9058442f,   0.618705f,   -0.2597403f,   0.0f},        // 23
  {C_ORANGE, 0.8571429f,   0.676259f,    0.0f,         0.3093525f},  // 24
  {C_RED,    0.8993506f,   0.676259f,    0.0f,         0.3165468f},  // 25
  {C_RED,    0.987013f,    0.2230216f,   0.0f,         0.7625899f}   // 26
};

// Segmenti accesi in ciascun fotogramma (terminati da -1)
const int8_t FRAMES[NUM_FRAMES][MAX_LIT] = {
  { 3, 10, 13,  8, 23, 21, 15, -1},
  { 3, 10, 13, 17,  7,  9, 15, 23, 24, -1},
  { 3, 10, 13, 17, 21,  9, 15, 26, -1},
  { 0,  3, 13, 20, 25, 26, -1},
  { 0,  3, 12, 13, 19, 20, 25, -1},
  { 1,  3,  4,  6,  2, 12, 13, 16, 19, 22, -1},
  { 1,  3,  4,  6,  2, 13, 16, 19, 22, 18, 11, -1},
  { 1,  3,  6, 13, 16, 19, 22, 18, 11, -1},
  { 3, 13, 18, 19, 21, 22, 26, 14, -1},
  { 3, 13,  8, 23, 21, 22, 26, 14, -1},
  { 3, 13, 19, 21, 22, 23,  5,  6, 14, -1},
  { 3, 13, 21, 23,  7, 24, -1}
};

// 0 = fotogrammi in sequenza (come nella lista), 1 = ordine casuale
#define RANDOM_FRAME_ORDER  0

// 1 = animazione ruotata di 90 gradi in senso orario, 0 = orientamento originale
#define ROTATE_90_CW        1

// ---------------------------------------------------------------------------
// Temporizzazione
// ---------------------------------------------------------------------------

// Intervallo tra un fotogramma e il successivo (ms)
#define TICK_FAST    120
#define TICK_SLOW    520

// Durata della scritta della lingua a schermo (ms)
#define LANG_MSG_MS  2000

// Scritta della lingua: dimensioni del riquadro (prima della rotazione) e
// angolo di rotazione in gradi (orario positivo): -90 = 90 gradi antiorario
#define LBL_W             112
#define LBL_H             32
#define LANG_LABEL_ANGLE  90.0f

// Animazione speciale (tasto Z)
#define Z_SLOW_END     0.80f   // frazione della durata dopo cui la velocita' e' zero
                               // e inizia lo spegnimento graduale delle luci
#define Z_FALLBACK_MS  8000    // durata usata se il file "z" non e' disponibile

// Frame rate della dissolvenza
#define FRAME_MS     30

// ---------------------------------------------------------------------------
// Stato
// ---------------------------------------------------------------------------

struct Seg {
  int16_t x1, y1, x2, y2;   // estremi (x1<=x2, y1<=y2)
  uint8_t color;
  uint8_t level;            // luminosita' attuale 0..255
  bool    on;               // stato desiderato
};

Seg seg[NUM_SEG];

int scrW = 240;
int scrH = 135;

M5Canvas canvas(&M5Cardputer.Display);
bool useCanvas = true;

unsigned long lastTick  = 0;
unsigned long lastFrame = 0;
unsigned long tickInterval = TICK_SLOW;
bool fastMode = false;
int currentFrame = -1;

// Lingua: false = Italiano, true = English
bool langEnglish = false;
unsigned long langMsgUntil = 0;   // fino a quando mostrare la scritta della lingua

M5Canvas lblSprite(&M5Cardputer.Display);   // riquadro con il nome della lingua
bool lblOk = false;

// Luminosita' globale (255 = normale, 0 = tutto spento) e blocco dei fotogrammi
uint8_t masterLevel = 255;
bool frozen = false;

// Animazione speciale del tasto Z
enum ZState { Z_IDLE, Z_RUN, Z_OFF };
ZState zState = Z_IDLE;
unsigned long zStart = 0;
unsigned long zDur = 0;

// ---------------------------------------------------------------------------

void buildLayout() {
  for (int i = 0; i < NUM_SEG; i++) {
    const LineDef &L = LINES[i];

#if ROTATE_90_CW
    // Rotazione di 90 gradi in senso orario nello spazio normalizzato (0..1):
    // il punto (x, y) diventa (1 - y, x) e lo spostamento (dx, dy) diventa (-dy, dx).
    // Poi il risultato viene riproporzionato su tutto lo schermo 240x135.
    float nx  = 1.0f - L.y;
    float ny  = L.x;
    float ndx = -L.dy;
    float ndy = L.dx;
#else
    float nx = L.x, ny = L.y, ndx = L.dx, ndy = L.dy;
#endif

    int xa = (int)lroundf(nx * scrW);
    int ya = (int)lroundf(ny * scrH);
    int xb = (int)lroundf((nx + ndx) * scrW);
    int yb = (int)lroundf((ny + ndy) * scrH);

    // nessun segmento obliquo: se per errore ci fosse una componente minore la scarto
    if (abs(xb - xa) >= abs(yb - ya)) yb = ya;
    else                              xb = xa;

    seg[i].x1 = min(xa, xb);
    seg[i].x2 = max(xa, xb);
    seg[i].y1 = min(ya, yb);
    seg[i].y2 = max(ya, yb);

    // tiene il segmento (spessore 2 px + alone) dentro lo schermo
    seg[i].x1 = constrain(seg[i].x1, 1, scrW - 3);
    seg[i].x2 = constrain(seg[i].x2, 1, scrW - 3);
    seg[i].y1 = constrain(seg[i].y1, 1, scrH - 3);
    seg[i].y2 = constrain(seg[i].y2, 1, scrH - 3);

    seg[i].color = L.color;
    seg[i].level = 0;
    seg[i].on = false;
  }
}

// La velocita' e' sempre "lenta"; diventa "veloce" solo durante la
// riproduzione audio (vedi updateSpeed()).

void nextFrame() {
#if RANDOM_FRAME_ORDER
  int f;
  do { f = random(0, NUM_FRAMES); } while (f == currentFrame);
  currentFrame = f;
#else
  currentFrame = (currentFrame + 1) % NUM_FRAMES;
#endif

  for (int i = 0; i < NUM_SEG; i++) seg[i].on = false;
  for (int k = 0; k < MAX_LIT; k++) {
    int8_t s = FRAMES[currentFrame][k];
    if (s < 0) break;
    seg[s].on = true;
  }
}

void stepFade() {
  for (int i = 0; i < NUM_SEG; i++) {
    if (seg[i].on) {
      int v = seg[i].level + (fastMode ? 100 : 70);
      seg[i].level = v > 255 ? 255 : v;
    } else {
      int v = seg[i].level - (fastMode ? 45 : 22);
      seg[i].level = v < 0 ? 0 : v;
    }
  }
}

template <typename GFX>
void drawSegment(GFX &g, const Seg &s) {
  if (s.level == 0 || masterLevel == 0) return;

  float k = (s.level / 255.0f) * (masterLevel / 255.0f);
  const uint8_t *c = PALETTE[s.color];

  uint16_t core = g.color565((uint8_t)(c[0] * k), (uint8_t)(c[1] * k), (uint8_t)(c[2] * k));
  uint16_t glow = g.color565((uint8_t)(c[0] * k * 0.22f),
                             (uint8_t)(c[1] * k * 0.22f),
                             (uint8_t)(c[2] * k * 0.22f));

  int w = (s.x2 - s.x1) + 2;   // spessore 2 px
  int h = (s.y2 - s.y1) + 2;

  g.fillRect(s.x1 - 1, s.y1 - 1, w + 2, h + 2, glow);   // alone tenue
  g.fillRect(s.x1, s.y1, w, h, core);                   // nucleo
}

// Prepara il riquadro con il nome della lingua (da richiamare a ogni cambio lingua)
void renderLangLabel() {
  if (!lblOk) return;
  lblSprite.fillSprite(BLACK);
  lblSprite.drawRoundRect(0, 0, LBL_W, LBL_H, 6, WHITE);
  lblSprite.setTextDatum(middle_center);
  lblSprite.setTextColor(WHITE, BLACK);
  lblSprite.setTextSize(2);
  lblSprite.drawString(langEnglish ? "English" : "Italiano", LBL_W / 2, LBL_H / 2);
}

// Scritta temporanea con la lingua selezionata, al centro dello schermo,
// ruotata di 90 gradi in senso antiorario
template <typename GFX>
void drawLangLabel(GFX &g) {
  if ((long)(langMsgUntil - millis()) <= 0) return;

  if (lblOk) {
    lblSprite.pushRotateZoom(&g, scrW / 2.0f, scrH / 2.0f, LANG_LABEL_ANGLE, 1.0f, 1.0f);
    return;
  }

  // ripiego (memoria insufficiente): scritta non ruotata
  const char *txt = langEnglish ? "English" : "Italiano";
  const int w = 150, h = 36;
  int x = (scrW - w) / 2;
  int y = (scrH - h) / 2;

  g.fillRoundRect(x, y, w, h, 6, BLACK);
  g.drawRoundRect(x, y, w, h, 6, WHITE);
  g.setTextDatum(middle_center);
  g.setTextColor(WHITE, BLACK);
  g.setTextSize(2);
  g.drawString(txt, scrW / 2, scrH / 2);
}

void drawDisplay() {
  if (useCanvas) {
    canvas.fillSprite(BLACK);
    for (int i = 0; i < NUM_SEG; i++) drawSegment(canvas, seg[i]);
    drawLangLabel(canvas);
    canvas.pushSprite(0, 0);
  } else {
    M5Cardputer.Display.startWrite();
    M5Cardputer.Display.fillScreen(BLACK);
    for (int i = 0; i < NUM_SEG; i++) drawSegment(M5Cardputer.Display, seg[i]);
    drawLangLabel(M5Cardputer.Display);
    M5Cardputer.Display.endWrite();
  }
}

// ---------------------------------------------------------------------------
// Audio: riproduzione WAV da SD, non bloccante
// ---------------------------------------------------------------------------

// Pin SD del Cardputer
#define SD_SCK    40
#define SD_MISO   39
#define SD_MOSI   14
#define SD_CS     12

#define WAV_DIR           "/multitronic"
#define AUDIO_CH          0
#define AUDIO_VOLUME      200        // volume iniziale 0..255
#define VOLUME_STEP       16         // variazione per ogni pressione di freccia su/giu'
#define AUDIO_NUM_BUFS    3
#define AUDIO_BUF_BYTES   8192       // dimensione di ogni blocco audio

bool sdOk = false;
bool audioOk = false;
bool playing = false;

File     wavFile;
uint8_t *audioBuf[AUDIO_NUM_BUFS] = {nullptr, nullptr, nullptr};
int      bufIdx = 0;
uint32_t dataRemaining = 0;
uint32_t wavRate = 44100;
uint16_t wavChannels = 1;
uint16_t wavBits = 16;
uint16_t wavBlockAlign = 2;
uint32_t wavDurationMs = 0;          // durata del file in riproduzione (ms)
uint8_t  audioVolume = AUDIO_VOLUME;

void changeVolume(int delta) {
  int v = (int)audioVolume + delta;
  if (v < 0) v = 0;
  if (v > 255) v = 255;
  audioVolume = (uint8_t)v;
  if (audioOk) M5Cardputer.Speaker.setVolume(audioVolume);
}

static uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Legge l'intestazione WAV e posiziona il file all'inizio dei dati audio
bool parseWavHeader() {
  uint8_t h[12];
  if (wavFile.read(h, 12) != 12) return false;
  if (memcmp(h, "RIFF", 4) != 0 || memcmp(h + 8, "WAVE", 4) != 0) return false;

  bool gotFmt = false;
  while (wavFile.available()) {
    uint8_t ch[8];
    if (wavFile.read(ch, 8) != 8) return false;
    uint32_t sz = rd32(ch + 4);

    if (memcmp(ch, "fmt ", 4) == 0) {
      uint8_t f[16];
      if (sz < 16 || wavFile.read(f, 16) != 16) return false;
      uint16_t fmt = rd16(f);
      wavChannels = rd16(f + 2);
      wavRate     = rd32(f + 4);
      wavBits     = rd16(f + 14);
      if ((fmt != 1 && fmt != 0xFFFE) ||
          (wavChannels < 1 || wavChannels > 2) ||
          (wavBits != 8 && wavBits != 16)) return false;
      wavBlockAlign = wavChannels * (wavBits / 8);
      uint32_t skip = (sz - 16) + (sz & 1);
      if (skip) wavFile.seek(wavFile.position() + skip);
      gotFmt = true;
    } else if (memcmp(ch, "data", 4) == 0) {
      if (!gotFmt) return false;
      uint32_t avail = wavFile.size() - wavFile.position();
      dataRemaining = (sz > avail) ? avail : sz;
      return dataRemaining >= wavBlockAlign;
    } else {
      wavFile.seek(wavFile.position() + sz + (sz & 1));
    }
  }
  return false;
}

void stopWav() {
  if (audioOk) M5Cardputer.Speaker.stop(AUDIO_CH);
  if (wavFile) wavFile.close();
  playing = false;
  dataRemaining = 0;
}

// Da chiamare spesso: accoda nuovi blocchi finche' la coda audio non e' piena
void audioPump() {
  if (!playing) return;

  while (dataRemaining > 0 && M5Cardputer.Speaker.isPlaying(AUDIO_CH) != 2) {
    size_t want = (dataRemaining < AUDIO_BUF_BYTES) ? dataRemaining : AUDIO_BUF_BYTES;
    want -= want % wavBlockAlign;
    if (want == 0) { dataRemaining = 0; break; }

    size_t got = wavFile.read(audioBuf[bufIdx], want);
    got -= got % wavBlockAlign;
    if (got == 0) { dataRemaining = 0; break; }
    dataRemaining = (got >= dataRemaining) ? 0 : (dataRemaining - got);

    bool stereo = (wavChannels == 2);
    if (wavBits == 16) {
      M5Cardputer.Speaker.playRaw((const int16_t *)audioBuf[bufIdx], got / 2,
                                  wavRate, stereo, 1, AUDIO_CH, false);
    } else {
      M5Cardputer.Speaker.playRaw((const uint8_t *)audioBuf[bufIdx], got,
                                  wavRate, stereo, 1, AUDIO_CH, false);
    }
    bufIdx = (bufIdx + 1) % AUDIO_NUM_BUFS;
  }

  // fine file: tutto accodato e coda svuotata
  if (dataRemaining == 0 && M5Cardputer.Speaker.isPlaying(AUDIO_CH) == 0) {
    stopWav();
  }
}

bool startWav(char key) {
  if (!sdOk || !audioOk) return false;
  stopWav();

  char path[48];
  // Italiano: /multitronic/a.wav    English: /multitronic/a_eng.wav
  snprintf(path, sizeof(path), "%s/%c%s.wav", WAV_DIR, key, langEnglish ? "_eng" : "");
  wavFile = SD.open(path, FILE_READ);
  if (!wavFile) return false;
  if (!parseWavHeader()) { wavFile.close(); return false; }

  wavDurationMs = (uint32_t)(((uint64_t)dataRemaining * 1000ULL) /
                             ((uint64_t)wavRate * wavBlockAlign));

  bufIdx = 0;
  playing = true;
  audioPump();
  return true;
}

// Riporta l'animazione al funzionamento normale (da qualunque stato)
void restartAnimation() {
  for (int i = 0; i < NUM_SEG; i++) { seg[i].level = 0; seg[i].on = false; }
  zState = Z_IDLE;
  masterLevel = 255;
  frozen = false;
  lastTick = millis();
  nextFrame();
}

// Avvia l'animazione speciale del tasto Z insieme al file audio "z"
void startSpecial() {
  bool ok = startWav('z');
  zDur = ok ? wavDurationMs : Z_FALLBACK_MS;
  if (zDur < 1500) zDur = 1500;
  zStart = millis();
  zState = Z_RUN;
  masterLevel = 255;
  frozen = false;
}

// Velocita' animazione:
//  - normale: lenta sempre, veloce solo durante la riproduzione audio
//  - speciale (Z): parte veloce, rallenta fino a zero, poi spegnimento graduale
//    che termina insieme al file audio
void updateSpeed() {
  if (zState == Z_IDLE) {
    fastMode = playing;
    tickInterval = fastMode ? TICK_FAST : TICK_SLOW;
    return;
  }

  if (zState == Z_OFF) {          // tutto spento, in attesa di un tasto
    frozen = true;
    masterLevel = 0;
    return;
  }

  // Z_RUN: avanzamento in base al tempo trascorso
  float p = (float)(millis() - zStart) / (float)zDur;

  if (p >= 1.0f) {                // fine del file: spegnimento completo
    zState = Z_OFF;
    masterLevel = 0;
    frozen = true;
    return;
  }

  if (p >= Z_SLOW_END) {          // velocita' zero: le luci si spengono gradualmente
    frozen = true;
    fastMode = false;
    float f = 1.0f - (p - Z_SLOW_END) / (1.0f - Z_SLOW_END);
    masterLevel = (uint8_t)(255.0f * f);
    return;
  }

  float sp = 1.0f - p / Z_SLOW_END;   // 1 -> 0: velocita' relativa
  fastMode = (sp > 0.5f);
  if (sp < 0.04f) {               // praticamente ferma
    frozen = true;
    return;
  }
  frozen = false;
  tickInterval = (unsigned long)(TICK_FAST / sp);
}

bool optPrev = false;   // per rilevare la sola pressione (fronte di salita) di OPT

void handleKeys() {
  if (!M5Cardputer.Keyboard.isChange()) return;

  Keyboard_Class::KeysState st = M5Cardputer.Keyboard.keysState();
  bool pressed = M5Cardputer.Keyboard.isPressed();

  // Tasto OPT: cambia lingua Italiano <-> English
  bool optNow = pressed && st.opt;
  if (optNow && !optPrev) {
    langEnglish = !langEnglish;
    langMsgUntil = millis() + LANG_MSG_MS;
    renderLangLabel();
  }
  optPrev = optNow;

  if (!pressed) return;

  // Dopo lo spegnimento (tasto Z), qualunque tasto fa ripartire l'animazione
  if (zState == Z_OFF) restartAnimation();

  if (optNow) return;

  // Freccia su / giu': volume + / -
  // (sul Cardputer sono i tasti ; e . , anche con Fn premuto)
  bool volKey = false;
  for (char c : st.word) {
    if (c == ';')      { changeVolume(+VOLUME_STEP); volKey = true; }
    else if (c == '.') { changeVolume(-VOLUME_STEP); volKey = true; }
  }
  if (volKey) return;

  if (st.del) {            // Backspace: ferma la riproduzione
    stopWav();
    if (zState == Z_RUN) restartAnimation();
    return;
  }
  if (st.fn) return;       // Fn + altro tasto: nessuna azione audio

  for (char c : st.word) {
    c = (char)tolower((unsigned char)c);
    if (isalnum((unsigned char)c)) {
      if (zState == Z_RUN) restartAnimation();   // un nuovo tasto interrompe l'animazione speciale
      if (c == 'z') startSpecial();
      else          startWav(c);
      break;               // un solo file per pressione
    }
  }
}

void audioSetup() {
  // SD
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  sdOk = SD.begin(SD_CS, SPI, 25000000);

  // buffer audio
  audioOk = true;
  for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
    audioBuf[i] = (uint8_t *)malloc(AUDIO_BUF_BYTES);
    if (!audioBuf[i]) audioOk = false;
  }

  // altoparlante
  if (audioOk) {
    M5Cardputer.Speaker.setVolume(audioVolume);
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);

  // orientamento orizzontale: 240 x 135
  M5Cardputer.Display.setRotation(1);
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) {
    M5Cardputer.Display.setRotation(3);
  }
  M5Cardputer.Display.setBrightness(180);
  M5Cardputer.Display.fillScreen(BLACK);

  scrW = M5Cardputer.Display.width();    // 240
  scrH = M5Cardputer.Display.height();   // 135

  // buffer a schermo intero; se la memoria non basta usa 8 bit, poi disegno diretto
  canvas.setColorDepth(16);
  if (!canvas.createSprite(scrW, scrH)) {
    canvas.setColorDepth(8);
    if (!canvas.createSprite(scrW, scrH)) useCanvas = false;
  }

  audioSetup();

  // riquadro della lingua (ruotato al momento del disegno)
  lblSprite.setColorDepth(16);
  lblOk = (lblSprite.createSprite(LBL_W, LBL_H) != nullptr);
  renderLangLabel();

  randomSeed(esp_random());
  buildLayout();
  updateSpeed();
  nextFrame();
  drawDisplay();
}

void loop() {
  M5Cardputer.update();
  handleKeys();
  audioPump();

  unsigned long now = millis();

  updateSpeed();

  if (!frozen && now - lastTick >= tickInterval) {
    lastTick = now;
    nextFrame();
  }

  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    stepFade();
    audioPump();      // alimenta l'audio prima del disegno
    drawDisplay();
    audioPump();      // e subito dopo
  }
}
