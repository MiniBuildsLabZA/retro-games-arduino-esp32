# 🏃 Roof Rush

A rooftop endless runner built for the Seeed XIAO RP2040 Plus and a 160×128 ST7735 TFT display.

[![Roof Rush — watch the demo](../covers/roofrush.jpg)](https://www.youtube.com/watch?v=YOUR_VIDEO_ID)

> **Demo:** [Watch Roof Rush on YouTube](https://www.youtube.com/watch?v=YOUR_VIDEO_ID)

## About

Roof Rush is a complete pixel-art arcade game written in C++ for the Arduino RP2040 core. The player runs across rooftops, jumps over gaps, avoids tall building walls, and collects coins.

The game includes:

- Three animated running sprites
- Coyote-time and buffered jump inputs
- Random rooftop heights and gaps
- Four building styles
- Coin collectibles and high-score tracking
- Three-life system with respawning
- Invulnerability blinking after losing a life
- A scrolling background
- Jump, coin, fall, and game-over sound effects
- Dual-core I2S audio playback on RP2040

## How It Works

The game uses a fixed player position near the left of the screen while buildings and coins move from right to left.

- `jumpPressMs` temporarily remembers jump input.
- Coyote time allows jumping briefly after leaving a roof.
- Gravity applies vertical movement to the player.
- The game checks for rooftop landing and wall collisions.
- Buildings are randomly generated beyond the right edge of the display.
- Speed increases gradually until `SPEED_MAX` is reached.
- Falling or hitting a wall removes one life.
- The game restarts after the player loses all three lives.
- Sound requests are queued from core 0 and played by core 1 over I2S.

## Required Hardware

| Part | Recommended |
|---|---|
| Microcontroller | [Seeed Studio XIAO RP2040 Plus](https://www.seeedstudio.com/affiliate-placeholder) |
| Display | ST7735 1.8-inch TFT, 160×128 |
| Button | Normally-open tactile push button |
| Optional amplifier | MAX98357A I2S amplifier module |
| Optional speaker | 3–8 Ω small speaker |
| Wires | 22–28 AWG jumper wires |
| USB cable | USB-C data cable |

### ⚠️ Affiliate Disclosure

Some links on this page are affiliate links. If you purchase through these links, Mini Builds may earn a small commission at no additional cost to you.

## TFT Wiring

| TFT pin | XIAO RP2040 pin |
|---|---:|
| CS | D1 |
| RST | D0 |
| DC | D2 |
| SDA / MOSI | D10 |
| SCK | D8 |
| LED | 3V3 |
| GND | GND |
| VCC | 3V3 |

```text
XIAO RP2040                    ST7735 TFT
───────────                    ──────────
D1 / GPIO?  ─────────────────► CS
D0 / GPIO?  ─────────────────► RST
D2 / GPIO?  ─────────────────► DC
D10         ─────────────────► SDA / MOSI
D8          ─────────────────► SCK
3V3         ─────────────────► LED
3V3         ─────────────────► VCC
GND         ─────────────────► GND
```

## Jump Button Wiring

| Component | XIAO RP2040 pin |
|---|---:|
| Button one side | D7 |
| Button other side | GND |

The button uses `INPUT_PULLUP`, so no external pull-up resistor is required.

## Optional Audio Wiring

| MAX98357A pin | XIAO RP2040 pin |
|---|---:|
| BCLK | D4 / GPIO6 |
| LRC | D5 / GPIO7 |
| DIN | D6 / GPIO0 |
| VIN | 3V3 or 5V |
| GND | GND |

Do not reuse any TFT or jump-button pins for the speaker circuit.

## Arduino IDE Setup

1. Install the **Arduino IDE**.
2. Open **Boards Manager**.
3. Search for and install **Raspberry Pi Pico/RP2040** support.
   - For this project, use the **Earle Philhower / arduino-pico** core.
4. Install these libraries from Library Manager:
   - Adafruit GFX Library
   - Adafruit ST7735 and ST7796S Library
5. Connect the XIAO RP2040 Plus by USB.
6. Select the appropriate XIAO RP2040 board.
7. Select the USB serial port.
8. Open `RoofRush.ino`.
9. Verify or compile the sketch.

## Required Libraries

- `Adafruit_GFX.h`
- `Adafruit_ST7735.h`
- `SPI.h`
- Built-in RP2040 `I2S.h`
- `sprites.h`
- `sfx_data.h`

Useful links:

- [Arduino IDE](https://www.arduino.cc/en/software)
- [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library)
- [Adafruit ST7735 Library](https://github.com/adafruit/Adafruit-ST7735-Library)
- [arduino-pico Core](https://github.com/earlephilhower/arduino-pico)

## Files

| File | Purpose |
|---|---|
| `RoofRush.ino` | Main game, physics, rendering, input, and audio code |
| `sprites.h` | Player, rooftop, coin, heart, and background sprite data |
| `sfx_data.h` | Generated 16 kHz unsigned 8-bit sound samples |

Keep all three files in the same sketch folder.

## Audio Setup

Audio is optional. To enable it, keep:

```cpp
#define SOUND_ENABLED 1
```

To compile without sound, change it to:

```cpp
#define SOUND_ENABLED 0
```

The generated arrays in `sfx_data.h` use 16 kHz, 8-bit mono data with silence represented by `128`.

The default I2S pins are:

- BCLK: D4 / GPIO6
- LRC: D5 / GPIO7
- DIN: D6 / GPIO0

These can be changed near the top of `RoofRush.ino`.

## Running the Game

1. Wire the TFT display and button.
2. Add `sprites.h` and `sfx_data.h` beside `RoofRush.ino`.
3. Install the required Arduino libraries.
4. Select the XIAO RP2040 board and COM port.
5. Upload the sketch.
6. Press D7 to jump.
7. Collect coins and try to keep all three lives.

## Controls

| Input | Action |
|---|---|
| D7 press | Jump |
| D7 press after game over | Start a new game |

## Source Structure

- `setup()` initializes the TFT, frame buffer, random generator, and first game state.
- `loop()` reads input and performs fixed-rate game updates.
- `updateGame()` moves buildings, applies physics, detects collisions, and collects coins.
- `render()` draws the background, buildings, coins, player, and HUD.
- `pushFrame()` transfers the 160×128 framebuffer to the ST7735.

## Customization

Useful values near the top of `RoofRush.ino` include:

| Setting | Description |
|---|---|
| `GRAVITY` | Player falling acceleration |
| `JUMP_V` | Initial upward jump velocity |
| `SPEED_START` | Starting world-scroll speed |
| `SPEED_MAX` | Maximum scrolling speed |
| `MAX_RISE` | Maximum upward rooftop step |
| `MAX_DROP` | Maximum downward rooftop step |
| `COIN_CHANCE` | Percentage chance of coin rows |
| `INVULN_MS` | Respawn invulnerability duration |
| `SFX_VOLUME` | I2S speaker volume |

## Troubleshooting

### Display stays blank

- Verify CS, DC, RST, SDA, and SCK wiring.
- Confirm that `TFT_CS`, `TFT_DC`, and `TFT_RST` match the physical pins.
- Make sure the display uses the ST7735 controller.
- Try the alternate ST7735 initialization type if required by the panel.

### Button does not jump

- Verify D7 connects to GND when pressed.
- Confirm that D7 is configured as `INPUT_PULLUP`.
- Check for a loose jumper or damaged switch.

### Compilation reports missing sprites

Make sure `sprites.h` is saved beside `RoofRush.ino`.

### Compilation reports missing sound definitions

Either install `sfx_data.h` beside the sketch or set:

```cpp
#define SOUND_ENABLED 0
```

## Related Products

- [XIAO RP2040 Plus](https://www.seeedstudio.com/Seeed-Studio-XIAO-RP2040-Plus-p-6932.html?sensecap_affiliate=Rnxy6Vk&referring_service=link)
- [ST7735 1.8-inch TFT display](https://www.amazon.com/s?k=ST7735+1.8+inch+160x128+TFT)
- [MAX98357A I2S amplifier](https://www.amazon.com/s?k=MAX98357A+I2S+amplifier)
- [Tactile push buttons](https://www.amazon.com/s?k=tactile+push+button+arduino)

Replace or add your exact affiliate links before publishing.

## Brand Social Links

- [Mini Builds on YouTube](https://www.youtube.com/@minibuildslabza)
- [Mini Builds on GitHub](https://github.com/MiniBuildsLabZA)
- [Mini Builds on Instagram](https://www.instagram.com/minibuildslabza)
- [Mini Builds on TikTok](https://www.tiktok.com/@minibuildslabza)

Verify the exact channel and username links before publication.

## Repository

- [Source code](RoofRush.ino)
- [Sprite assets](sprites.h)
- [Sound data](sfx_data.h)
- [Main repository](https://github.com/MiniBuildsLabZA/retro-games-arduino-esp32)

## License

Educational and hobby use. Check individual asset and library licenses before commercial redistribution.

---

Built by **MiniBuildsLabZA**
