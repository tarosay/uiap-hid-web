/**
 * HidGraph_HC-SR04 — HC-SR04（超音波センサ）の距離を HID Graph に表示
 *
 * ボード: HID ProMicro CH32V003
 * USB:   Keyboard+Mouse+WebHID（Tools → USB）
 * 対応ページ: hid-graph.html
 *
 * HC-SR04 の距離を 50 ms ごとに「dist[mm]:値」の形で送ります。
 * 反射が返ってこなかったとき（タイムアウト）は「nodata」を送ります。
 * HID Graph の「＋変化」で距離の変化を確認できます。
 *
 * 配線: TRIG → PC1、ECHO → PC2
 */

#include <WebHID.h>
#include "Hid.h"

#define PERIOD_MS       50        // 距離を送る間隔 [ms]
#define PIN_TRIG        5         // PC1
#define PIN_ECHO        11        // PC2
#define ECHO_TIMEOUT_US 30000UL   // 反射を待つ時間 [us]（30 ms）

static uint32_t lastMs;

// HC-SR04 のパルス幅から距離 [mm] を求める。
// 受信できなければ 0 を返す。
static unsigned measureMm(void) {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  uint32_t us = pulseIn(PIN_ECHO, HIGH, ECHO_TIMEOUT_US);
  return (us == 0) ? 0 : (unsigned)(us * 10UL / 58UL);
}

void setup() {
  WebHID.begin();

  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);

  hid.WaitAvailable();  // ブラウザ接続待ち
  hid.Clear();          // HID Graph の記録を消して、0 から始める

  lastMs = millis();
}

void loop() {
  uint32_t now = millis();
  if ((uint32_t)(now - lastMs) < PERIOD_MS) return;
  lastMs = now;

  unsigned mm = measureMm();
  if (mm == 0) {
    hid.Println("nodata");
  } else {
    hid.Print("dist[mm]:");
    hid.Println((int)mm);
  }
}
