### WioSX1262JP
日本でWio-SX1262を使うためのArduino向けLoRaライブラリ

---

[English](README.md) | **日本語**

Seeed StudioのXIAO ESP32S3とWio-SX1262を使って、機器同士でメッセージを送受信できます。無線設定の確認、送信前のキャリアセンス、直近1時間の合計送信時間の管理を自動で行います。

[日本向けLoRa送信プランナー](https://erictakei.github.io/WioSX1262JP/)では、データ量と送信間隔から待ち時間を試算し、その設定で使えるArduinoスケッチを作成できます。

## 送信と受信の最小例

[インストール](#インストール)を済ませ、2台とも付属のLoRaアンテナを接続してください。**送信側は自動で電波を出します。** 送信出力の既定値は8 dBmです。書き込む前に[技適と運用条件](docs/japan-giteki.ja.md)を確認し、受信側から起動してください。

```arduino
// 送信側
// LoRa通信に使うライブラリを読み込みます。
#include <WioSX1262JP.h>

void setup() {
  // 無線機を初期化し、失敗したらsetup()を終了します。
  if (!LoRaJP.begin()) return;
  // 送信間隔を1分（60,000ミリ秒）に設定します。
  LoRaJP.setSendIntervalMs(60 * 1000);
}

void loop() {
  // 初回は起動時の待機後、以降は1分ごとに「hello」の送信を試みます。
  LoRaJP.sendIfReady("hello");
  // 次の送信チェックまで10ミリ秒待ちます。
  delay(10);
}
```

```arduino
// 受信側
// LoRa通信に使うライブラリを読み込みます。
#include <WioSX1262JP.h>

void setup() {
  // シリアル通信を115200 baudで開始します。
  Serial.begin(115200);
  // 無線機を初期化し、失敗したらエラーを表示します。
  if (!LoRaJP.begin()) Serial.println("Radio init failed");
}

void loop() {
  // メッセージが届いたらシリアルモニターに表示します。
  if (LoRaJP.receive()) Serial.println(LoRaJP.message());
  // 次の受信チェックまで1ミリ秒待ちます。
  delay(1);
}
```

受信側のシリアルモニターを115200 baudに合わせると、送信側から届いた`hello`を確認できます。この例ではIDを自動で割り当て、Network IDで受信を絞り込みません。

既定の設定では電源を切ると送信履歴が失われます。以前に保存した送信時間も、既定の設定で初期化すると消えます。[電源断に備えて履歴を保存する方法](docs/getting-started.ja.md#電源断に備えた送信時間の保存)をご確認ください。

## Seeed Studioのハードウェア

| ハードウェア | 販売ページ | 公式Wiki |
| --- | --- | --- |
| **XIAO ESP32S3 + Wio-SX1262キット**（基板間コネクターで接続するBoard-to-Board（B2B）版に対応） | [キット](https://www.seeedstudio.com/Wio-SX1262-with-XIAO-ESP32S3-p-5982.html) | [英語](https://wiki.seeedstudio.com/wio_sx1262_with_xiao_esp32s3_kit/)・[日本語](https://wiki.seeedstudio.com/ja/wio_sx1262_with_xiao_esp32s3_kit/) |
| IPEX付きWio-SX1262モジュール（独自基板の設計用資料） | [モジュール単体](https://www.seeedstudio.com/Wio-SX1262-Wireless-Module-p-5981.html) | [モジュールの概要](https://wiki.seeedstudio.com/wio_sx1262/) |

送信前にモジュールの技適マークを[Seeedの証明書 R 201-250230（PDF）](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf)と照合し、[アンテナと運用条件](docs/japan-giteki.ja.md)を確認してください。証明書の対象は無線設備です。ライブラリで設定を確認しても、組み立てた機器の適合性までは保証できません。

## インストール

1. Arduino IDEのボードマネージャーで`esp32 by Espressif Systems`の3.3.11をインストールし、`XIAO_ESP32S3`を選びます。
2. ライブラリマネージャーでRadioLib 7.7.1をインストールします。コンパイル時にWioSX1262JPが両方のバージョンを確認します。
3. [WioSX1262JPのZIPをダウンロード](https://github.com/erictakei/WioSX1262JP/archive/refs/heads/main.zip)します。ZIPは展開せずに使います。
4. Arduino IDEの「スケッチ」→「ライブラリをインクルード」→「.ZIP形式のライブラリをインストール」から、ダウンロードしたZIPを選びます。

「ファイル」→「スケッチ例」→「WioSX1262JP」からサンプルを開けます。

## 詳しい使い方

[初めての送受信](docs/getting-started.ja.md)では、2台のIDの設定から、定期送信と突発送信の組み合わせ、チャネルの変更までを説明します。

[送信できるバイト数と待ち時間](docs/getting-started.ja.md#何バイト送れるか)・[Seeedの回答](docs/japan-giteki.ja.md#seeedの技術サポートからの回答)・[APIリファレンス（英語）](docs/api.md)

## ライセンス

WioSX1262JPは[MITライセンス](LICENSE)で利用できます。外部の依存ライブラリやリンク先の資料にはそれぞれのライセンスが適用されます。本ライセンスは無線設備の認証やSeeed Studioによる推奨を意味しません。
