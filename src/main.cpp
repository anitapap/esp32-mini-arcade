// =========================================================
//  MINI ARCADE v2  -  GEIA SOU GEORGE!
//  ESP32 + TFT 320x240 (TFT_eSPI) + NS4168 (I2S)
// =========================================================
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <driver/i2s.h>
#include <Preferences.h>

TFT_eSPI    tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);
Preferences prefs;

// --- KOYMPIA ---
#define BTN_UP     35   // PANW
#define BTN_DOWN   17   // KATW (TX2)
#define BTN_LEFT   34   // ARISTERA
#define BTN_RIGHT  21   // DEXIA
#define BTN_A      16   // EPILOGH / PHDHMA (RX2)
#define BTN_B      32   // MENU (megalo)
#define BTN_PAUSE  33   // PAUSE / START (megalo)
#define BTN_A2     13   // extra A (an yparxei)

// --- I2S AUDIO (NS4168) ---
#define I2S_BCLK   26
#define I2S_LRC    25
#define I2S_DIN    22
#define SAMPLE_RATE 16000
#define ABUF        128

#define FRAME_MS 33

constexpr uint16_t C565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

volatile int  volumeLevel  = 2;
volatile bool musicEnabled = true;
uint32_t hiScore[6] = {0, 0, 0, 0, 0, 0};

const char* GAME_TITLES[6] = {"SNAKE", "BREAKOUT", "TETRIS", "JUMPER", "BIRDY", "CHICKEN"};
const uint16_t GAME_COLORS[6] = {
  C565(60, 230, 90), C565(255, 150, 30), C565(0, 220, 255),
  C565(255, 60, 200), C565(255, 220, 40), C565(255, 80, 80)
};

// =========================================================
//  AUDIO
// =========================================================
enum SfxType : uint8_t { SFX_SQR, SFX_COIN, SFX_NOISE, SFX_ARP, SFX_TRI };
struct SfxCmd { uint8_t type; uint16_t f1, f2, ms; };
QueueHandle_t sfxQ = nullptr, musQ = nullptr;

struct Tone { uint8_t n; uint8_t len; };
struct Song {
  const Tone* lead; uint16_t leadN;
  const Tone* bass; uint16_t bassN;
  const uint8_t* drums; uint8_t drumN;
  uint16_t stepMs; bool loop;
};

enum : uint8_t {
  RST = 0,
  nE2 = 40, nF2 = 41, nG2 = 43, nA2 = 45, nB2 = 47,
  nC3 = 48, nD3 = 50, nE3 = 52, nF3 = 53, nG3 = 55, nA3 = 57, nB3 = 59,
  nC4 = 60, nD4 = 62, nE4 = 64, nF4 = 65, nG4 = 67, nA4 = 69, nAs4 = 70, nB4 = 71,
  nC5 = 72, nD5 = 74, nE5 = 76, nF5 = 77, nFs5 = 78, nG5 = 79, nA5 = 81, nB5 = 83,
  nC6 = 84, nD6 = 86, nE6 = 88, nG6 = 91
};
#define OCT8(n) {n,2},{(uint8_t)((n)+12),2},{n,2},{(uint8_t)((n)+12),2},{n,2},{(uint8_t)((n)+12),2},{n,2},{(uint8_t)((n)+12),2}
#define LEN(a) (sizeof(a) / sizeof(a[0]))

const Tone L_INTRO[] = {{nC5,2},{nE5,2},{nG5,2},{nC6,3},{RST,1},{nG5,2},{nC6,6},{RST,2}};
const Tone B_INTRO[] = {{nC3,6},{nG3,4},{nC4,8},{RST,2}};
const Tone L_MENU[] = {
  {nE5,2},{nG5,2},{nC6,4},{nB5,2},{nG5,2},{nE5,4},
  {nC5,2},{nE5,2},{nA5,4},{nG5,2},{nE5,2},{nC5,4},
  {nF5,2},{nA5,2},{nC6,4},{nA5,2},{nF5,2},{nA5,4},
  {nG5,4},{nB5,2},{nD6,2},{nB5,4},{nG5,2},{RST,2}
};
const Tone B_MENU[] = { OCT8(nC3), OCT8(nA2), OCT8(nF3), OCT8(nG3) };
const Tone L_TETRIS[] = {
  {nE5,4},{nB4,2},{nC5,2},{nD5,4},{nC5,2},{nB4,2},
  {nA4,4},{nA4,2},{nC5,2},{nE5,4},{nD5,2},{nC5,2},
  {nB4,6},{nC5,2},{nD5,4},{nE5,4},
  {nC5,4},{nA4,4},{nA4,4},{RST,4},
  {RST,2},{nD5,4},{nF5,2},{nA5,4},{nG5,2},{nF5,2},
  {nE5,6},{nC5,2},{nE5,4},{nD5,2},{nC5,2},
  {nB4,4},{nB4,2},{nC5,2},{nD5,4},{nE5,4},
  {nC5,4},{nA4,4},{nA4,4},{RST,4}
};
const Tone B_TETRIS[] = { OCT8(nE3), OCT8(nA2), OCT8(nE3), OCT8(nA2), OCT8(nD3), OCT8(nC3), OCT8(nE3), OCT8(nA2) };
const Tone L_ACTION[] = {
  {nA4,2},{nC5,2},{nE5,2},{nA5,2},{nG5,2},{nE5,2},{nC5,2},{nE5,2},
  {nF5,2},{nA5,2},{nC6,2},{nA5,2},{nG5,2},{nF5,2},{nE5,2},{nC5,2},
  {nE5,2},{nG5,2},{nC6,2},{nG5,2},{nE5,4},{nD5,2},{nE5,2},
  {nD5,2},{nG5,2},{nB5,2},{nD6,2},{nB5,4},{RST,4},
  {nA5,4},{nG5,2},{nE5,2},{nA5,4},{nC6,4},
  {nA5,4},{nF5,2},{nC5,2},{nF5,4},{nA5,4},
  {nG5,4},{nE5,2},{nC5,2},{nE5,2},{nG5,2},{nC6,4},
  {nB5,2},{nA5,2},{nG5,2},{nD5,2},{nG5,8}
};
const Tone B_ACTION[] = { OCT8(nA2), OCT8(nF3), OCT8(nC3), OCT8(nG3), OCT8(nA2), OCT8(nF3), OCT8(nC3), OCT8(nG3) };
const Tone L_BIRDY[] = {
  {nG5,2},{RST,2},{nB5,2},{RST,2},{nD6,2},{nB5,2},{nG5,4},
  {nA5,2},{RST,2},{nC6,2},{RST,2},{nE6,2},{nC6,2},{nA5,4},
  {nB5,2},{nD6,2},{nG5,2},{nB5,2},{nA5,2},{nFs5,2},{nD5,4},
  {nG5,4},{nD5,2},{nB4,2},{nG4,4},{RST,4}
};
const Tone B_BIRDY[] = { OCT8(nG3), OCT8(nA2), OCT8(nD3), OCT8(nG3) };
const Tone L_GAMEOVER[] = {{nC5,3},{nB4,3},{nAs4,3},{nA4,8},{RST,2}};
const Tone B_GAMEOVER[] = {{nF3,6},{nE3,3},{nD3,8},{RST,2}};
const Tone L_WIN[] = {{nC5,2},{nE5,2},{nG5,2},{nC6,2},{nE6,2},{nG6,6}};
const Tone B_WIN[] = {{nC3,8},{nG3,4},{nC4,4}};
const uint8_t D_MENU[16] = {1,0,0,0, 3,0,0,0, 2,0,0,0, 3,0,3,0};
const uint8_t D_MAIN[16] = {1,0,3,0, 2,0,3,0, 1,0,3,1, 2,0,3,3};
const uint8_t D_FAST[16] = {1,0,3,0, 2,0,3,3, 1,1,3,0, 2,0,3,2};

enum { SONG_INTRO, SONG_MENU, SONG_TETRIS, SONG_ACTION, SONG_BIRDY, SONG_GAMEOVER, SONG_WIN, SONG_COUNT };
const Song SONGS[SONG_COUNT] = {
  { L_INTRO,    LEN(L_INTRO),    B_INTRO,    LEN(B_INTRO),    nullptr, 0,  70,  false },
  { L_MENU,     LEN(L_MENU),     B_MENU,     LEN(B_MENU),     D_MENU,  16, 115, true  },
  { L_TETRIS,   LEN(L_TETRIS),   B_TETRIS,   LEN(B_TETRIS),   D_MAIN,  16, 95,  true  },
  { L_ACTION,   LEN(L_ACTION),   B_ACTION,   LEN(B_ACTION),   D_FAST,  16, 80,  true  },
  { L_BIRDY,    LEN(L_BIRDY),    B_BIRDY,    LEN(B_BIRDY),    D_MAIN,  16, 95,  true  },
  { L_GAMEOVER, LEN(L_GAMEOVER), B_GAMEOVER, LEN(B_GAMEOVER), nullptr, 0,  110, false },
  { L_WIN,      LEN(L_WIN),      B_WIN,      LEN(B_WIN),      nullptr, 0,  65,  false }
};

void sfx(uint8_t type, uint16_t f1, uint16_t f2, uint16_t ms) {
  if (volumeLevel == 0 || !sfxQ) return;
  SfxCmd c = {type, f1, f2, ms};
  xQueueSend(sfxQ, &c, 0);
}
void playSong(int id) { if (musQ) xQueueOverwrite(musQ, &id); }
void sndMove()   { sfx(SFX_TRI, 330, 380, 25); }
void sndSelect() { sfx(SFX_SQR, 520, 780, 45); }
void sndCoin()   { sfx(SFX_COIN, 988, 1319, 140); }
void sndJump()   { sfx(SFX_SQR, 300, 820, 110); }
void sndHop()    { sfx(SFX_SQR, 520, 760, 35); }
void sndBoom()   { sfx(SFX_NOISE, 2500, 80, 450); }
void sndPower()  { sfx(SFX_ARP, 523, 1046, 320); }
void sndSplash() { sfx(SFX_NOISE, 3000, 800, 280); }

uint32_t noteInc[128];
int8_t   sineTab[256];
#define ECHO_LEN 4096
#define ECHO_TAP 2600
int16_t echoBuf[ECHO_LEN];
// ENTASH: an einai akoma dynata, mikrune autes tis times
const float MASTER_GAIN[7] = {0, 250, 500, 800, 1150, 1550, 2000};

static inline float pulseW(uint32_t ph, uint32_t duty) { return ph < duty ? 1.0f : -1.0f; }
static inline float triW(uint32_t ph) {
  int32_t v = (int32_t)(ph >> 16);
  return (v < 32768) ? (v / 16384.0f - 1.0f) : (3.0f - v / 16384.0f);
}

void audioTask(void*) {
  static int16_t out[ABUF];
  const float kHz = 4294967296.0f / SAMPLE_RATE;
  const Song* song = nullptr;
  int li = 0, bi = 0, lRem = 0, bRem = 0;
  uint32_t stepPos = 0, stepLen = 1, stepNum = 0;
  uint32_t lPh = 0, lInc = 0, lBase = 0, lAge = 0; float lEnv = 0; bool lGate = false; uint8_t vib = 0;
  uint32_t bPh = 0, bInc = 0; float bEnv = 0; bool bGate = false;
  uint32_t kPh = 0; float kEnv = 0, kFreq = 0;
  float nEnv = 0, nDec = 0.999f, nAmp = 1.0f; uint16_t lfsr = 0xACE1;
  bool sOn = false; uint8_t sType = 0;
  uint32_t sPos = 0, sLen = 1, sPh = 0, sInc = 0, sHold = 1, sCnt = 0;
  float sF1 = 0, sF2 = 0, duck = 1.0f, lp = 0.0f; uint16_t sLfsr = 0x1234;
  int eIdx = 0;

  auto seqStep = [&]() {
    if (lRem <= 0) {
      if (li >= song->leadN) {
        if (!song->loop) { song = nullptr; lGate = bGate = false; return; }
        li = 0;
      }
      const Tone& t = song->lead[li++];
      lRem = t.len;
      if (t.n) { lBase = noteInc[t.n]; lEnv = 1.0f; lGate = true; lAge = 0; }
      else lGate = false;
    }
    lRem--;
    if (song->bassN) {
      if (bRem <= 0) {
        if (bi >= song->bassN) bi = 0;
        const Tone& t = song->bass[bi++];
        bRem = t.len;
        if (t.n) { bInc = noteInc[t.n]; bEnv = 1.0f; bGate = true; }
        else bGate = false;
      }
      bRem--;
    }
    if (song->drumN) {
      uint8_t d = song->drums[stepNum % song->drumN];
      if (d == 1)      { kEnv = 1.0f; kFreq = 170.0f; kPh = 0; }
      else if (d == 2) { nEnv = 1.0f; nDec = 0.9988f; nAmp = 0.5f; }
      else if (d == 3) { nEnv = 1.0f; nDec = 0.995f;  nAmp = 0.18f; }
    }
    stepNum++;
  };

  for (;;) {
    int req;
    if (xQueueReceive(musQ, &req, 0) == pdTRUE) {
      song = (req >= 0 && req < SONG_COUNT) ? &SONGS[req] : nullptr;
      li = bi = lRem = bRem = 0; stepPos = 0; stepNum = 0;
      lGate = bGate = false;
      if (song) stepLen = (uint32_t)SAMPLE_RATE * song->stepMs / 1000;
    }
    SfxCmd c;
    while (xQueueReceive(sfxQ, &c, 0) == pdTRUE) {
      sOn = true; sType = c.type; sPos = 0; sPh = 0; sCnt = 0;
      sLen = (uint32_t)SAMPLE_RATE * c.ms / 1000; if (sLen < 1) sLen = 1;
      sF1 = c.f1; sF2 = c.f2;
    }
    int vol = volumeLevel; if (vol < 0) vol = 0; if (vol > 6) vol = 6;
    float gain = MASTER_GAIN[vol];
    bool mus = musicEnabled;

    if (sOn) {
      float p = (float)sPos / sLen;
      float f = sF1 + (sF2 - sF1) * p;
      if (sType == SFX_COIN) f = (p < 0.3f) ? sF1 : sF2;
      else if (sType == SFX_ARP) {
        static const float AR[3] = {1.0f, 1.26f, 1.5f};
        f *= AR[(sPos / (SAMPLE_RATE / 22)) % 3];
      }
      sInc = (uint32_t)(f * kHz);
      sHold = (uint32_t)(SAMPLE_RATE / (f < 40.0f ? 40.0f : f));
      if (sHold < 1) sHold = 1;
    }
    if (lGate && lAge > SAMPLE_RATE / 6) {
      vib += 11;
      lInc = lBase + (int32_t)(lBase >> 8) * sineTab[vib] / 127;
    } else lInc = lBase;

    for (int i = 0; i < ABUF; i++) {
      if (song) {
        if (stepPos == 0) seqStep();
        if (++stepPos >= stepLen) stepPos = 0;
      }
      lAge++;
      if (lGate) lEnv = 0.5f + (lEnv - 0.5f) * 0.99983f; else lEnv *= 0.9965f;
      float lead = 0;
      if (lEnv > 0.002f) { lead = (pulseW(lPh, 0x60000000u) * 0.5f + triW(lPh) * 0.5f) * lEnv; lPh += lInc; }
      float echo = echoBuf[(eIdx - ECHO_TAP) & (ECHO_LEN - 1)] * (1.0f / 32767.0f);
      echoBuf[eIdx] = (int16_t)((lead + echo * 0.35f) * 16000.0f);
      eIdx = (eIdx + 1) & (ECHO_LEN - 1);
      lead += echo * 0.3f;
      if (bGate) bEnv = 0.35f + (bEnv - 0.35f) * 0.99965f; else bEnv *= 0.996f;
      float bass = 0;
      if (bEnv > 0.002f) { bass = (pulseW(bPh, 0x80000000u) * 0.5f + triW(bPh) * 0.5f) * bEnv; bPh += bInc; }
      float drum = 0;
      if (kEnv > 0.002f) {
        kPh += (uint32_t)(kFreq * kHz);
        drum += triW(kPh) * kEnv;
        kFreq *= 0.99935f; if (kFreq < 45.0f) kFreq = 45.0f;
        kEnv *= 0.9991f;
      }
      if (nEnv > 0.002f) {
        lfsr = (lfsr >> 1) ^ ((lfsr & 1u) ? 0xB400u : 0u);
        drum += ((lfsr & 1u) ? 1.0f : -1.0f) * nEnv * nAmp;
        nEnv *= nDec;
      }
      float fx = 0;
      if (sOn) {
        float p = (float)sPos / sLen;
        float env = (sType == SFX_COIN) ? (p < 0.3f ? 1.0f : 1.0f - (p - 0.3f) / 0.7f) : (1.0f - p);
        if (sPos < 40) env *= sPos / 40.0f;
        float w;
        if (sType == SFX_NOISE) {
          if (++sCnt >= sHold) { sCnt = 0; sLfsr = (sLfsr >> 1) ^ ((sLfsr & 1u) ? 0xB400u : 0u); }
          w = ((sLfsr & 1u) ? 1.0f : -1.0f) * 0.6f;
        } else if (sType == SFX_TRI) { w = triW(sPh); sPh += sInc; }
        else { w = pulseW(sPh, 0x80000000u) * 0.7f; sPh += sInc; }
        fx = w * env;
        if (++sPos >= sLen) sOn = false;
      }
      duck += ((sOn ? 0.55f : 1.0f) - duck) * 0.003f;
      float x = (mus ? (lead * 0.26f + bass * 0.24f + drum * 0.22f) : 0.0f) * duck + fx * 0.35f;
      if (x > 1.0f) x = 1.0f; else if (x < -1.0f) x = -1.0f;
      x = 1.5f * x - 0.5f * x * x * x;
      lp += (x - lp) * 0.5f;
      out[i] = (int16_t)(lp * gain);
    }
    size_t written;
    i2s_write(I2S_NUM_0, out, sizeof(out), &written, portMAX_DELAY);
  }
}

void audioInit() {
  for (int n = 0; n < 128; n++) {
    double f = 440.0 * pow(2.0, (n - 69) / 12.0);
    noteInc[n] = (uint32_t)(f * 4294967296.0 / SAMPLE_RATE);
  }
  for (int i = 0; i < 256; i++) sineTab[i] = (int8_t)(127.0 * sin(i * 2.0 * PI / 256.0));
  sfxQ = xQueueCreate(8, sizeof(SfxCmd));
  musQ = xQueueCreate(1, sizeof(int));
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = 0,
    .dma_buf_count = 6,
    .dma_buf_len = 128,
    .use_apll = false,
    .tx_desc_auto_clear = true
  };
  i2s_pin_config_t pins = {
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_DIN,
    .data_in_num = -1
  };
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
  i2s_zero_dma_buffer(I2S_NUM_0);
  xTaskCreatePinnedToCore(audioTask, "audio", 6144, NULL, 3, NULL, 0);
}

// =========================================================
//  BUTTONS (stathera pins, aytomath anixneysh HIGH/LOW)
// =========================================================
enum { B_UP = 0, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_START, B_PAUSE, NBTN };
const int BTN_PINS[NBTN] = {BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_A, BTN_B, BTN_A2, BTN_PAUSE};
uint8_t btnOnLevel[NBTN];
bool btnState[NBTN] = {false}, btnPrev[NBTN] = {false};
uint32_t btnT[NBTN] = {0}, repT[NBTN] = {0};

uint8_t btnMode[NBTN] = {0};   // 0 = stathero, 1 = elegxos kai pros GND kai pros VCC
void initButtons() {
  for (int i = 0; i < NBTN; i++) {
    int p = BTN_PINS[i];
    btnMode[i] = 0;
    if (p < 0) continue;
    if (p == 13 || p == 15) { pinMode(p, INPUT_PULLUP); btnOnLevel[i] = LOW; continue; }
    if (p >= 34) {   // GPIO 34-39 den exoun esoterikes antistaseis
      pinMode(p, INPUT); delay(5);
      int hi = 0;
      for (int s = 0; s < 20; s++) { hi += digitalRead(p); delay(2); }
      btnOnLevel[i] = (hi >= 10) ? LOW : HIGH;
      continue;
    }
    pinMode(p, INPUT_PULLUP);   delay(5); int pu = digitalRead(p);
    pinMode(p, INPUT_PULLDOWN); delay(5); int pd = digitalRead(p);
    if (pu == 1 && pd == 0) {
      btnMode[i] = 1;                  // eleythero pin: elegxoume kai tis dyo plevres
    } else {
      pinMode(p, INPUT);
      btnOnLevel[i] = pu ? LOW : HIGH;
    }
  }
}
bool readBtn(int i) {
  int p = BTN_PINS[i];
  if (p < 0) return false;
  if (btnMode[i] == 1) {
    pinMode(p, INPUT_PULLUP);   delayMicroseconds(25);
    bool toGnd = (digitalRead(p) == LOW);
    pinMode(p, INPUT_PULLDOWN); delayMicroseconds(25);
    bool toVcc = (digitalRead(p) == HIGH);
    return toGnd || toVcc;
  }
  return digitalRead(p) == btnOnLevel[i];
}
void updateButtons() {
  uint32_t now = millis();
  bool st[NBTN];
  for (int i = 0; i < NBTN; i++) st[i] = readBtn(i);
  st[B_A] = st[B_A] || st[B_START];
  for (int i = 0; i < NBTN; i++) {
    btnPrev[i] = btnState[i];
    btnState[i] = st[i];
    if (btnState[i] && !btnPrev[i]) { btnT[i] = now; repT[i] = now; }
  }
}
bool pressed(int i)  { return btnState[i] && !btnPrev[i]; }
bool released(int i) { return !btnState[i] && btnPrev[i]; }
bool held(int i)     { return btnState[i]; }
bool repeatPress(int i, uint32_t first = 170, uint32_t rate = 50) {
  if (pressed(i)) return true;
  uint32_t now = millis();
  if (held(i) && now - btnT[i] > first && now - repT[i] >= rate) { repT[i] = now; return true; }
  return false;
}

// =========================================================
//  GFX HELPERS
// =========================================================
uint16_t lerp565(uint16_t a, uint16_t b, int t) {
  if (t < 0) t = 0;
  if (t > 255) t = 255;
  int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
  int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (br - ar) * t / 255) << 11) | ((ag + (bg - ag) * t / 255) << 5) | (ab + (bb - ab) * t / 255));
}
uint16_t wheel(uint8_t p) {
  if (p < 85) return C565(255 - p * 3, p * 3, 0);
  if (p < 170) { p -= 85; return C565(0, 255 - p * 3, p * 3); }
  p -= 170; return C565(p * 3, 0, 255 - p * 3);
}
float pmod(float a, float m) { float r = fmodf(a, m); return r < 0 ? r + m : r; }
float easeOutBack(float x) { const float c1 = 1.70158f, c3 = c1 + 1.0f; float y = x - 1.0f; return 1.0f + c3 * y * y * y + c1 * y * y; }

void vGrad(int x, int y, int w, int h, uint16_t c0, uint16_t c1) {
  for (int i = 0; i < h; i++) spr.drawFastHLine(x, y + i, w, lerp565(c0, c1, h > 1 ? i * 255 / (h - 1) : 0));
}
void txt(const char* s, int x, int y, int font, uint16_t col, uint8_t datum = MC_DATUM) {
  spr.setTextDatum(datum); spr.setTextColor(col); spr.drawString(s, x, y, font);
}
void txtShadow(const char* s, int x, int y, int font, uint16_t col, uint8_t datum = MC_DATUM, uint16_t sh = TFT_BLACK, int off = 2) {
  spr.setTextDatum(datum);
  spr.setTextColor(sh);  spr.drawString(s, x + off, y + off, font);
  spr.setTextColor(col); spr.drawString(s, x, y, font);
}
void txtGlow(const char* s, int x, int y, int font, uint16_t col, uint16_t glow, uint8_t datum = MC_DATUM) {
  spr.setTextDatum(datum); spr.setTextColor(glow);
  spr.drawString(s, x - 1, y, font); spr.drawString(s, x + 1, y, font);
  spr.drawString(s, x, y - 1, font); spr.drawString(s, x, y + 1, font);
  spr.setTextColor(col); spr.drawString(s, x, y, font);
}

int shakeT = 0;
uint32_t frameT0 = 0;
void frameBegin() { frameT0 = millis(); }
void frameEnd() {
  int ox = 0, oy = 0;
  if (shakeT > 0) { ox = random(-3, 4); oy = random(-3, 4); shakeT--; }
  spr.pushSprite(ox, oy);
  int32_t wait = FRAME_MS - (int32_t)(millis() - frameT0);
  delay(wait > 0 ? wait : 1);
}

struct Star { float x, y, s; uint16_t c; };
Star stars[50];
void initStars() {
  for (auto& s : stars) {
    s.x = random(0, 320); s.y = random(0, 240); s.s = random(2, 30) / 10.0f;
    s.c = s.s > 2.0f ? TFT_WHITE : (s.s > 1.0f ? C565(150, 150, 190) : C565(80, 80, 120));
  }
}
void drawStars(float spd) {
  for (auto& s : stars) {
    s.x -= s.s * spd;
    if (s.x < 0) { s.x += 320; s.y = random(0, 240); }
    spr.drawPixel((int)s.x, (int)s.y, s.c);
    if (s.s > 2.3f) spr.drawPixel((int)s.x + 1, (int)s.y, s.c);
  }
}

struct Particle { float x, y, vx, vy; int16_t life; uint16_t col; uint8_t size; };
#define MAXP 80
Particle parts[MAXP];
void clearParticles() { for (auto& p : parts) p.life = 0; }
void burst(float x, float y, uint16_t col, int n, float spd) {
  for (auto& p : parts) {
    if (n <= 0) break;
    if (p.life > 0) continue;
    float a = random(0, 628) / 100.0f, s = spd * (0.3f + random(0, 70) / 100.0f);
    p.x = x; p.y = y; p.vx = cosf(a) * s; p.vy = sinf(a) * s - spd * 0.3f;
    p.life = 14 + random(0, 14); p.col = col; p.size = 2 + random(0, 2);
    n--;
  }
}
void drawParticles(float g) {
  for (auto& p : parts) if (p.life > 0) {
    p.x += p.vx; p.y += p.vy; p.vy += g; p.life--;
    int s = p.life > 8 ? p.size : 1;
    spr.fillRect((int)p.x, (int)p.y, s, s, p.col);
  }
}

// =========================================================
//  ENTITIES
// =========================================================
void drawBevel(int x, int y, int w, int h, uint16_t c) {
  spr.fillRect(x, y, w, h, c);
  uint16_t hi = lerp565(c, TFT_WHITE, 110), lo = lerp565(c, TFT_BLACK, 110);
  spr.drawFastHLine(x, y, w, hi); spr.drawFastVLine(x, y, h, hi);
  spr.drawFastHLine(x, y + h - 1, w, lo); spr.drawFastVLine(x + w - 1, y, h, lo);
}
void drawBlock(int x, int y, int s, uint16_t c) {
  drawBevel(x, y, s, s, c);
  if (s >= 8) spr.fillRect(x + 2, y + 2, 2, 2, lerp565(c, TFT_WHITE, 200));
}
void drawHeart(int cx, int cy, int r, uint16_t col) {
  spr.fillCircle(cx - r * 7 / 10, cy, r, col);
  spr.fillCircle(cx + r * 7 / 10, cy, r, col);
  spr.fillTriangle(cx - r * 17 / 10, cy + r * 3 / 10, cx + r * 17 / 10, cy + r * 3 / 10, cx, cy + r * 5 / 2, col);
}
void drawApple(int x, int y, int t) {
  int r = 4 + ((t / 6) % 2);
  spr.fillCircle(x, y + 1, r, C565(230, 30, 40));
  spr.fillCircle(x - 1, y - 1, 1, C565(255, 180, 180));
  spr.drawFastVLine(x, y - r - 1, 3, C565(120, 70, 20));
  spr.fillRect(x + 1, y - r - 1, 3, 2, C565(60, 200, 60));
}
void drawGem(int x, int y) {
  spr.fillTriangle(x, y - 6, x - 6, y, x + 6, y, C565(255, 230, 80));
  spr.fillTriangle(x - 6, y, x + 6, y, x, y + 6, C565(230, 150, 20));
  spr.drawPixel(x - 1, y - 3, TFT_WHITE);
}
void drawRotSquare(float cx, float cy, float half, float ang, uint16_t col) {
  float c = cosf(ang), s = sinf(ang);
  const float px[4] = {-1, 1, 1, -1}, py[4] = {-1, -1, 1, 1};
  int x[4], y[4];
  for (int i = 0; i < 4; i++) {
    x[i] = (int)(cx + (px[i] * c - py[i] * s) * half);
    y[i] = (int)(cy + (px[i] * s + py[i] * c) * half);
  }
  spr.fillTriangle(x[0], y[0], x[1], y[1], x[2], y[2], col);
  spr.fillTriangle(x[0], y[0], x[2], y[2], x[3], y[3], col);
}
void drawCube(float cx, float cy, int size, float ang, uint16_t col) {
  float h = size / 2.0f;
  drawRotSquare(cx, cy, h, ang, TFT_WHITE);
  drawRotSquare(cx, cy, h - 2, ang, col);
  drawRotSquare(cx, cy, h * 0.55f, ang, lerp565(col, TFT_BLACK, 150));
  drawRotSquare(cx, cy, h * 0.28f, ang, lerp565(col, TFT_WHITE, 120));
}
void drawBird(int x, int y, int frame) {
  spr.fillEllipse(x, y, 12, 10, C565(255, 140, 0));
  spr.fillEllipse(x, y, 11, 9, C565(255, 215, 40));
  spr.fillEllipse(x - 1, y + 4, 7, 4, C565(255, 240, 150));
  int f = frame % 3;
  int wy = (f == 0) ? -4 : (f == 1 ? 0 : 3);
  spr.fillEllipse(x - 5, y + wy, 6, 3, C565(255, 250, 220));
  spr.fillCircle(x + 5, y - 4, 4, TFT_WHITE);
  spr.fillCircle(x + 6, y - 4, 2, TFT_BLACK);
  spr.fillTriangle(x + 8, y - 1, x + 17, y + 2, x + 8, y + 5, C565(255, 90, 30));
}
void drawChicken(int x, int y, bool left) {
  spr.fillEllipse(x + 10, y + 18, 7, 2, C565(30, 70, 40));
  spr.drawFastVLine(x + 7, y + 14, 4, C565(255, 140, 0));
  spr.drawFastVLine(x + 12, y + 14, 4, C565(255, 140, 0));
  spr.fillRoundRect(x + 3, y + 5, 14, 11, 4, TFT_WHITE);
  int hx = left ? x + 3 : x + 10;
  spr.fillRoundRect(hx, y + 1, 7, 8, 2, TFT_WHITE);
  spr.fillRect(hx + 2, y - 1, 3, 3, C565(230, 30, 40));
  if (left) spr.fillTriangle(hx, y + 4, hx - 4, y + 5, hx, y + 7, C565(255, 150, 0));
  else      spr.fillTriangle(hx + 6, y + 4, hx + 10, y + 5, hx + 6, y + 7, C565(255, 150, 0));
  spr.fillRect(left ? hx + 1 : hx + 4, y + 3, 2, 2, TFT_BLACK);
  spr.fillRect(left ? hx + 1 : hx + 4, y + 7, 2, 2, C565(230, 30, 40));
  spr.fillRoundRect(left ? x + 9 : x + 5, y + 8, 6, 5, 2, C565(215, 215, 225));
}
void drawCar(int x, int y, int w, uint16_t col, bool right) {
  uint16_t wc = C565(20, 20, 20);
  spr.fillRect(x + 4, y - 1, 7, 3, wc);  spr.fillRect(x + w - 11, y - 1, 7, 3, wc);
  spr.fillRect(x + 4, y + 14, 7, 3, wc); spr.fillRect(x + w - 11, y + 14, 7, 3, wc);
  spr.fillRoundRect(x, y + 1, w, 14, 4, col);
  spr.drawFastHLine(x + 3, y + 2, w - 6, lerp565(col, TFT_WHITE, 120));
  if (w > 45) {
    int boxX = right ? x + 1 : x + 16;
    spr.fillRect(boxX, y + 2, w - 17, 12, C565(220, 220, 225));
    spr.drawFastHLine(boxX, y + 7, w - 17, C565(170, 170, 185));
    int cab = right ? x + w - 15 : x + 1;
    spr.fillRect(right ? cab + 8 : cab + 1, y + 3, 5, 10, C565(150, 220, 255));
  } else {
    int mid = x + w / 2;
    spr.fillRect(mid - 6, y + 3, 12, 10, lerp565(col, TFT_BLACK, 90));
    spr.fillRect(right ? mid + 6 : mid - 10, y + 3, 4, 10, C565(150, 220, 255));
    spr.fillRect(right ? mid - 9 : mid + 6, y + 4, 3, 8, C565(110, 170, 210));
  }
  int fx = right ? x + w - 2 : x, bx = right ? x : x + w - 2;
  spr.fillRect(fx, y + 3, 2, 3, TFT_YELLOW); spr.fillRect(fx, y + 10, 2, 3, TFT_YELLOW);
  spr.fillRect(bx, y + 3, 2, 3, TFT_RED);    spr.fillRect(bx, y + 10, 2, 3, TFT_RED);
}
void drawLog(int x, int y, int w) {
  spr.fillRoundRect(x, y, w, 14, 6, C565(130, 82, 40));
  spr.drawFastHLine(x + 5, y + 3, w - 10, C565(165, 110, 60));
  spr.drawFastHLine(x + 7, y + 9, w - 16, C565(100, 60, 30));
  spr.fillCircle(x + w - 7, y + 7, 5, C565(195, 145, 85));
  spr.fillCircle(x + w - 7, y + 7, 2, C565(130, 82, 40));
}

// =========================================================
//  COMMON SCREENS
// =========================================================
void saveSettings() {
  prefs.putUChar("vol2", (uint8_t)volumeLevel);
  prefs.putBool("mus", musicEnabled);
}
void drawHUD(const char* name, uint32_t score, uint32_t hi, uint16_t accent) {
  vGrad(0, 0, 320, 20, C565(36, 26, 80), C565(12, 8, 32));
  spr.drawFastHLine(0, 19, 320, accent);
  txt(name, 6, 10, 2, accent, ML_DATUM);
  char b[24];
  snprintf(b, sizeof(b), "%lu", (unsigned long)score);
  txtShadow(b, 160, 10, 2, TFT_WHITE, MC_DATUM, TFT_BLACK, 1);
  snprintf(b, sizeof(b), "HI %lu", (unsigned long)(score > hi ? score : hi));
  txt(b, 314, 10, 2, C565(255, 210, 60), MR_DATUM);
}
void statBox(int x, int y, int w, const char* label, const char* val, uint16_t col) {
  spr.fillRoundRect(x, y, w, 38, 6, C565(24, 20, 56));
  spr.drawRoundRect(x, y, w, 38, 6, col);
  txt(label, x + w / 2, y + 10, 1, C565(170, 170, 210));
  txt(val, x + w / 2, y + 26, 2, TFT_WHITE);
}

bool gameOver(int g, uint32_t score) {
  bool rec = score > 0 && score > hiScore[g];
  uint32_t oldHi = hiScore[g];
  if (rec) {
    hiScore[g] = score;
    char k[6]; snprintf(k, sizeof(k), "hi%d", g);
    prefs.putUInt(k, score);
  }
  playSong(rec ? SONG_WIN : SONG_GAMEOVER);
  for (int y = 0; y < 240; y += 2) spr.drawFastHLine(0, y, 320, TFT_BLACK);
  uint32_t t0 = millis();
  int f = 0;
  char b[32];
  for (;;) {
    frameBegin(); updateButtons();
    int h = imin(130, 20 + f * 14);
    int y = 120 - h / 2;
    spr.fillRoundRect(36, y, 248, h, 14, C565(22, 16, 52));
    uint16_t bc = rec ? wheel((f * 6) & 255) : C565(255, 60, 80);
    spr.drawRoundRect(36, y, 248, h, 14, bc);
    spr.drawRoundRect(38, y + 2, 244, h - 4, 12, lerp565(bc, TFT_BLACK, 140));
    if (h >= 130) {
      txtGlow("GAME OVER", 160, 78, 4, TFT_WHITE, C565(255, 40, 80));
      snprintf(b, sizeof(b), "%s: %lu", GAME_TITLES[g], (unsigned long)score);
      txt(b, 160, 108, 2, GAME_COLORS[g]);
      if (rec) {
        if ((f / 5) % 2) txtGlow("NEO REKOR!", 160, 132, 2, wheel((f * 8) & 255), TFT_BLACK);
      } else {
        snprintf(b, sizeof(b), "REKOR: %lu", (unsigned long)oldHi);
        txt(b, 160, 132, 2, C565(180, 180, 220));
      }
      txt("A: Xana    B: Menu", 160, 162, 2, TFT_WHITE);
    }
    frameEnd(); f++;
    if (millis() - t0 > 600) {
      if (pressed(B_A)) { sndSelect(); return true; }
      if (pressed(B_B)) return false;
    }
  }
}

void levelBanner(const char* text, uint16_t col) {
  playSong(SONG_WIN);
  for (int f = 1; f < 45; f++) {
    frameBegin(); updateButtons();
    int w = imin(240, f * 24);
    spr.fillRoundRect(160 - w / 2, 98, w, 44, 12, C565(20, 14, 52));
    spr.drawRoundRect(160 - w / 2, 98, w, 44, 12, wheel((f * 8) & 255));
    if (f > 10) txtGlow(text, 160, 120, 4, TFT_WHITE, col);
    frameEnd();
  }
}

bool pauseMenu() {
  for (int y = 0; y < 240; y += 2) spr.drawFastHLine(0, y, 320, TFT_BLACK);
  sfx(SFX_SQR, 700, 400, 80);
  int f = 0;
  for (;;) {
    frameBegin(); updateButtons();
    spr.fillRoundRect(60, 78, 200, 84, 12, C565(22, 16, 52));
    spr.drawRoundRect(60, 78, 200, 84, 12, wheel((f * 6) & 255));
    txtGlow("PAUSE", 160, 104, 4, TFT_WHITE, C565(0, 120, 200));
    txt("PAUSE: Synexeia", 160, 132, 2, C565(200, 200, 230));
    txt("MENU: Exodos", 160, 150, 2, C565(200, 200, 230));
    frameEnd(); f++;
    if (pressed(B_PAUSE) || pressed(B_A)) { sfx(SFX_SQR, 400, 700, 80); return false; }
    if (pressed(B_B)) return true;
  }
}
bool wantQuit() {
  if (pressed(B_B)) return true;
  if (pressed(B_PAUSE)) return pauseMenu();
  return false;
}

// =========================================================
//  SPLASH
// =========================================================
struct WStar { float x, y, z; };
void showSplash() {
  static WStar ws[70];
  for (auto& s : ws) { s.x = random(-100, 101); s.y = random(-100, 101); s.z = random(5, 100); }
  playSong(SONG_INTRO);
  uint32_t t0 = millis();
  int f = 0;
  while (millis() - t0 < 4500) {
    frameBegin(); updateButtons();
    if (f > 20 && (pressed(B_A) || pressed(B_B))) break;
    spr.fillSprite(TFT_BLACK);
    for (auto& s : ws) {
      float pz = s.z; s.z -= 1.8f;
      if (s.z < 1.0f) { s.x = random(-100, 101); s.y = random(-100, 101); s.z = 100; continue; }
      int x1 = 160 + (int)(s.x * 60 / pz),  y1 = 120 + (int)(s.y * 60 / pz);
      int x2 = 160 + (int)(s.x * 60 / s.z), y2 = 120 + (int)(s.y * 60 / s.z);
      if (x2 < -50 || x2 > 370 || y2 < -50 || y2 > 290) { s.z = 100; continue; }
      uint16_t c = s.z < 25 ? TFT_WHITE : (s.z < 55 ? C565(150, 150, 210) : C565(70, 70, 120));
      spr.drawLine(x1, y1, x2, y2, c);
    }
    uint16_t fc = wheel((f * 3) & 255);
    spr.drawRoundRect(6, 6, 308, 228, 14, fc);
    spr.drawRoundRect(9, 9, 302, 222, 12, lerp565(fc, TFT_BLACK, 120));
    int by = imin(20, -30 + f * 4);
    spr.fillRoundRect(70, by, 180, 22, 8, C565(20, 30, 110));
    spr.drawRoundRect(70, by, 180, 22, 8, C565(0, 230, 255));
    txt("* MINI ARCADE *", 160, by + 11, 2, C565(0, 230, 255));
    float k = imin(f, 22) / 22.0f;
    int gy = (int)(-40 + (82 + 40) * easeOutBack(k));
    spr.setTextSize(2);
    txtShadow("GEIA SOU", 160, gy, 4, C565(255, 220, 60), MC_DATUM, C565(150, 50, 0), 3);
    if (f > 14) {
      const char* nm = "GEORGE!";
      int x = 160 - spr.textWidth(nm, 4) / 2;
      spr.setTextDatum(ML_DATUM);
      for (int i = 0; nm[i]; i++) {
        char ch[2] = {nm[i], 0};
        int cw = spr.textWidth(ch, 4);
        if (f > 14 + i * 2) {
          int yy = 145 + (int)(sinf(f * 0.18f + i * 0.7f) * 6);
          spr.setTextColor(C565(50, 0, 70));               spr.drawString(ch, x + 3, yy + 3, 4);
          spr.setTextColor(wheel((f * 4 + i * 30) & 255)); spr.drawString(ch, x, yy, 4);
        }
        x += cw;
      }
    }
    spr.setTextSize(1);
    float beat = sinf(f * 0.3f);
    drawHeart(160, 183, 6 + (beat > 0 ? (int)(beat * 2) : 0), C565(255, 40, 80));
    if (f > 30 && (f / 8) % 2 == 0) txt("Pata A gia na xekinhseis", 160, 216, 2, C565(200, 200, 230));
    frameEnd(); f++;
  }
}

// =========================================================
//  MENU
// =========================================================
void drawGameIcon(int idx, int cx, int cy, int t) {
  switch (idx) {
    case 0: {
      for (int k = 0; k < 6; k++) {
        int x = cx - 22 + k * 6, y = cy + (int)(sinf(k * 0.9f + t * 0.25f) * 4);
        spr.fillCircle(x, y, 4, lerp565(C565(20, 120, 60), C565(90, 230, 90), k * 45));
      }
      int hy = cy + (int)(sinf(6 * 0.9f + t * 0.25f) * 4);
      spr.fillCircle(cx + 15, hy, 6, C565(170, 255, 90));
      spr.fillCircle(cx + 17, hy - 2, 2, TFT_WHITE);
      spr.drawPixel(cx + 18, hy - 2, TFT_BLACK);
      if ((t / 6) % 2) spr.drawLine(cx + 21, hy, cx + 26, hy, C565(255, 50, 80));
      drawApple(cx + 30, cy - 12, t);
      break;
    }
    case 1: {
      const uint16_t rc[3] = {C565(255, 60, 90), C565(255, 150, 30), C565(255, 220, 50)};
      for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) drawBevel(cx - 26 + c * 13, cy - 18 + r * 7, 12, 6, rc[r]);
      spr.fillCircle(cx + (int)(sinf(t * 0.15f) * 14), cy + 6, 3, TFT_WHITE);
      spr.fillRoundRect(cx - 14 + (int)(sinf(t * 0.15f) * 10), cy + 13, 28, 5, 2, C565(0, 180, 255));
      break;
    }
    case 2: {
      int b = (int)(sinf(t * 0.2f) * 2);
      uint16_t tc = C565(190, 70, 255);
      drawBlock(cx - 14, cy - 16 + b, 9, tc); drawBlock(cx - 5, cy - 16 + b, 9, tc);
      drawBlock(cx + 4,  cy - 16 + b, 9, tc); drawBlock(cx - 5, cy - 7 + b, 9, tc);
      for (int k = 0; k < 4; k++) drawBlock(cx - 18 + k * 9, cy + 6, 9, C565(0, 220, 255));
      break;
    }
    case 3: {
      spr.drawFastHLine(cx - 34, cy + 14, 68, C565(255, 80, 220));
      float ph = (t % 30) / 30.0f;
      float j = (t == 0) ? 0.0f : sinf(ph * PI) * 14;
      drawCube(cx - 12, cy + 4 - j, 18, ph * PI / 2, C565(255, 220, 40));
      spr.fillTriangle(cx + 10, cy + 13, cx + 24, cy + 13, cx + 17, cy - 2, C565(30, 0, 40));
      spr.drawTriangle(cx + 10, cy + 13, cx + 24, cy + 13, cx + 17, cy - 2, C565(255, 60, 90));
      break;
    }
    case 4: {
      uint16_t pg = C565(70, 180, 60), pc = C565(100, 210, 80);
      spr.fillRect(cx + 14, cy - 24, 14, 10, pg); spr.fillRect(cx + 12, cy - 14, 18, 5, pc);
      spr.fillRect(cx + 14, cy + 12, 14, 6, pg);  spr.fillRect(cx + 12, cy + 8, 18, 5, pc);
      drawBird(cx - 10, cy + (int)(sinf(t * 0.2f) * 4), t / 3);
      break;
    }
    case 5: {
      spr.fillRect(cx - 40, cy + 2, 80, 16, C565(52, 52, 62));
      for (int k = 0; k < 4; k++) spr.fillRect(cx - 38 + k * 20, cy + 9, 10, 2, C565(220, 220, 220));
      drawCar(cx - 40 + (t * 2) % 54, cy + 2, 26, C565(255, 70, 80), true);
      drawChicken(cx - 10, cy - 20 - (int)(fabsf(sinf(t * 0.2f)) * 3), false);
      break;
    }
  }
}

void drawCard(int i, bool sel, int t) {
  int x = 12 + (i % 3) * 100, y = 44 + (i / 3) * 84 - (sel ? 3 : 0);
  const int w = 96, h = 78;
  uint16_t gc = GAME_COLORS[i];
  spr.fillRoundRect(x + 3, y + 4, w, h, 10, C565(4, 2, 12));
  uint16_t top = sel ? lerp565(gc, C565(20, 14, 50), 150) : C565(36, 30, 72);
  uint16_t bot = sel ? C565(18, 12, 44) : C565(18, 14, 38);
  spr.fillRoundRect(x, y, w, h, 10, bot);
  for (int k = 0; k < 40; k++) spr.drawFastHLine(x + 4, y + 3 + k, w - 8, lerp565(top, bot, k * 255 / 39));
  uint16_t border = sel ? lerp565(gc, TFT_WHITE, (int)((sinf(t * 0.2f) + 1.0f) * 70)) : C565(70, 64, 120);
  spr.drawRoundRect(x, y, w, h, 10, border);
  if (sel) spr.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 9, lerp565(border, TFT_BLACK, 100));
  drawGameIcon(i, x + w / 2, y + 28, sel ? t : 0);
  txt(GAME_TITLES[i], x + w / 2, y + 57, 2, sel ? TFT_WHITE : C565(190, 190, 220));
  char b[16]; snprintf(b, sizeof(b), "HI %lu", (unsigned long)hiScore[i]);
  txt(b, x + w / 2, y + 70, 1, sel ? C565(255, 220, 60) : C565(120, 116, 160));
}

void drawMenuFrame(int sel, int t) {
  vGrad(0, 0, 320, 240, C565(10, 6, 28), C565(34, 8, 56));
  drawStars(0.6f);
  vGrad(0, 0, 320, 34, C565(46, 24, 100), C565(16, 8, 44));
  spr.drawFastHLine(0, 34, 320, C565(0, 230, 255));
  spr.drawFastHLine(0, 35, 320, C565(0, 90, 120));
  txtShadow("GEIA SOU GEORGE!", 10, 17, 2, C565(255, 220, 60), ML_DATUM, C565(120, 30, 90));
  for (int k = 0; k < 6; k++) {
    int bh = 5 + k * 3;
    uint16_t bc = (k < volumeLevel) ? lerp565(C565(60, 230, 90), C565(255, 220, 40), k * 50) : C565(60, 56, 100);
    spr.fillRect(232 + k * 7, 27 - bh, 5, bh, bc);
  }
  uint16_t mc = musicEnabled ? C565(0, 230, 255) : C565(120, 110, 150);
  spr.fillCircle(285, 23, 4, mc);
  spr.drawFastVLine(288, 8, 15, mc); spr.drawFastVLine(289, 8, 15, mc);
  spr.drawLine(289, 8, 296, 12, mc); spr.drawLine(289, 9, 296, 13, mc);
  if (!musicEnabled) {
    spr.drawLine(278, 6, 300, 28, C565(255, 60, 80));
    spr.drawLine(279, 6, 301, 28, C565(255, 60, 80));
  }
  for (int i = 0; i < 6; i++) if (i != sel) drawCard(i, false, t);
  drawCard(sel, true, t);
  vGrad(0, 214, 320, 26, C565(16, 8, 44), C565(40, 20, 90));
  spr.drawFastHLine(0, 214, 320, C565(255, 60, 200));
  txt("A:Paixe  MENU:Mousikh  MENU+UP/DN:Hxos", 160, 227, 2, C565(0, 230, 255));
}

int runMenu() {
  static int sel = 0;
  playSong(SONG_MENU);
  int t = 0;
  bool bCombo = false;
  for (;;) {
    frameBegin(); updateButtons();
    if (pressed(B_B)) bCombo = false;
    if (held(B_B)) {
      if (pressed(B_UP))   { if (volumeLevel < 6) volumeLevel++; bCombo = true; saveSettings(); sfx(SFX_SQR, 700, 900, 60); }
      if (pressed(B_DOWN)) { if (volumeLevel > 0) volumeLevel--; bCombo = true; saveSettings(); sfx(SFX_SQR, 500, 350, 60); }
    } else {
      int old = sel;
      if (pressed(B_RIGHT)) sel = (sel + 1) % 6;
      if (pressed(B_LEFT))  sel = (sel + 5) % 6;
      if (pressed(B_DOWN) || pressed(B_UP)) sel = (sel + 3) % 6;
      if (sel != old) sndSelect();
      if (pressed(B_A) || pressed(B_PAUSE)) {
        sfx(SFX_ARP, 523, 784, 260);
        int x = 12 + (sel % 3) * 100, y = 44 + (sel / 3) * 84;
        for (int f = 1; f <= 10; f++) {
          frameBegin();
          float k = f / 10.0f;
          spr.fillRoundRect((int)(x * (1 - k)), (int)(y * (1 - k)),
                            (int)(96 + 224 * k), (int)(78 + 162 * k), 10,
                            lerp565(GAME_COLORS[sel], TFT_BLACK, (int)(k * 255)));
          frameEnd();
        }
        return sel;
      }
    }
    if (released(B_B) && !bCombo) {
      musicEnabled = !musicEnabled; saveSettings();
      sfx(SFX_SQR, musicEnabled ? 600 : 300, musicEnabled ? 800 : 200, 70);
    }
    drawMenuFrame(sel, t);
    frameEnd(); t++;
  }
}

// =========================================================
//  GAME 1: SNAKE
// =========================================================
void playSnake() {
  const int CS = 10, COLS = 32, ROWS = 22, OY = 20;
  static uint8_t sx[32 * 22], sy[32 * 22];
  const int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
  const uint16_t headC = C565(170, 255, 90), tailC = C565(20, 110, 60);
  for (;;) {
    int len = 5;
    for (int i = 0; i < len; i++) { sx[i] = 10 - i; sy[i] = 11; }
    int dir = 1, dq[3] = {0, 0, 0}, dqn = 0;
    int fx = -1, fy = -1, bxp = -1, byp = -1, bonusT = 0, eaten = 0;
    uint32_t score = 0, lastMove = millis();
    int moveMs = 140, t = 0;
    bool dead = false, quit = false;

    auto freeCell = [&](int& x, int& y, int ax, int ay) {
      for (int tries = 0; tries < 800; tries++) {
        x = random(0, COLS); y = random(0, ROWS);
        if (x == ax && y == ay) continue;
        bool ok = true;
        for (int i = 0; i < len; i++) if (sx[i] == x && sy[i] == y) { ok = false; break; }
        if (ok) return;
      }
    };
    freeCell(fx, fy, -1, -1);
    clearParticles();
    playSong(SONG_ACTION);

    auto drawScene = [&](bool flash) {
      spr.fillRect(0, OY, 320, 240 - OY, C565(18, 40, 25));
      for (int r = 0; r < ROWS; r++)
        for (int c = (r & 1); c < COLS; c += 2)
          spr.fillRect(c * CS, OY + r * CS, CS, CS, C565(24, 50, 32));
      drawApple(fx * CS + 5, OY + fy * CS + 5, t);
      if (bonusT > 0 && (bonusT > 50 || (t / 3) % 2)) drawGem(bxp * CS + 5, OY + byp * CS + 5);
      for (int i = len - 1; i >= 1; i--) {
        uint16_t c = flash ? (((t / 2) % 2) ? C565(255, 60, 60) : TFT_WHITE) : lerp565(headC, tailC, i * 255 / len);
        int x0 = sx[i] * CS + 1, y0 = OY + sy[i] * CS + 1;
        int x1 = sx[i - 1] * CS + 1, y1 = OY + sy[i - 1] * CS + 1;
        spr.fillRect(imin(x0, x1), imin(y0, y1), abs(x1 - x0) + 8, abs(y1 - y0) + 8, c);
        if (i % 3 == 0) spr.fillRect(x0 + 3, y0 + 3, 2, 2, lerp565(c, TFT_BLACK, 100));
      }
      int hx = sx[0] * CS, hy = OY + sy[0] * CS;
      spr.fillRoundRect(hx, hy, 10, 10, 3, flash ? C565(255, 60, 60) : headC);
      int fxv = DX[dir], fyv = DY[dir], pxv = -fyv, pyv = fxv;
      for (int s = -1; s <= 1; s += 2) {
        int ex = hx + 4 + fxv + pxv * s * 3 - 1, ey = hy + 4 + fyv + pyv * s * 3 - 1;
        spr.fillRect(ex, ey, 3, 3, TFT_WHITE);
        spr.drawPixel(ex + 1 + fxv, ey + 1 + fyv, TFT_BLACK);
      }
      if (!flash && (t / 8) % 3 == 0)
        spr.drawLine(hx + 5 + fxv * 5, hy + 5 + fyv * 5, hx + 5 + fxv * 9, hy + 5 + fyv * 9, C565(255, 50, 80));
      drawParticles(0.15f);
      drawHUD("SNAKE", score, hiScore[0], GAME_COLORS[0]);
    };

    while (!dead) {
      frameBegin(); updateButtons();
      if (wantQuit()) { quit = true; break; }
      int want = -1;
      if (pressed(B_UP)) want = 0;
      else if (pressed(B_RIGHT)) want = 1;
      else if (pressed(B_DOWN)) want = 2;
      else if (pressed(B_LEFT)) want = 3;
      if (want >= 0 && dqn < 3) {
        int last = dqn ? dq[dqn - 1] : dir;
        if (want != last && want != (last + 2) % 4) dq[dqn++] = want;
      }
      if (bonusT > 0) bonusT--;
      if (millis() - lastMove >= (uint32_t)moveMs) {
        lastMove = millis();
        if (dqn) { dir = dq[0]; for (int i = 1; i < dqn; i++) dq[i - 1] = dq[i]; dqn--; sndMove(); }
        int nx = sx[0] + DX[dir], ny = sy[0] + DY[dir];
        bool grow = (nx == fx && ny == fy);
        bool hit = (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS);
        int chk = grow ? len : len - 1;
        for (int i = 0; i < chk && !hit; i++) if (sx[i] == nx && sy[i] == ny) hit = true;
        if (hit) dead = true;
        else {
          if (grow && len < COLS * ROWS) len++;
          for (int i = len - 1; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
          sx[0] = nx; sy[0] = ny;
          if (grow) {
            score += 10; eaten++;
            sndCoin();
            burst(fx * CS + 5, OY + fy * CS + 5, C565(255, 60, 60), 12, 2.5f);
            freeCell(fx, fy, bxp, byp);
            moveMs = imax(60, 140 - eaten * 3);
            if (eaten % 5 == 0) { freeCell(bxp, byp, fx, fy); bonusT = 180; }
          }
          if (bonusT > 0 && nx == bxp && ny == byp) {
            score += 50; bonusT = 0; sndPower(); shakeT = 4;
            burst(nx * CS + 5, OY + ny * CS + 5, C565(255, 220, 60), 18, 3.0f);
          }
        }
      }
      drawScene(false); frameEnd(); t++;
    }
    if (quit) return;
    sndBoom(); shakeT = 10;
    burst(sx[0] * CS + 5, OY + sy[0] * CS + 5, C565(255, 220, 60), 24, 4.0f);
    for (int f = 0; f < 26; f++) { frameBegin(); drawScene(true); frameEnd(); t++; }
    if (!gameOver(0, score)) return;
  }
}

// =========================================================
//  GAME 2: BREAKOUT
// =========================================================
void playBreakout() {
  const uint16_t ROWC[6] = {C565(255, 60, 90), C565(255, 140, 40), C565(255, 220, 50),
                            C565(80, 225, 90), C565(60, 180, 255), C565(170, 90, 255)};
  const int PW = 58, PY = 216;
  for (;;) {
    uint32_t score = 0;
    int lives = 3, level = 1;
    bool quit = false;
    clearParticles();
    playSong(SONG_ACTION);
    while (lives > 0 && !quit) {
      uint8_t br[6][10];
      int remaining = 0;
      for (int r = 0; r < 6; r++) for (int c = 0; c < 10; c++) {
        uint8_t hp = (r == 0 && level >= 2) ? 2 : 1;
        if (level >= 4 && r == 1) hp = 2;
        if (level % 3 == 0 && ((r + c) & 1)) hp = 0;
        br[r][c] = hp; if (hp) remaining++;
      }
      float px = 160 - PW / 2, bx = 160, by = PY - 5, vx = 0, vy = 0;
      float speed = 4.6f + level * 0.35f; if (speed > 7.6f) speed = 7.6f;
      bool stuck = true;
      int t = 0;
      float trX[6], trY[6]; int trI = 0;
      for (int i = 0; i < 6; i++) { trX[i] = bx; trY[i] = by; }

      while (remaining > 0 && lives > 0) {
        frameBegin(); updateButtons();
        if (wantQuit()) { quit = true; break; }
        if (held(B_LEFT))  px -= 7.5f;
        if (held(B_RIGHT)) px += 7.5f;
        if (px < 2.0f) px = 2.0f;
        if (px > (float)(318 - PW)) px = (float)(318 - PW);
        if (stuck) {
          bx = px + PW / 2; by = PY - 5;
          if (pressed(B_A) || pressed(B_UP)) {
            stuck = false;
            float a = (random(0, 2) ? 1.0f : -1.0f) * (0.35f + random(0, 30) / 100.0f);
            vx = speed * sinf(a); vy = -speed * cosf(a);
            sfx(SFX_SQR, 400, 800, 70);
          }
        } else {
          for (int s = 0; s < 3; s++) {
            float oy = by;
            bx += vx / 3; by += vy / 3;
            if (bx < 5)   { bx = 5;   vx =  fabsf(vx); sfx(SFX_TRI, 380, 420, 25); }
            if (bx > 315) { bx = 315; vx = -fabsf(vx); sfx(SFX_TRI, 380, 420, 25); }
            if (by < 25)  { by = 25;  vy =  fabsf(vy); sfx(SFX_TRI, 380, 420, 25); }
            if (vy > 0 && by + 4 >= PY && oy + 4 <= PY + 3 && bx >= px - 4 && bx <= px + PW + 4) {
              by = PY - 4;
              float rel = (bx - (px + PW / 2.0f)) / (PW / 2.0f);
              if (rel < -1.0f) rel = -1.0f;
              if (rel > 1.0f) rel = 1.0f;
              vx = speed * sinf(rel); vy = -speed * cosf(rel);
              sfx(SFX_SQR, 480, 640, 40);
              burst(bx, PY, C565(0, 200, 255), 4, 2.0f);
            }
            if (bx >= 10 && bx < 310 && by >= 40 && by < 112) {
              int c = (int)((bx - 10) / 30), r = (int)((by - 40) / 12);
              if (br[r][c]) {
                int orr = (int)floorf((oy - 40) / 12.0f);
                if (orr != r) vy = -vy; else vx = -vx;
                br[r][c]--;
                if (br[r][c] == 0) {
                  remaining--; score += 10 * (6 - r);
                  burst(10 + c * 30 + 14, 40 + r * 12 + 5, ROWC[r], 10, 3.0f);
                  sfx(SFX_SQR, 600 + (5 - r) * 80, 900 + (5 - r) * 80, 50);
                } else {
                  score += 5;
                  sfx(SFX_TRI, 1200, 1100, 40);
                  burst(10 + c * 30 + 14, 40 + r * 12 + 5, C565(220, 220, 230), 4, 2.0f);
                }
                break;
              }
            }
          }
          if (by > 246) {
            lives--; sndBoom(); shakeT = 8;
            if (lives > 0) stuck = true;
          }
        }
        trX[trI] = bx; trY[trI] = by; trI = (trI + 1) % 6;

        vGrad(0, 20, 320, 220, C565(10, 8, 40), C565(44, 10, 64));
        drawStars(0.15f);
        for (int r = 0; r < 6; r++) for (int c = 0; c < 10; c++) if (br[r][c]) {
          int x = 10 + c * 30, y = 40 + r * 12;
          uint16_t col = br[r][c] == 2 ? C565(205, 205, 220) : ROWC[r];
          drawBevel(x, y, 28, 10, col);
          spr.drawFastHLine(x + 3, y + 2, 10, lerp565(col, TFT_WHITE, 180));
        }
        for (int k = 0; k < 6; k++) {
          int idx = (trI + k) % 6;
          spr.fillCircle((int)trX[idx], (int)trY[idx], 1 + k / 2, lerp565(C565(40, 20, 80), C565(255, 220, 120), k * 40));
        }
        spr.fillCircle((int)bx, (int)by, 5, C565(120, 90, 40));
        spr.fillCircle((int)bx, (int)by, 4, C565(255, 240, 180));
        spr.drawPixel((int)bx - 1, (int)by - 2, TFT_WHITE);
        spr.fillRoundRect((int)px, PY, PW, 8, 4, C565(0, 180, 255));
        spr.drawFastHLine((int)px + 4, PY + 1, PW - 8, C565(180, 240, 255));
        spr.fillRoundRect((int)px, PY, 8, 8, 3, C565(255, 60, 90));
        spr.fillRoundRect((int)px + PW - 8, PY, 8, 8, 3, C565(255, 60, 90));
        drawParticles(0.2f);
        drawHUD("BREAKOUT", score, hiScore[1], GAME_COLORS[1]);
        for (int k = 0; k < lives; k++) drawHeart(84 + k * 13, 8, 3, C565(255, 60, 90));
        char lb[8]; snprintf(lb, sizeof(lb), "L%d", level);
        txt(lb, 225, 10, 2, C565(0, 230, 255));
        if (stuck && (t / 10) % 2) txtShadow("Pata A", 160, 175, 2, TFT_WHITE);
        frameEnd(); t++;
      }
      if (quit) break;
      if (remaining == 0) {
        level++;
        char b[16]; snprintf(b, sizeof(b), "LEVEL %d", level);
        levelBanner(b, GAME_COLORS[1]);
        clearParticles();
        playSong(SONG_ACTION);
      }
    }
    if (quit) return;
    if (!gameOver(1, score)) return;
  }
}

// =========================================================
//  GAME 3: TETRIS
// =========================================================
const uint16_t TETRO[7][4] = {
  {0x0F00, 0x2222, 0x00F0, 0x4444},
  {0x8E00, 0x6440, 0x0E20, 0x44C0},
  {0x2E00, 0x4460, 0x0E80, 0xC440},
  {0x6600, 0x6600, 0x6600, 0x6600},
  {0x6C00, 0x4620, 0x06C0, 0x8C40},
  {0x4E00, 0x4640, 0x0E40, 0x4C40},
  {0xC600, 0x2640, 0x0C60, 0x4C80}
};
const uint16_t T_COLS[9] = {
  TFT_BLACK, C565(0, 220, 255), C565(50, 100, 255), C565(255, 150, 30), C565(255, 225, 40),
  C565(60, 230, 90), C565(190, 70, 255), C565(255, 60, 70), C565(110, 110, 135)
};

void playTetris() {
  const int BX = 105, BY = 10, CS = 11;
  const int PTS[5] = {0, 100, 300, 500, 800};
  for (;;) {
    uint8_t board[20][10];
    memset(board, 0, sizeof(board));
    uint32_t score = 0;
    int lines = 0, level = 1;
    uint8_t bag[7]; int bagN = 0;
    auto fromBag = [&]() -> int {
      if (bagN == 0) {
        for (int i = 0; i < 7; i++) bag[i] = i;
        for (int i = 6; i > 0; i--) { int j = random(0, i + 1); uint8_t tmp = bag[i]; bag[i] = bag[j]; bag[j] = tmp; }
        bagN = 7;
      }
      return bag[--bagN];
    };
    auto valid = [&](int tp, int r, int x, int y) -> bool {
      uint16_t m = TETRO[tp][r];
      for (int i = 0; i < 16; i++) if (m & (0x8000 >> i)) {
        int cx = x + (i % 4), cy = y + (i / 4);
        if (cx < 0 || cx >= 10 || cy >= 20) return false;
        if (cy >= 0 && board[cy][cx]) return false;
      }
      return true;
    };
    int cur = fromBag(), nxt = fromBag(), rot = 0, px = 3, py = 0;
    uint32_t lastDrop = millis();
    bool quit = false, dead = false;
    clearParticles();
    playSong(SONG_TETRIS);

    auto drawScene = [&](uint32_t flashMask, bool flashOn, bool showPiece) {
      vGrad(0, 0, 320, 240, C565(14, 10, 38), C565(40, 12, 60));
      drawStars(0.25f);
      spr.fillRoundRect(BX - 6, BY - 6, 10 * CS + 11, 20 * CS + 11, 6, C565(70, 70, 150));
      spr.drawRoundRect(BX - 6, BY - 6, 10 * CS + 11, 20 * CS + 11, 6, C565(0, 230, 255));
      spr.fillRect(BX - 1, BY - 1, 10 * CS + 1, 20 * CS + 1, C565(8, 8, 22));
      for (int r = 0; r < 20; r++) for (int c = 0; c < 10; c++) {
        int x = BX + c * CS, y = BY + r * CS;
        if ((flashMask >> r) & 1) { spr.fillRect(x, y, CS - 1, CS - 1, flashOn ? TFT_WHITE : T_COLS[board[r][c]]); continue; }
        if (board[r][c]) drawBlock(x, y, CS - 1, T_COLS[board[r][c]]);
        else spr.drawPixel(x + 5, y + 5, C565(45, 45, 90));
      }
      if (showPiece) {
        uint16_t m = TETRO[cur][rot];
        uint16_t pc = T_COLS[cur + 1];
        int gy = py;
        while (valid(cur, rot, px, gy + 1)) gy++;
        for (int i = 0; i < 16; i++) if (m & (0x8000 >> i)) {
          int c = px + i % 4, r = gy + i / 4;
          if (r >= 0) spr.drawRect(BX + c * CS, BY + r * CS, CS - 1, CS - 1, lerp565(pc, TFT_BLACK, 110));
        }
        for (int i = 0; i < 16; i++) if (m & (0x8000 >> i)) {
          int c = px + i % 4, r = py + i / 4;
          if (r >= 0) drawBlock(BX + c * CS, BY + r * CS, CS - 1, pc);
        }
      }
      const char* tt = "TETRIS";
      int x = 51 - spr.textWidth(tt, 4) / 2;
      spr.setTextDatum(ML_DATUM);
      for (int i = 0; i < 6; i++) {
        char ch[2] = {tt[i], 0};
        spr.setTextColor(TFT_BLACK);     spr.drawString(ch, x + 2, 24, 4);
        spr.setTextColor(T_COLS[1 + i]); spr.drawString(ch, x, 22, 4);
        x += spr.textWidth(ch, 4);
      }
      char b[16];
      snprintf(b, sizeof(b), "%lu", (unsigned long)score); statBox(6, 44, 90, "SCORE", b, C565(0, 230, 255));
      snprintf(b, sizeof(b), "%d", lines);                 statBox(6, 88, 90, "LINES", b, C565(60, 230, 90));
      snprintf(b, sizeof(b), "%d", level);                 statBox(6, 132, 90, "LEVEL", b, C565(255, 150, 30));
      snprintf(b, sizeof(b), "%lu", (unsigned long)(score > hiScore[2] ? score : hiScore[2]));
      statBox(6, 176, 90, "REKOR", b, C565(255, 210, 60));
      spr.fillRoundRect(226, 8, 88, 72, 8, C565(24, 20, 56));
      spr.drawRoundRect(226, 8, 88, 72, 8, C565(190, 70, 255));
      txt("NEXT", 270, 18, 1, C565(170, 170, 210));
      uint16_t nm = TETRO[nxt][0];
      int minc = 4, maxc = -1, minr = 4, maxr = -1;
      for (int i = 0; i < 16; i++) if (nm & (0x8000 >> i)) {
        int c = i % 4, r = i / 4;
        minc = imin(minc, c); maxc = imax(maxc, c); minr = imin(minr, r); maxr = imax(maxr, r);
      }
      int ox = 270 - (maxc - minc + 1) * 5 - minc * 10, oy = 48 - (maxr - minr + 1) * 5 - minr * 10;
      for (int i = 0; i < 16; i++) if (nm & (0x8000 >> i))
        drawBlock(ox + (i % 4) * 10, oy + (i / 4) * 10, 9, T_COLS[nxt + 1]);
      const char* help[4] = {"A : Strofh", "UP: Ptwsh", "DN: Grhgora", "B : Menu"};
      for (int i = 0; i < 4; i++) txt(help[i], 270, 110 + i * 14, 1, C565(150, 150, 200));
      drawParticles(0.3f);
    };

    auto lockPiece = [&]() {
      uint16_t m = TETRO[cur][rot];
      for (int i = 0; i < 16; i++) if (m & (0x8000 >> i)) {
        int cx = px + (i % 4), cy = py + (i / 4);
        if (cy >= 0 && cy < 20 && cx >= 0 && cx < 10) board[cy][cx] = cur + 1;
      }
      sfx(SFX_TRI, 220, 160, 50);
      uint32_t mask = 0; int n = 0;
      for (int r = 0; r < 20; r++) {
        bool full = true;
        for (int c = 0; c < 10; c++) if (!board[r][c]) { full = false; break; }
        if (full) { mask |= (1UL << r); n++; }
      }
      if (n) {
        for (int r = 0; r < 20; r++) if (mask & (1UL << r))
          for (int c = 0; c < 10; c++) burst(BX + c * CS + 5, BY + r * CS + 5, T_COLS[board[r][c]], 2, 3.0f);
        if (n == 4) { sndPower(); shakeT = 8; } else sfx(SFX_ARP, 523, 784, 180);
        for (int f = 0; f < 10; f++) { frameBegin(); drawScene(mask, (f & 1) == 0, false); frameEnd(); }
        int dst = 19;
        for (int src = 19; src >= 0; src--)
          if (!(mask & (1UL << src))) { if (dst != src) memcpy(board[dst], board[src], 10); dst--; }
        for (; dst >= 0; dst--) memset(board[dst], 0, 10);
        score += PTS[n] * level;
        lines += n;
        int nl = 1 + lines / 10;
        if (nl > level) { level = nl; sndCoin(); }
      }
      cur = nxt; nxt = fromBag(); rot = 0; px = 3; py = 0;
      if (!valid(cur, rot, px, py)) dead = true;
      lastDrop = millis();
    };

    while (!dead) {
      frameBegin(); updateButtons();
      if (wantQuit()) { quit = true; break; }
      if (repeatPress(B_LEFT)  && valid(cur, rot, px - 1, py)) { px--; sndMove(); }
      if (repeatPress(B_RIGHT) && valid(cur, rot, px + 1, py)) { px++; sndMove(); }
      if (pressed(B_A)) {
        int nr = (rot + 1) % 4;
        const int kicks[5] = {0, -1, 1, -2, 2};
        for (int k = 0; k < 5; k++)
          if (valid(cur, nr, px + kicks[k], py)) { rot = nr; px += kicks[k]; sfx(SFX_SQR, 520, 720, 35); break; }
      }
      if (pressed(B_UP)) {
        int d = 0;
        while (valid(cur, rot, px, py + 1)) { py++; d++; }
        score += d * 2; shakeT = 3;
        sfx(SFX_NOISE, 2000, 400, 100);
        lockPiece();
      } else {
        uint32_t dropMs = held(B_DOWN) ? 35 : (uint32_t)imax(70, 650 - (level - 1) * 60);
        if (millis() - lastDrop >= dropMs) {
          lastDrop = millis();
          if (valid(cur, rot, px, py + 1)) { py++; if (held(B_DOWN)) score++; }
          else lockPiece();
        }
      }
      if (dead) break;
      drawScene(0, false, true);
      frameEnd();
    }
    if (quit) return;
    sndBoom();
    for (int r = 19; r >= 0; r--) {
      for (int c = 0; c < 10; c++) board[r][c] = 8;
      frameBegin(); drawScene(0, false, false); frameEnd();
    }
    if (!gameOver(2, score)) return;
  }
}

// =========================================================
//  GAME 4: JUMPER
// =========================================================
void playJumper() {
  const int GY = 196, PX = 70, SZ = 22;
  struct Obs { float x; uint8_t type, n, h; bool scored; };
  for (;;) {
    Obs ob[5];
    for (auto& o : ob) { o.x = -999; o.type = 0; o.n = 1; o.h = 22; o.scored = true; }
    float cy = GY - SZ / 2, vy = 0, ang = 0, speed = 7.0f, dist = 0, spawnIn = 140;
    bool onGround = true, dead = false, quit = false;
    uint32_t score = 0;
    float trailY[6];
    for (auto& v : trailY) v = cy;
    clearParticles();
    playSong(SONG_ACTION);

    auto spawn = [&]() {
      for (auto& o : ob) if (o.x < -200) {
        o.x = 330; o.scored = false;
        if (random(0, 100) < 68) { o.type = 0; o.n = random(1, speed > 9 ? 4 : 3); o.h = 22 + random(0, 8); }
        else { o.type = 1; o.n = 1; o.h = random(0, 2) ? 22 : 34; }
        return;
      }
    };
    auto obsW = [&](const Obs& o) -> int { return o.type == 0 ? o.n * 18 : 22; };

    auto drawScene = [&](bool showCube) {
      vGrad(0, 0, 320, GY, C565(18, 0, 48), C565(130, 20, 100));
      for (int y = 106; y < GY; y++) {
        int dy = y - 156;
        if (dy * dy > 2500) continue;
        if (y > 156 && ((y - 156) % 9) < (y - 156) / 10 + 1) continue;
        int hw = (int)sqrtf((float)(2500 - dy * dy));
        spr.drawFastHLine(236 - hw, y, hw * 2, lerp565(C565(255, 230, 90), C565(255, 50, 150), (y - 106) * 255 / 90));
      }
      float mo = dist * 0.25f;
      int base = (int)(mo / 80);
      float off = mo - base * 80;
      for (int k = -1; k < 6; k++) {
        int idx = k + base + 1000;
        int h = 25 + (idx * 53) % 35;
        int x = k * 80 - (int)off;
        spr.fillTriangle(x - 10, GY, x + 45, GY - h - 15, x + 100, GY, C565(55, 8, 75));
      }
      spr.fillRect(0, GY, 320, 240 - GY, C565(24, 0, 44));
      float go = pmod(dist, 40);
      for (int i = -4; i <= 12; i++) {
        float xt = i * 40 - go;
        spr.drawLine((int)(160 + (xt - 160) * 0.5f), GY, (int)(160 + (xt - 160) * 2.2f), 240, C565(140, 30, 160));
      }
      const int hl[5] = {3, 8, 15, 25, 39};
      for (int k = 0; k < 5; k++) spr.drawFastHLine(0, GY + hl[k], 320, C565(140, 30, 160));
      spr.drawFastHLine(0, GY, 320, C565(255, 90, 230));
      spr.drawFastHLine(0, GY + 1, 320, C565(160, 40, 160));
      for (auto& o : ob) if (o.x > -200) {
        if (o.type == 0) {
          for (int k = 0; k < o.n; k++) {
            int sx = (int)o.x + k * 18;
            spr.fillTriangle(sx, GY, sx + 18, GY, sx + 9, GY - o.h, C565(20, 0, 30));
            spr.drawTriangle(sx, GY, sx + 18, GY, sx + 9, GY - o.h, C565(255, 60, 90));
            spr.drawLine(sx + 9, GY - o.h + 4, sx + 9, GY - 3, C565(120, 20, 60));
          }
        } else {
          int bxo = (int)o.x, top = GY - o.h;
          spr.fillRect(bxo, top, 22, o.h, C565(16, 10, 50));
          spr.drawRect(bxo, top, 22, o.h, C565(0, 230, 255));
          spr.drawRect(bxo + 3, top + 3, 16, o.h - 6, C565(0, 110, 160));
        }
      }
      if (showCube) {
        for (int k = 0; k < 6; k++) {
          int s = 10 - k;
          spr.fillRect(PX - 16 - k * 6, (int)trailY[k] - s / 2, s, s,
                       lerp565(C565(255, 220, 40), C565(130, 20, 100), 60 + k * 32));
        }
        drawCube(PX, cy, SZ, ang, C565(255, 220, 40));
      }
      drawParticles(0.3f);
      drawHUD("JUMPER", score, hiScore[3], GAME_COLORS[3]);
    };

    while (!dead) {
      frameBegin(); updateButtons();
      if (wantQuit()) { quit = true; break; }
      if ((held(B_A) || held(B_UP)) && onGround) { vy = -15.5f; onGround = false; sndJump(); }
      vy += 1.65f; if (vy > 16) vy = 16;
      float prevBottom = cy + SZ / 2;
      cy += vy;
      float floorY = GY;
      for (auto& o : ob) if (o.x > -200 && o.type == 1) {
        if (PX + 10 > o.x && PX - 10 < o.x + 22) {
          float top = GY - o.h;
          if (prevBottom <= top + 2 && cy + SZ / 2 >= top) floorY = fminf(floorY, top);
        }
      }
      if (cy + SZ / 2 >= floorY) {
        cy = floorY - SZ / 2;
        if (!onGround) {
          ang = roundf(ang / (PI / 2)) * (PI / 2);
          burst(PX, cy + 11, C565(255, 120, 220), 5, 1.5f);
        }
        vy = 0; onGround = true;
      } else { onGround = false; ang += 0.17f; }

      dist += speed;
      speed = fminf(12.0f, 7.0f + dist / 5000.0f);
      spawnIn -= speed;
      if (spawnIn <= 0) { spawn(); spawnIn = random(170, 300) + speed * 6; }
      for (auto& o : ob) if (o.x > -200) {
        o.x -= speed;
        if (o.x < -80) o.x = -999;
        else if (!o.scored && o.x + obsW(o) < PX - 11) {
          o.scored = true; score += 10 * o.n;
          sfx(SFX_TRI, 880, 1100, 40);
        }
      }
      for (auto& o : ob) if (o.x > -200) {
        if (o.type == 0) {
          for (int k = 0; k < o.n; k++) {
            float sx = o.x + k * 18;
            if (PX + 8 > sx + 4 && PX - 8 < sx + 14 && cy + 8 > GY - o.h + 7) dead = true;
          }
        } else {
          float top = GY - o.h;
          if (PX + 9 > o.x && PX - 9 < o.x + 22 && cy + 9 > top && cy - 9 < GY) dead = true;
        }
      }
      for (int k = 5; k > 0; k--) trailY[k] = trailY[k - 1];
      trailY[0] = cy;
      drawScene(true); frameEnd();
    }
    if (quit) return;
    sndBoom(); shakeT = 10;
    burst(PX, cy, C565(255, 220, 40), 28, 5.0f);
    burst(PX, cy, TFT_WHITE, 12, 3.0f);
    for (int f = 0; f < 28; f++) { frameBegin(); drawScene(false); frameEnd(); }
    if (!gameOver(3, score)) return;
  }
}

// =========================================================
//  GAME 5: BIRDY
// =========================================================
void playBirdy() {
  const int GROUND = 218, BXP = 80, PW = 36;
  struct Pipe { float x; int gap; bool scored; };
  for (;;) {
    Pipe pp[3];
    for (int i = 0; i < 3; i++) { pp[i].x = 360 + i * 170; pp[i].gap = random(80, 165); pp[i].scored = false; }
    float by = 110, vy = 0, scroll = 0, pspeed = 4.2f;
    bool started = false, dead = false, quit = false;
    uint32_t score = 0;
    int t = 0, gapH = 82;
    clearParticles();
    playSong(SONG_BIRDY);

    auto drawPipe = [&](int x, int y, int h) {
      if (h <= 0) return;
      spr.fillRect(x, y, PW, h, C565(70, 180, 60));
      spr.fillRect(x + 4, y, 6, h, C565(150, 235, 120));
      spr.fillRect(x + PW - 8, y, 5, h, C565(40, 120, 40));
      spr.drawFastVLine(x, y, h, C565(20, 70, 20));
      spr.drawFastVLine(x + PW - 1, y, h, C565(20, 70, 20));
    };
    auto drawCap = [&](int x, int y) {
      spr.fillRect(x - 3, y, PW + 6, 12, C565(80, 200, 70));
      spr.fillRect(x + 1, y + 1, 7, 10, C565(160, 240, 130));
      spr.fillRect(x + PW - 6, y + 1, 6, 10, C565(40, 120, 40));
      spr.drawRect(x - 3, y, PW + 6, 12, C565(20, 70, 20));
    };
    auto drawScene = [&]() {
      vGrad(0, 20, 320, GROUND - 20, C565(80, 180, 255), C565(200, 240, 255));
      for (int k = 0; k < 5; k++) {
        int x = (int)pmod(k * 90 - scroll * 0.25f, 400) - 40, y = 40 + (k * 29) % 50;
        spr.fillCircle(x, y, 9, TFT_WHITE);
        spr.fillCircle(x + 12, y - 5, 12, TFT_WHITE);
        spr.fillCircle(x + 25, y, 9, TFT_WHITE);
        spr.fillRect(x, y, 26, 9, TFT_WHITE);
      }
      float co = scroll * 0.5f;
      int base = (int)(co / 26);
      float off = co - base * 26;
      for (int k = -1; k < 14; k++) {
        int idx = k + base + 1000;
        int h = 28 + (idx * 73) % 45;
        int x = k * 26 - (int)off;
        spr.fillRect(x, GROUND - h, 24, h, C565(150, 200, 220));
        for (int yy = GROUND - h + 5; yy < GROUND - 6; yy += 8)
          for (int xx = x + 4; xx < x + 21; xx += 7) spr.fillRect(xx, yy, 3, 4, C565(215, 240, 250));
      }
      float bo = pmod(scroll * 0.8f, 30);
      for (int k = -1; k < 12; k++) spr.fillCircle(k * 30 - (int)bo, GROUND, 15, C565(90, 200, 90));
      for (auto& q : pp) {
        int x = (int)q.x, gt = q.gap - gapH / 2, gb = q.gap + gapH / 2;
        drawPipe(x, 20, gt - 32); drawCap(x, gt - 12);
        drawCap(x, gb); drawPipe(x, gb + 12, GROUND - gb - 12);
      }
      spr.fillRect(0, GROUND, 320, 240 - GROUND, C565(225, 205, 130));
      spr.fillRect(0, GROUND, 320, 6, C565(90, 200, 70));
      float so = pmod(scroll, 16);
      for (int k = -1; k < 22; k++) spr.fillRect(k * 16 - (int)so, GROUND, 8, 6, C565(130, 225, 90));
      spr.drawFastHLine(0, GROUND + 6, 320, C565(150, 120, 60));
      drawBird(BXP, (int)by, dead ? 1 : (started ? t / 2 : t / 4));
      drawParticles(0.25f);
      drawHUD("BIRDY", score, hiScore[4], GAME_COLORS[4]);
      if (!started) txtShadow("PATA A!", 160, 150, 4, TFT_WHITE, MC_DATUM, C565(40, 80, 140), 2);
    };

    while (!dead) {
      frameBegin(); updateButtons();
      if (wantQuit()) { quit = true; break; }
      if (pressed(B_A) || pressed(B_UP)) { started = true; vy = -8.0f; sfx(SFX_SQR, 520, 900, 60); }
      if (started) {
        vy += 0.8f; if (vy > 11) vy = 11;
        by += vy;
        if (by < 30) { by = 30; vy = 0; }
        pspeed = fminf(6.0f, 4.2f + score / 400.0f);
        gapH = imax(62, 82 - (int)(score / 50) * 2);
        for (auto& q : pp) {
          q.x -= pspeed;
          if (q.x < -PW - 6) { q.x += 510; q.gap = random(80, 165); q.scored = false; }
          if (!q.scored && q.x + PW < BXP - 10) {
            q.scored = true; score += 10; sndCoin();
            burst(BXP, by, C565(255, 230, 80), 6, 2.0f);
          }
          int gt = q.gap - gapH / 2, gb = q.gap + gapH / 2;
          if (BXP + 10 > q.x - 3 && BXP - 10 < q.x + PW + 3 && (by - 8 < gt || by + 8 > gb)) dead = true;
        }
        if (by + 9 >= GROUND) { by = GROUND - 9; dead = true; }
        scroll += pspeed;
      } else {
        by = 110 + sinf(t * 0.12f) * 6;
        scroll += 2;
      }
      drawScene(); frameEnd(); t++;
    }
    if (quit) return;
    sndBoom(); shakeT = 8;
    frameBegin(); spr.fillSprite(TFT_WHITE); frameEnd();
    burst(BXP, by, C565(255, 220, 40), 14, 3.0f);
    for (int f = 0; f < 30; f++) {
      frameBegin();
      if (by < GROUND - 9) { vy += 0.9f; by += vy; if (by > GROUND - 9) by = GROUND - 9; }
      drawScene(); frameEnd();
    }
    if (!gameOver(4, score)) return;
  }
}

// =========================================================
//  GAME 6: CHICKEN
// =========================================================
void playChicken() {
  struct Lane { uint8_t type, n; float speed, w, span; float pos[4]; uint16_t col; };
  struct Def  { uint8_t type; float sp, w; uint8_t n; uint16_t col; };
  static const Def DEFS[11] = {
    {0, 0, 0, 0, 0},
    {2,  1.2f, 72, 3, 0},
    {2, -1.6f, 56, 3, 0},
    {2,  1.0f, 96, 2, 0},
    {0, 0, 0, 0, 0},
    {1,  2.2f, 34, 3, C565(255, 70, 80)},
    {1, -1.5f, 62, 2, C565(70, 140, 255)},
    {1,  3.0f, 34, 2, C565(255, 200, 40)},
    {1, -2.4f, 34, 3, C565(200, 80, 255)},
    {0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0}
  };
  for (;;) {
    Lane ln[11];
    int level = 1;
    uint32_t score = 0;
    bool dead = false, quit = false;
    auto setupLanes = [&]() {
      float m = 1.0f + (level - 1) * 0.18f;
      for (int r = 0; r < 11; r++) {
        ln[r].type = DEFS[r].type; ln[r].n = DEFS[r].n; ln[r].speed = DEFS[r].sp * m;
        ln[r].w = DEFS[r].w; ln[r].col = DEFS[r].col; ln[r].span = 320 + DEFS[r].w + 50;
        float off = random(0, 200);
        for (int k = 0; k < ln[r].n; k++) ln[r].pos[k] = -ln[r].w + pmod(off + k * ln[r].span / ln[r].n, ln[r].span);
      }
    };
    float cx = 150, drawY = 220;
    int row = 10, minRow = 10, hopT = 0, t = 0, deathType = 0;
    bool faceLeft = false;
    setupLanes();
    clearParticles();
    playSong(SONG_ACTION);

    auto moveLanes = [&]() {
      for (int r = 0; r < 11; r++) if (ln[r].type)
        for (int k = 0; k < ln[r].n; k++) {
          ln[r].pos[k] += ln[r].speed;
          if (ln[r].pos[k] >= -ln[r].w + ln[r].span) ln[r].pos[k] -= ln[r].span;
          if (ln[r].pos[k] < -ln[r].w) ln[r].pos[k] += ln[r].span;
        }
    };
    auto drawScene = [&](bool showChicken) {
      for (int r = 0; r < 11; r++) {
        int y = 20 + r * 20;
        Lane& L = ln[r];
        if (L.type == 0) {
          spr.fillRect(0, y, 320, 20, (r & 1) ? C565(72, 182, 82) : C565(64, 170, 74));
          for (int k = 0; k < 10; k++) spr.fillRect((k * 67 + r * 29) % 316, y + 3 + (k * 7) % 13, 2, 3, C565(40, 130, 50));
          if (r == 0) {
            for (int k = 0; k < 40; k++) spr.fillRect(k * 8, y, 8, 3, (k & 1) ? TFT_WHITE : C565(30, 30, 30));
            for (int k = 0; k < 8; k++) spr.fillCircle((k * 41 + 13) % 310, y + 12, 2, (k & 1) ? C565(255, 120, 200) : C565(255, 240, 80));
          }
        } else if (L.type == 1) {
          spr.fillRect(0, y, 320, 20, C565(52, 52, 62));
          if (r > 0 && ln[r - 1].type == 1) { for (int x = 0; x < 320; x += 24) spr.fillRect(x, y - 1, 12, 2, C565(230, 230, 230)); }
          else spr.drawFastHLine(0, y, 320, C565(160, 160, 170));
          if (r < 10 && ln[r + 1].type != 1) spr.drawFastHLine(0, y + 19, 320, C565(160, 160, 170));
        } else {
          spr.fillRect(0, y, 320, 20, C565(30, 100, 210));
          for (int k = 0; k < 8; k++) {
            int wx = (int)pmod(k * 45 + t * L.speed * 0.5f, 360) - 20;
            spr.drawFastHLine(wx, y + 4 + (k * 5) % 12, 10, C565(120, 190, 255));
          }
        }
      }
      for (int r = 0; r < 11; r++) {
        Lane& L = ln[r];
        int y = 20 + r * 20;
        for (int k = 0; k < L.n; k++) {
          if (L.type == 1) drawCar((int)L.pos[k], y + 2, (int)L.w, L.col, L.speed > 0);
          else if (L.type == 2) drawLog((int)L.pos[k], y + 3, (int)L.w);
        }
      }
      if (showChicken) {
        float hop = hopT > 0 ? sinf(hopT * PI / 6.0f) * 6.0f : 0;
        drawChicken((int)cx, (int)(drawY - hop), faceLeft);
      }
      drawParticles(0.2f);
      drawHUD("CHICKEN", score, hiScore[5], GAME_COLORS[5]);
      char lb[8]; snprintf(lb, sizeof(lb), "L%d", level);
      txt(lb, 225, 10, 2, C565(0, 230, 255));
    };

    while (!dead) {
      frameBegin(); updateButtons();
      if (wantQuit()) { quit = true; break; }
      if (hopT <= 1) {
        if (pressed(B_UP) && row > 0)          { row--; hopT = 6; sndHop(); }
        else if (pressed(B_DOWN) && row < 10)  { row++; hopT = 6; sndHop(); }
        else if (pressed(B_LEFT) && cx > 0)    { cx = fmaxf(0, cx - 20); faceLeft = true;  hopT = 6; sndHop(); }
        else if (pressed(B_RIGHT) && cx < 300) { cx = fminf(300, cx + 20); faceLeft = false; hopT = 6; sndHop(); }
      }
      moveLanes();
      if (row < minRow) { minRow = row; score += 10; }
      if (row == 0) {
        score += 100 + level * 20;
        level++;
        char b[16]; snprintf(b, sizeof(b), "LEVEL %d", level);
        drawScene(true);
        levelBanner(b, GAME_COLORS[5]);
        setupLanes();
        row = 10; minRow = 10; cx = 150; drawY = 220; hopT = 0;
        clearParticles();
        playSong(SONG_ACTION);
        continue;
      }
      Lane& L = ln[row];
      if (L.type == 1) {
        for (int k = 0; k < L.n; k++)
          if (cx + 16 > L.pos[k] + 2 && cx + 4 < L.pos[k] + L.w - 2) { dead = true; deathType = 1; }
      } else if (L.type == 2) {
        bool on = false;
        for (int k = 0; k < L.n; k++)
          if (cx + 10 > L.pos[k] + 3 && cx + 10 < L.pos[k] + L.w - 3) on = true;
        if (on) cx += L.speed;
        if ((!on && hopT == 0) || cx < -10 || cx > 310) { dead = true; deathType = 2; }
      }
      if (hopT > 0) hopT--;
      drawY += (20 + row * 20 - drawY) * 0.5f;
      drawScene(true); frameEnd(); t++;
    }
    if (quit) return;
    shakeT = 8;
    if (deathType == 2) {
      sndSplash();
      burst(cx + 10, drawY + 10, C565(120, 190, 255), 22, 3.5f);
      burst(cx + 10, drawY + 10, TFT_WHITE, 8, 2.0f);
    } else {
      sndBoom();
      burst(cx + 10, drawY + 10, TFT_WHITE, 24, 4.0f);
      burst(cx + 10, drawY + 10, C565(255, 60, 60), 8, 3.0f);
    }
    for (int f = 0; f < 30; f++) { frameBegin(); moveLanes(); t++; drawScene(false); frameEnd(); }
    if (!gameOver(5, score)) return;
  }
}

// =========================================================
//  MAIN
// =========================================================
void setup() {
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  initButtons();
  prefs.begin("arcade", false);
  volumeLevel = prefs.getUChar("vol2", 2);
  if (volumeLevel > 6) volumeLevel = 2;
  musicEnabled = prefs.getBool("mus", true);
  for (int i = 0; i < 6; i++) {
    char k[6]; snprintf(k, sizeof(k), "hi%d", i);
    hiScore[i] = prefs.getUInt(k, 0);
  }

  bool ok = false;
  if (psramFound()) { spr.setColorDepth(16); ok = spr.createSprite(320, 240) != nullptr; }
  if (!ok) { spr.setColorDepth(8); ok = spr.createSprite(320, 240) != nullptr; }
  if (!ok) {
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawString("Den ftanei h RAM gia sprite!", 20, 110, 2);
    while (true) delay(1000);
  }

  initStars();
  audioInit();
  updateButtons(); updateButtons();
  showSplash();
}

void loop() {
  int game = runMenu();
  switch (game) {
    case 0: playSnake();    break;
    case 1: playBreakout(); break;
    case 2: playTetris();   break;
    case 3: playJumper();   break;
    case 4: playBirdy();    break;
    case 5: playChicken();  break;
  }
}
