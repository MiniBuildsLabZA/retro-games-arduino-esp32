/*
  ROOF RUSH - endless rooftop runner
  Board : Seeed XIAO RP2040 / RP2040 Plus (arduino-pico core)
  Screen: ST7735 1.8" 160x128, Adafruit GFX + Adafruit ST7735

  WIRING (hardware SPI)
  TFT CS -> D1 | RST -> D0 | DC -> D2 | SDA -> D10 | SCK -> D8 | LED -> 3V3
  BUTTON -> BTN_PIN (D7) and GND (uses INPUT_PULLUP)

  sprites.h must provide:
    max1, max2, max3   - 32x32 run frames
    roof1, roof2       - 53x128 buildings
    roof3, roof4       - 70x128 buildings
    roofrush           - 160x128 static background (HUD panel + coin icon baked in)
    heart              - 9x8 life icon
    coin               - 7x8 collectible coin
  Transparent colour is 0xF81F.

  GAMEPLAY
  - 3 lives (hearts). Falling in a gap or hitting a wall costs a heart; you
    respawn on the next roof and blink for a moment. 0 hearts = game over.
  - The score is the number of coins collected.
*/

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include "sprites.h"

#define SOUND_ENABLED 1        // 0 = compile without sound (sound_assets.h not needed yet)
#if SOUND_ENABLED
#include <I2S.h>               // arduino-pico built-in PIO I2S
#include "sfx_data.h"
#endif

#define TFT_CS   D1
#define TFT_RST  D0
#define TFT_DC   D2
#define BTN_PIN  D7            // change to whichever pin your jump button uses

#define SCR_W 160
#define SCR_H 128
#define KEY_COLOR 0xF81F

// ---- sprite names: rename to match your sprites.h ----------------------------
// The HUD panel and the coin icon are already part of the roofrush background.
#define HEART_SPRITE love     // 9x8 life icon
#define COIN_SPRITE  coin      // 7x8 collectible

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 *canvas;
uint16_t *fb;

/////////////////////////////// Tunables ///////////////////////////////////////
const int16_t PLAYER_X  = 24;      // fixed screen position
const int16_t PLAYER_W  = 32;
const int16_t PLAYER_H  = 32;
const int16_t FOOT_L    = 10;      // feet hitbox inside the 32px sprite
const int16_t FOOT_R    = 22;

const float GRAVITY     = 900.0f;  // px/s^2
const float JUMP_V      = -260.0f; // px/s  (apex ~37px, air time ~0.58s)
const float SPEED_START = 80.0f;   // px/s world scroll
const float SPEED_MAX   = 170.0f;
const float SPEED_ACCEL = 2.5f;    // px/s gained every second
const float BG_PARALLAX = 0.0f;    // 0 = static background, 0.25 = slow drift

const uint16_t ANIM_MS   = 100;    // run frame time
const uint16_t COYOTE_MS = 80;     // can still jump just after leaving a roof
const uint16_t BUFFER_MS = 100;    // early jump press is remembered
const float    AIR_TIME  = 2.0f * (-JUMP_V) / GRAVITY;

// Random rooftop height (y of the roof surface), relative to the previous roof
const int16_t TOP_MIN     = 50;
const int16_t MIN_VISIBLE = 32;                    // px of every building kept on screen
const int16_t TOP_MAX     = SCR_H - MIN_VISIBLE;
const int16_t MAX_RISE    = 22;    // max step UP   (jump apex is ~37px)
const int16_t MAX_DROP    = 35;    // max step DOWN
const int16_t START_TOP   = 84;

// Lives
const uint8_t  MAX_LIVES   = 3;
const uint16_t INVULN_MS   = 1200; // blink time after losing a heart (walls ignored)

// HUD layout (pixel positions)
const int16_t HEART_X = 28, HEART_Y = 9, HEART_W = 9, HEART_H = 8, HEART_STEP = 10;
const int16_t COUNT_X = 37, COUNT_Y = 18;          // coin counter text (next to coin icon at 28,18)

// Collectible coins
const int16_t COIN_W = 7, COIN_H = 8;
const int16_t COIN_STEP = 12;      // spacing inside a row of coins
const int16_t COIN_LOW  = 14;      // row hovering above roof: collected just by running
const int16_t COIN_HIGH = 36;      // row high above roof: needs a jump
const uint8_t COIN_CHANCE = 70;    // % of buildings that get a coin row

// 4 building types
const int16_t ROOF_W[4] = {53, 53, 70, 70};
const uint16_t* roofSprites[4] = {roof1, roof2, roof3, roof4};
// Transparent rows at the top of each sprite before the rooftop starts.
const int16_t ROOF_PAD[4] = {0, 0, 0, 0};

const uint16_t* maxRunFrames[3] = {max1, max2, max3};

/////////////////////////////// State //////////////////////////////////////////
struct Building { float x; int16_t top; uint8_t type; bool active; };
#define MAX_B 6
Building bld[MAX_B];

struct Coin { float x; int16_t y; bool active; };
#define MAX_C 14
Coin coins[MAX_C];

float    playerY, vy;
bool     onGround;
uint8_t  runFrame;
uint32_t lastAnimMs, lastGroundMs, jumpPressMs, lastTickMs, deadMs, invulnUntil;

float    speed;
uint8_t  lives;
uint16_t coinCount = 0, bestCoins = 0;
float    bgX = 0;
bool     gameOver = false;
bool     btnPrev = false, btnEdge = false;

/////////////////////////////// Sound (runs on core 1) /////////////////////////
// MAX98357 wiring:  BCLK -> I2S_BCLK_PIN, LRC -> the NEXT GPIO after BCLK (automatic),
//                   DIN  -> I2S_DATA_PIN, VIN -> 5V (or 3V3), GND -> GND, speaker on +/-.
// Don't reuse TFT pins (D0 D1 D2 D8 D10) or the button pin.
#define I2S_BCLK_PIN  D4       // GPIO6  -> LRC becomes GPIO7 (D5)
#define I2S_DATA_PIN  D6       // GPIO0
#define SFX_RATE      16000    // sample rate of the arrays in sound_assets.h
#define SFX_VOLUME    20      // 0..256 master volume (8 ohm speakers get loud, start lower)

enum SfxId : uint8_t { SFX_JUMP, SFX_COIN, SFX_RESPAWN, SFX_GAMEOVER, SFX_COUNT };

#if SOUND_ENABLED
// ---- PLACEHOLDERS: replace with the array names from sound_assets.h ------------
// (unsigned 8-bit uint8_t, silence = 128, mono, 16 kHz; must be real arrays so sizeof() works)
#define SND_JUMP_DATA      jumpsfx_raw
#define SND_COIN_DATA      coinsfx_raw
#define SND_RESPAWN_DATA   fallsfx_raw
#define SND_GAMEOVER_DATA  losesfx_raw
// --------------------------------------------------------------------------------

struct SfxClip { const uint8_t *data; uint32_t len; };
const SfxClip SFX_CLIPS[SFX_COUNT] = {
  { SND_JUMP_DATA,     sizeof(SND_JUMP_DATA)     / sizeof(uint8_t) },
  { SND_COIN_DATA,     sizeof(SND_COIN_DATA)     / sizeof(uint8_t) },
  { SND_RESPAWN_DATA,  sizeof(SND_RESPAWN_DATA)  / sizeof(uint8_t) },
  { SND_GAMEOVER_DATA, sizeof(SND_GAMEOVER_DATA) / sizeof(uint8_t) }
};

// core 0 (game) -> core 1 (audio) event queue: one producer, one consumer, no locks
#define SFXQ_SIZE 16
volatile uint8_t sfxQ[SFXQ_SIZE];
volatile uint8_t sfxHead = 0, sfxTail = 0;

void sfxPlay(SfxId id) {                       // call from the game: never blocks
  uint8_t next = (sfxHead + 1) % SFXQ_SIZE;
  if (next == sfxTail) return;                 // queue full: drop the sound
  sfxQ[sfxHead] = id;
  __sync_synchronize();
  sfxHead = next;
}

// ---- everything below is touched by core 1 only ----
#define SFX_VOICES 3                           // sounds can overlap (e.g. jump + coin)
struct Voice { const uint8_t *data; uint32_t pos, len; };
Voice voices[SFX_VOICES];
I2S i2s(OUTPUT);

void startSfx(uint8_t id) {
  if (id == SFX_GAMEOVER)                      // game over cuts everything else
    for (uint8_t v = 0; v < SFX_VOICES; v++) { voices[v].pos = 0; voices[v].len = 0; }

  uint8_t slot = 0;
  uint32_t bestRemain = 0xFFFFFFFF;            // use a free voice, else steal the one nearest its end
  for (uint8_t v = 0; v < SFX_VOICES; v++) {
    uint32_t remain = (voices[v].pos < voices[v].len) ? voices[v].len - voices[v].pos : 0;
    if (remain < bestRemain) { bestRemain = remain; slot = v; }
  }
  voices[slot] = { SFX_CLIPS[id].data, 0, SFX_CLIPS[id].len };
}

void setup1() {
  i2s.setBCLK(I2S_BCLK_PIN);                   // LRC = BCLK + 1
  i2s.setDATA(I2S_DATA_PIN);
  i2s.setBitsPerSample(16);
  // i2s.setBuffers(6, 64);                    // optional: bigger buffers if you hear crackle
  i2s.begin(SFX_RATE);
}

void loop1() {
  while (sfxTail != sfxHead) {                 // pick up new sound requests
    startSfx(sfxQ[sfxTail]);
    sfxTail = (sfxTail + 1) % SFXQ_SIZE;
  }

  int32_t mix = 0;                             // mix all playing voices, one sample
  for (uint8_t v = 0; v < SFX_VOICES; v++)
    if (voices[v].pos < voices[v].len)
      mix += ((int32_t)voices[v].data[voices[v].pos++] - 128) * 256;   // uint8 (silence=128) -> signed 16-bit

  mix = (mix * SFX_VOLUME) >> 8;
  if (mix > 32767) mix = 32767;
  if (mix < -32768) mix = -32768;

  i2s.write((int16_t)mix);                     // left  (blocks until there is room: paces the loop)
  i2s.write((int16_t)mix);                     // right
}
#else
void sfxPlay(SfxId) {}                         // sound disabled: calls do nothing
#endif

/////////////////////////////// Drawing ////////////////////////////////////////
static void blit(int16_t x, int16_t y, const uint16_t *bm, int16_t w, int16_t h) {
  for (int16_t j = 0; j < h; j++) {
    int16_t sy = y + j;
    if (sy < 0 || sy >= SCR_H) continue;
    for (int16_t i = 0; i < w; i++) {
      int16_t sx = x + i;
      if (sx < 0 || sx >= SCR_W) continue;
      uint16_t c = bm[j * w + i];
      if (c != KEY_COLOR) fb[sy * SCR_W + sx] = c;
    }
  }
}

void drawBackground() {
  int16_t cam = (int16_t)bgX;
  int16_t split = SCR_W - cam;
  for (int16_t y = 0; y < SCR_H; y++) {
    memcpy(&fb[y * SCR_W], &roofrush[y * SCR_W + cam], split * 2);
    if (cam) memcpy(&fb[y * SCR_W + split], &roofrush[y * SCR_W], cam * 2);
  }
}

void drawHUD() {
  // panel + coin icon come from the background image; only hearts and the number are drawn
  for (uint8_t i = 0; i < lives; i++)                     // one heart per remaining try
    blit(HEART_X + i * HEART_STEP, HEART_Y, HEART_SPRITE, HEART_W, HEART_H);

  canvas->setTextSize(1);
  canvas->setTextColor(0xFFFF);
  canvas->setCursor(COUNT_X, COUNT_Y);
  canvas->print(coinCount);
}

void render() {
  uint32_t now = millis();
  drawBackground();

  for (uint8_t i = 0; i < MAX_B; i++) {
    if (!bld[i].active) continue;
    int16_t drawY = bld[i].top - ROOF_PAD[bld[i].type];
    int16_t rows  = min((int16_t)128, (int16_t)(SCR_H - drawY));
    blit((int16_t)bld[i].x, drawY, roofSprites[bld[i].type], ROOF_W[bld[i].type], rows);
  }

  for (uint8_t i = 0; i < MAX_C; i++)
    if (coins[i].active) blit((int16_t)coins[i].x, coins[i].y, COIN_SPRITE, COIN_W, COIN_H);

  bool blinkHide = (now < invulnUntil) && ((now / 100) & 1);
  if (!blinkHide) {
    const uint16_t *frame = onGround ? maxRunFrames[runFrame] : maxRunFrames[1];
    blit(PLAYER_X, (int16_t)playerY, frame, PLAYER_W, PLAYER_H);
  }

  drawHUD();
}

void pushFrame() {
  tft.startWrite();
  tft.setAddrWindow(0, 0, SCR_W, SCR_H);
  tft.writePixels(fb, SCR_W * SCR_H, true, false);
  tft.endWrite();
}

/////////////////////////////// Game logic /////////////////////////////////////
bool overFeet(const Building &b) {
  int16_t footL = PLAYER_X + FOOT_L, footR = PLAYER_X + FOOT_R;
  return b.x < footR && b.x + ROOF_W[b.type] > footL;
}

// a short row of coins on top of a freshly spawned building
void spawnCoins(float bx, int16_t top, uint8_t type) {
  if (random(100) >= COIN_CHANCE) return;
  int16_t w = ROOF_W[type];
  int n = random(2, 4);                                          // 2 or 3 coins
  int16_t maxStart = w - 6 - (n - 1) * COIN_STEP - COIN_W;
  if (maxStart < 6) maxStart = 6;
  float sx = bx + random(6, maxStart + 1);
  int16_t y = random(2) ? (top - COIN_HIGH) : (top - COIN_LOW);
  for (int k = 0; k < n; k++) {
    for (uint8_t i = 0; i < MAX_C; i++) {
      if (!coins[i].active) { coins[i] = { sx + k * COIN_STEP, y, true }; break; }
    }
  }
}

// keeps adding buildings on the right until the screen edge is covered
void spawnBuildings() {
  for (;;) {
    float edge = -1000;
    int16_t lastTop = START_TOP;
    int8_t freeSlot = -1;
    for (uint8_t i = 0; i < MAX_B; i++) {
      if (bld[i].active) {
        float e = bld[i].x + ROOF_W[bld[i].type];
        if (e > edge) { edge = e; lastTop = bld[i].top; }
      } else freeSlot = i;
    }
    if (edge >= SCR_W + 40 || freeSlot < 0) return;

    int maxGap = constrain((int)(speed * AIR_TIME * 0.7f), 20, 64);   // always jumpable
    float gap = random(14, maxGap + 1);
    int16_t top = constrain(lastTop + (int16_t)random(-MAX_RISE, MAX_DROP + 1), TOP_MIN, TOP_MAX);
    uint8_t type = random(4);
    bld[freeSlot] = { edge + gap, top, type, true };
    spawnCoins(edge + gap, top, type);
  }
}

void resetGame() {
  for (uint8_t i = 0; i < MAX_B; i++) bld[i].active = false;
  for (uint8_t i = 0; i < MAX_C; i++) coins[i].active = false;
  // two joined roofs at the same height so the player has room to start
  bld[0] = { -20, START_TOP, 0, true };
  bld[1] = { -20 + ROOF_W[0], START_TOP, 2, true };

  speed = SPEED_START; bgX = 0;
  lives = MAX_LIVES; coinCount = 0; invulnUntil = 0;
  playerY = START_TOP - PLAYER_H;
  vy = 0; onGround = true; runFrame = 0;
  lastAnimMs = lastGroundMs = lastTickMs = millis();
  jumpPressMs = 0;
  gameOver = false;
  spawnBuildings();
}

void crash() {
  sfxPlay(SFX_GAMEOVER);
  gameOver = true;
  deadMs = millis();
  if (coinCount > bestCoins) bestCoins = coinCount;
}

// put the player back on the next roof that has enough runway
void respawn() {
  uint32_t now = millis();
  int16_t footL = PLAYER_X + FOOT_L, footR = PLAYER_X + FOOT_R;
  int8_t best = -1, rightmost = -1;
  float bestX = 1e9f, rightX = -1e9f;
  for (uint8_t i = 0; i < MAX_B; i++) {
    if (!bld[i].active) continue;
    if (bld[i].x > rightX) { rightX = bld[i].x; rightmost = i; }
    if (bld[i].x + ROOF_W[bld[i].type] >= footR + 40 && bld[i].x < bestX) { bestX = bld[i].x; best = i; }
  }
  if (best < 0) best = rightmost;
  if (best < 0) { resetGame(); return; }

  // if that roof is still ahead of the player, slide the whole world left to bring it under them
  float shift = bld[best].x - (footL - 8);
  if (shift > 0) {
    for (uint8_t i = 0; i < MAX_B; i++) if (bld[i].active) bld[i].x -= shift;
    for (uint8_t i = 0; i < MAX_C; i++) if (coins[i].active) coins[i].x -= shift;
  }
  playerY = bld[best].top - PLAYER_H;
  vy = 0; onGround = true;
  lastGroundMs = now; jumpPressMs = 0;
  invulnUntil = now + INVULN_MS;
  spawnBuildings();
}

void loseLife() {
  if (lives > 0) lives--;
  if (lives == 0) crash();
  else { sfxPlay(SFX_RESPAWN); respawn(); }
}

void updateGame(float dt) {
  uint32_t now = millis();

  speed = min(SPEED_MAX, speed + SPEED_ACCEL * dt);
  bgX += speed * BG_PARALLAX * dt;
  while (bgX >= SCR_W) bgX -= SCR_W;

  // scroll roofs and coins right -> left
  for (uint8_t i = 0; i < MAX_B; i++) {
    if (!bld[i].active) continue;
    bld[i].x -= speed * dt;
    if (bld[i].x + ROOF_W[bld[i].type] < 0) bld[i].active = false;
  }
  for (uint8_t i = 0; i < MAX_C; i++) {
    if (!coins[i].active) continue;
    coins[i].x -= speed * dt;
    if (coins[i].x + COIN_W < 0) coins[i].active = false;
  }
  spawnBuildings();

  // jump (buffered press + coyote time)
  if (jumpPressMs && now - jumpPressMs <= BUFFER_MS &&
      (onGround || now - lastGroundMs <= COYOTE_MS)) {
    vy = JUMP_V; onGround = false;
    sfxPlay(SFX_JUMP);
    jumpPressMs = 0; lastGroundMs = 0;
  }

  // physics
  float prevFeet = playerY + PLAYER_H;
  if (!onGround) { vy += GRAVITY * dt; playerY += vy * dt; }
  float feet = playerY + PLAYER_H;

  // landing on a roof from above
  bool landed = false;
  if (!onGround && vy >= 0) {
    for (uint8_t i = 0; i < MAX_B; i++) {
      if (!bld[i].active || !overFeet(bld[i])) continue;
      int16_t top = bld[i].top;
      if (prevFeet <= top + 2 && feet >= top) {
        playerY = top - PLAYER_H; feet = top; vy = 0;
        onGround = true; landed = true;
        break;
      }
    }
  }

  // still supported? (ran off the edge -> start falling)
  if (onGround && !landed) {
    bool supported = false;
    for (uint8_t i = 0; i < MAX_B; i++)
      if (bld[i].active && overFeet(bld[i]) && fabsf(feet - bld[i].top) < 1.5f) supported = true;
    if (!supported) { onGround = false; vy = 0; }
  }
  if (onGround) lastGroundMs = now;

  // hit the side of a taller roof (ignored while blinking after a respawn)
  if (now >= invulnUntil) {
    for (uint8_t i = 0; i < MAX_B; i++)
      if (bld[i].active && overFeet(bld[i]) && feet > bld[i].top + 5) { loseLife(); return; }
  }

  // fell into a gap
  if (playerY > SCR_H) { loseLife(); return; }

  // collect coins (body box vs coin box)
  float bx0 = PLAYER_X + 8, bx1 = PLAYER_X + PLAYER_W - 8;
  float by0 = playerY + 6,  by1 = playerY + PLAYER_H;
  for (uint8_t i = 0; i < MAX_C; i++) {
    if (!coins[i].active) continue;
    if (coins[i].x < bx1 && coins[i].x + COIN_W > bx0 &&
        coins[i].y < by1 && coins[i].y + COIN_H > by0) {
      coins[i].active = false;
      coinCount++;
      sfxPlay(SFX_COIN);
    }
  }

  // run animation: 100 ms per frame
  if (onGround && now - lastAnimMs >= ANIM_MS) {
    lastAnimMs += ANIM_MS;
    if (now - lastAnimMs > ANIM_MS) lastAnimMs = now;   // resync after a hiccup
    runFrame = (runFrame + 1) % 3;
  }
}

/////////////////////////////// Arduino ////////////////////////////////////////
void setup() {
  pinMode(BTN_PIN, INPUT_PULLUP);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);                 // 160 x 128 landscape
  // tft.setSPISpeed(40000000);       // optional: try for a higher frame rate
  tft.fillScreen(ST77XX_BLACK);

  canvas = new GFXcanvas16(SCR_W, SCR_H);
  fb = canvas->getBuffer();

  randomSeed(rp2040.hwrand32());      // don't analogRead(A0): that is the TFT RST pin
  resetGame();
}

void loop() {
  // button edge (LOW = pressed)
  bool down = (digitalRead(BTN_PIN) == LOW);
  btnEdge = down && !btnPrev;
  btnPrev = down;

  if (gameOver) {
    if (btnEdge && millis() - deadMs > 500) resetGame();
    else return;
  }

  if (btnEdge) jumpPressMs = millis();

  uint32_t now = millis();
  float dt = (now - lastTickMs) / 1000.0f;
  if (dt < 0.016f) return;            // ~60 fps cap, real rate limited by SPI push
  if (dt > 0.05f) dt = 0.05f;
  lastTickMs = now;

  updateGame(dt);
  render();

  if (gameOver) {
    canvas->setTextColor(0xFFFF);
    canvas->setTextSize(2);
    canvas->setCursor(26, 38);
    canvas->print("GAME OVER");
    canvas->setTextSize(1);
    canvas->setCursor(46, 62);
    canvas->print("Coins: ");
    canvas->print(coinCount);
    canvas->setCursor(46, 74);
    canvas->print("Best:  ");
    canvas->print(bestCoins);
    canvas->setCursor(34, 90);
    canvas->print("Press to retry");
  }
  pushFrame();
}
