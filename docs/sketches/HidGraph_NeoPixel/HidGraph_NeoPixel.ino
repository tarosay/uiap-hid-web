/**
 * HidGraph_NeoPixel — はずむボールの高さを HID Graph に表示し、NeoPixel の色でも見せる
 *
 * ボード: HID ProMicro CH32V003
 * USB:   Keyboard+Mouse+WebHID（Tools → USB）
 * 対応ページ: hid-graph.html
 *
 * 動作:
 *   HidGraph（はずむボール）と同じ計算を、SLOW 倍のスローモーションで進めて、
 *   高さを 50 ms ごとに「h[mm]:値」の形で送ります。床に当たった時は "bounce"、
 *   落とし直す時は "drop" を送ります。
 *   送る間隔はそのままで、1 回に進める時間を 1/SLOW にしています（SLOW = 4 なら、
 *   1 m から床まで約 1.8 秒）。そのため HID Graph の「＋変化」で出る加速度は、
 *   重力の 1/SLOW² （SLOW = 4 なら -9800 / 16 ≒ -613 mm/s²）あたりになります。
 *   送るたびに、高さに合わせて NeoPixel の色を変えます。
 *   色は段に区切らず、高さに比例して連続で変わります。
 *     0 mm（床）青 → 水色 → 緑 → 黄 → 1000 mm 赤
 *   はずむたびに頂点が低くなるので、頂点の色も赤 → 橙 → 黄緑 → 緑 … とずれていきます。
 *   （100 mm より下の小さなはずみは、どれも青に近い色になります）
 *
 * 配線:
 *   WS2812B DIN → pin 8（PC6 / SPI1 MOSI）※このピンに固定
 *   WS2812B VCC → 5V（または 3.3V）、GND → GND
 *
 * NeoPixelmin は光らせる信号を SPI1 で作るので、show() の間も割り込みを止めません。
 * USB（ソフトウェアで動いている）と一緒に使えます。
 */

#include <WebHID.h>
#include "Hid.h"

#define LED_COUNT  1       // つないだ LED の個数
#define NEOPIXELMIN_MAX_LEDS LED_COUNT
#include <NeoPixelmin.h>

#define PERIOD_MS  50      // 高さを送る間隔 [ms]
#define DROP_UM    1000000 // 落とす高さ [µm]（= 1 m）
#define DROP_MM    1000    // 落とす高さ [mm]（色の赤の端）
#define GRAVITY    9800    // 重力加速度 [mm/s²]
#define SLOW       4       // スローモーションの倍率（1 で HidGraph と同じ速さ）

NeoPixelmin pixels(LED_COUNT, NEOPIXELMIN_PIN, NEO_GRB + NEO_KHZ800);

static int32_t  h;         // 高さ [µm]
static int32_t  v;         // 速度 [mm/s]（上向きが +）
static uint32_t lastMs;

// 高さ [mm] から色を決めて、全部の LED に出す。
// 0〜DROP_MM を 0〜1020 に広げ、255 ずつの 4 区間で色を移していく。
static void showHeight(int32_t mm) {
  if (mm < 0) mm = 0;
  if (mm > DROP_MM) mm = DROP_MM;
  uint16_t t = (uint16_t)(mm * 1020 / DROP_MM);
  uint8_t r, g, b;
  if (t < 255)      { r = 0;       g = t;               b = 255; }             // 青 → 水色
  else if (t < 510) { r = 0;       g = 255;             b = 255 - (t - 255); } // 水色 → 緑
  else if (t < 765) { r = t - 510; g = 255;             b = 0; }               // 緑 → 黄
  else              { r = 255;     g = 255 - (t - 765); b = 0; }               // 黄 → 赤
  for (uint16_t i = 0; i < LED_COUNT; i++) pixels.setPixelColor(i, r, g, b);
  pixels.show();
}

void setup() {
  WebHID.begin();
  pixels.begin();
  pixels.setBrightness(25);  // 明るさ 0〜255（25 で約 10%）
  pixels.show();             // 接続を待つ間は消しておく

  hid.WaitAvailable();  // ブラウザ接続待ち
  hid.Clear();          // HID Graph の記録を消して、0 から始める

  h = DROP_UM;
  v = 0;
  lastMs = millis();
  hid.Println("drop");
  showHeight(h / 1000);
}

void loop() {
  uint32_t now = millis();
  int32_t dt = (int32_t)(now - lastMs);   // 前回からの時間 [ms]
  if (dt < PERIOD_MS) return;
  lastMs = now;

  // 速度と高さを、dt / SLOW だけ進める（スローモーション）
  // 掛け算が int32_t からあふれないように、時間は 100 µs 単位で持つ
  int32_t st = dt * 10 / SLOW;     // 進める時間 [100 µs]（dt = 50 ms なら 125）
  v -= GRAVITY * st / 10000;       // [mm/s²] × [100 µs] / 10000 = [mm/s]
  h += v * st / 10;                // [mm/s] × [100 µs] / 10 = [µm]

  if (h <= 0) {
    // 床に当たった。はね返りで速さが 8 割になる
    h = -h;
    v = -v * 8 / 10;
    if (v < 800) {
      // ほとんどはずまなくなったら、落とし直す
      h = DROP_UM;
      v = 0;
      hid.Println("drop");
    } else {
      hid.Println("bounce");
    }
  }

  hid.Print("h[mm]:");
  hid.Println((int)(h / 1000));
  showHeight(h / 1000);
}
