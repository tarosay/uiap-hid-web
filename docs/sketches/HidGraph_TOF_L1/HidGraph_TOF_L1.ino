/**
 * HidGraph_TOF_L1 — VL53L1X（TOF センサ）の距離を HID Graph に表示
 *
 * ボード: HID ProMicro CH32V003
 * USB:   Keyboard+Mouse+WebHID（Tools → USB）
 * 対応ページ: hid-graph.html
 *
 * VL53L1X の距離を 100 ms ごとに「dist[mm]:値」の形で送ります。
 * 測定できなかったとき（結果が「有効」でない）、I2C の通信に失敗したとき、
 * タイムアウトしたときは「nodata」を送ります。
 * HID Graph の「＋変化」で距離の変化を確認できます。
 *
 * 距離モードは init() が設定する Long（最大およそ 4 m）、
 * 1 回の測定にかける時間（タイミングバジェット）は 50 ms のままです。
 * 測定の間隔（PERIOD_MS）はタイミングバジェットより長くして、測定と測定の間に
 * 休みを入れています。間隔をタイミングバジェットと同じ 50 ms にしたときは、
 * 測定エラー（nodata）が多く出ました（読み出しのあとの設定の書き込みが
 * 次の測定と重なるためと考えられます）。
 * 受光範囲（ROI）は ROI_SIZE×ROI_SIZE に狭めて、視野を絞っています。
 *
 * DEBUG_INFO を 1 にすると、距離のほかに次の値も送ります（調べもの用）。
 * 測定が「有効」でないときも距離を送ります。そのぶん送る間隔は長くなります。
 *   st          … 測定の状態（0 = 有効、1 = sigma fail（ばらつき大）、
 *                  2 = signal fail（光が弱い）、4 = out of bounds（範囲外）、
 *                  7 = wrap target fail（遠すぎて折り返し）、255 = 更新なし など）
 *   sig[kcps]   … 返ってきた光の強さ
 *   amb[kcps]   … まわりの光（環境光）の強さ
 *
 * I2C は Wiremin を使います（Wire.h は使いません）。
 * VL53L1X ライブラリは Wire.h 専用なので、Wiremin で動くように直したものを
 * このフォルダの VL53L1Xmin.h に入れています。
 * 配線: SDA → PC1、SCL → PC2
 */

#include <Wiremin.h>
#include "VL53L1Xmin.h"
#include <WebHID.h>
#include "Hid.h"

#define PERIOD_MS   100   // 測定して距離を送る間隔 [ms]。タイミングバジェット（50 ms）より長くする
#define DEBUG_INFO  0     // 1 = 状態・光の強さも送る、0 = 距離だけ送る
#define ROI_SIZE    10    // 受光範囲の一辺（4〜16）。16 で約 27°、8 で約 20°、4 で約 15°

VL53L1X sensor;
static uint32_t lastMs;

void setup() {
  WebHID.begin();

  hid.WaitAvailable();  // ブラウザ接続待ち
  hid.Clear();          // HID Graph の記録を消して、0 から始める

  Wiremin_begin();  // I2C 100 kHz
  sensor.setTimeout(500);
  if (!sensor.init()) {
    hid.Println("INIT ERROR");
    while (1) delay(1000);
  }
  // 受光範囲（ROI）を 16×16 → ROI_SIZE×ROI_SIZE に狭めて、視野を絞る。
  // 視野が広いままだと、離れたところで床や机を測ってしまう。
  sensor.setROISize(ROI_SIZE, ROI_SIZE);
  sensor.startContinuous(PERIOD_MS);

  lastMs = millis();
}

void loop() {
  uint32_t now = millis();
  if ((uint32_t)(now - lastMs) < PERIOD_MS) return;
  lastMs = now;

  uint16_t mm = sensor.read();
#if DEBUG_INFO
  if (sensor.timeoutOccurred() || sensor.last_status != 0) {
    hid.Println("nodata");
    return;
  }
  hid.Print("dist[mm]:");
  hid.Println((int)mm);
  hid.Print("st:");
  hid.Println((int)sensor.ranging_data.range_status);
  hid.Print("sig[kcps]:");
  hid.Println((int)(sensor.ranging_data.peak_signal_count_rate_MCPS * 1000));
  hid.Print("amb[kcps]:");
  hid.Println((int)(sensor.ranging_data.ambient_count_rate_MCPS * 1000));
  return;
#endif
  if (sensor.timeoutOccurred() || sensor.last_status != 0 ||
      sensor.ranging_data.range_status != VL53L1X::RangeValid) {
    hid.Println("nodata");
  } else {
    hid.Print("dist[mm]:");
    hid.Println((int)mm);
  }
}
