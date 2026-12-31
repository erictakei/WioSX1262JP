> [!WARNING]
> WioSX1262JPはまだ開発中です。ご利用はお控えください。

### WioSX1262JP
日本でWio-SX1262を使うためのArduino向けLoRaライブラリ

---

[English](README.md) | **日本語**

Seeed StudioのXIAO ESP32S3とWio-SX1262を使って、機器同士でメッセージを送受信できます。無線設定の確認、送信前のキャリアセンス、直近1時間の合計送信時間の管理を自動で行います。

[日本向けLoRa送信プランナー](https://erictakei.github.io/WioSX1262JP/)では、データ量と送信間隔から待ち時間を試算し、その設定で使えるArduinoスケッチを作成できます。

## 送信と受信の最小例

[インストール](#インストール)を済ませ、2台とも付属のLoRaアンテナを接続してください。**送信側は自動で電波を出します。** 送信出力の既定値は8 dBmです。書き込む前に[技適と運用条件](docs/japan-giteki.ja.md)を確認し、受信側から起動してください。

2台とも**Network ID**は`1234`にそろえ、**Device ID**は送信側を`5`、受信側を`2`にします。

```arduino
// 送信側。起動時の待機が終わったら「hello」を送り、以降は1分ごとに送ります。
#include <WioSX1262JP.h>
using WioSX1262JP::TxState;

void setup() {
  Serial.begin(115200);
  // Network IDは受信側と同じ値にし、Device IDは基板ごとに変えます。
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(5);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  TxState result = LoRaJP.send("hello").state;
  if (result == TxState::sent) Serial.println("Sent");
  if (result == TxState::busy) Serial.println("Channel busy");
  // 起動待ちの間は0.1秒ごとに確認し、送信を試みたら1分待ちます。
  if (result == TxState::wait) delay(100);
  else delay(60000);
}
```

```arduino
// 受信側。届いたメッセージをシリアルモニターに表示します（115200 bps）。
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  LoRaJP.setNetworkId(1234);
  LoRaJP.setDeviceId(2);
  if (!LoRaJP.begin()) Serial.println("Check the radio connection and restart");
}

void loop() {
  if (LoRaJP.receive()) Serial.println(LoRaJP.message());
  delay(1);
}
```

電源を入れると、前回の送信後に必要な休止時間を確保するため、通常は約4秒待ってから送信します。受信側のシリアルモニターに`hello`が表示されたら成功です。

[PeriodicSensor](examples/PeriodicSensor/PeriodicSensor.ino)は、入力ピン`A0`につないだアナログセンサーの値を送る例です。測定値が古くならないよう、[送信できる時刻を確認してから測定します](docs/getting-started.ja.md#センサーのイベントと定期送信を組み合わせる)。

既定の設定では電源を切ると送信履歴が失われます。以前に保存した送信時間も、既定の設定で初期化すると消えます。[電源断に備えて履歴を保存する方法](docs/getting-started.ja.md#電源断に備えた送信時間の保存)をご確認ください。

## Seeed Studioのハードウェア

<p align="center">
  <img src="images/wio-sx1262.jpg" width="45%" alt="2本のアンテナを接続したXIAO ESP32S3とWio-SX1262">
  <img src="images/lora-antenna-860-930M-A-03.jpg" width="49%" alt="「860-930M A-03」と印字された細いLoRaアンテナの拡大写真">
</p>

LoRa用のアンテナは「860-930M A-03」と印字された細い方です。Wio-SX1262に接続してください。

> [Seeed Studioの回答](docs/japan-giteki.ja.md#付属アンテナ)によると、キット付属のLoRaアンテナは、Wio-SX1262の技適試験で使われたアンテナの一つです。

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

「ファイル」→「スケッチ例」→「WioSX1262JP」からサンプルを開けます。[目的別のサンプル一覧](docs/getting-started.ja.md#目的に合うスケッチを選ぶ)で、何を試せるか確認できます。

## 詳しい使い方

[初めての送受信](docs/getting-started.ja.md)では、2台のIDの設定から、定期送信と突発送信の組み合わせ、チャネルの変更までを説明します。

[送信できるバイト数と待ち時間](docs/getting-started.ja.md#何バイト送れるか)・[Seeedの回答](docs/japan-giteki.ja.md#seeedの技術サポートからの回答)・[APIリファレンス（英語）](docs/api.md)

## ライセンス

WioSX1262JPは[MITライセンス](LICENSE)で利用できます。外部の依存ライブラリやリンク先の資料にはそれぞれのライセンスが適用されます。本ライセンスは無線設備の認証やSeeed Studioによる推奨を意味しません。
