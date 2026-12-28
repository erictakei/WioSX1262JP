# 初めての送受信

[English](getting-started.md) | **日本語** | [README](../README.ja.md) | [インストール](../README.ja.md#インストール)

付属のLoRaアンテナを接続したキットを2組用意します。**送信側は自動で電波を出します。** 書き込む前に[日本国内の運用条件](#日本国内の運用条件)と[起動時の動作](radio.md#time-and-storage)を確認し、先に[受信側](#受信側)を起動してください。

Arduino IDEの「ファイル」→「スケッチ例」→「WioSX1262JP」から、送信用と受信用のスケッチをそれぞれ開きます。シリアルモニターの通信速度は115200 baudに合わせてください。

## プロジェクトのIDを決める

Network IDとDevice IDの値は自分で決められます。通信する基板には同じNetwork IDを設定し、Device IDは基板ごとに変えてください。近くで別のプロジェクトを動かすときは、Network IDを分ければ同じDevice IDを再利用できます。

| プロジェクト | Network ID | 送信側のDevice ID | 受信側のDevice ID |
| --- | ---: | ---: | ---: |
| 気象観測 | 1234 | 1 | 2 |
| 庭の照明 | 4321 | 1 | 2 |

どちらのIDも0～65535の範囲で指定でき、`(0, 0)`だけが予約済みです。両方とも初期化前に設定してください。

受信側は他のネットワークのメッセージを無視します。ただし、無線チャネルは各プロジェクトで共有しています。電波を受信できる人は誰でもIDを読み取ってコピーできます。

## 送信側

[SimpleSender.ino](../examples/SimpleSender/SimpleSender.ino)を開き、`"hello"`を送りたい文字列に変えます。

送信側も受信側も、初期化には`LoRaJP.begin()`を1回呼びます。定期送信する場合は、初期化後に`LoRaJP.setSendIntervalMs(60 * 1000)`で間隔を指定します。単位はミリ秒です。ここでは1分を`60 * 1000`（60秒 × 1,000 = 60,000 ms）と書いています。

`loop()`で`sendIfReady()`を呼び続けると、初回は1分を待たず、起動時の待機が終わり次第、送信を試みます。送信できた場合もチャネルが使用中だった場合も、次の試行まで1分待ちます。

| 起動時に残っている履歴 | 最初にチャネルを確認できる時点（送信時間に余裕がある場合） |
| --- | --- |
| ディープスリープ前の履歴が完全に残っている | 前回の送信後に必要な休止時間が終わったとき。 |
| NVSに保存した使用量の上限値を電源投入時に復元できた | モデム停止から最短4秒後。復元した上限値を1時間はすべて使用済みとして扱うため、送信できる時間が足りない場合があります。 |
| 既定のRAM＋RTC管理で、有効な履歴がない | モデム停止から4秒後。電源断前に何秒送信したかは分かりません。 |
| NVSへの保存が有効で、履歴も使用量の上限値も復元できない | 初回の起動も含め、モデム停止から1時間後。待機中も受信できます。 |

RTCに履歴が一部残っていれば、残りの休止時間を引き継ぎます。既定の設定で1時間の上限を管理できるのは、履歴が残っている範囲だけです。使用中に電源が切れる可能性がある場合は、起動するたびに初期化の前に[NVSからの復旧を有効にする](#電源断に備えた送信時間の保存)か、電源断前の送信時間をアプリ側で管理してください。

```arduino
// Try to send hello as soon as allowed, then once a minute.
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  // Choose one Network ID for your project. Use it on both boards.
  LoRaJP.setNetworkId(1234);
  // Choose a different Device ID for each board in that project.
  LoRaJP.setDeviceId(1);

  // RAM + RTC loses history on power loss. For NVS recovery enable this
  // before begin(). Missing history then requires one quiet hour.
  // LoRaJP.setAirtimePersistence(true);
  if (!LoRaJP.begin()) {
    Serial.println("Radio init failed");
    return;
  }

  // 60 seconds in milliseconds. The first attempt skips this interval.
  // After each attempt, even a busy channel, wait a minute before trying again.
  if (!LoRaJP.setSendIntervalMs(60 * 1000)) Serial.println("Invalid interval");
}

void loop() {
  // Call sendIfReady() every time loop() runs. "Ready" means it is time to try.
  // While the timer is running, it returns false immediately and queues nothing.
  // When ready, it checks the channel and sends this text only if allowed.
  // A true result confirms local transmission. Delivery is unconfirmed.
  if (LoRaJP.sendIfReady("hello")) Serial.println("TxDone");
  delay(10);  // Pause 10 ms between checks. The send interval is set above.
}
```

`delay(10)`の10 msは、次に送信できるかどうかを確認するまでの待ち時間です。送信を試みるときはチャネルの確認が終わるまで、実際に送信するときは送信が終わるまで関数内で待ちます。[Arduino用の簡易API](api.md#simple-arduino-sketches)を使う場合は`loop()`を繰り返し実行してください。休止時間や合計送信時間の制限は常に適用されます。`TxDone`で確認できるのは自局での送信完了までです。

## センサーのイベントと定期送信を組み合わせる

センサーが反応したときだけ送るなら、`setup()`で`LoRaJP.begin()`を呼び、必要なときに`LoRaJP.send("alarm")`を呼びます。

定期送信も行う場合は、送信間隔を設定して`loop()`で`sendIfReady("status")`を呼びます。次の定期送信を待たずに警報を送っても、定期送信のタイマーは変わりません。[MixedTraffic.ino](../examples/MixedTraffic/MixedTraffic.ino)は、1台で両方を使う例です。

ライブラリは送信要求のたびに、今回のパケット長、前回の送信後に必要な休止時間、直近1時間にあと何秒送れるかを確認します。定期送信と警報の送信時間は合算します。

送信結果は`tx.state`で確認できます。チャネルが使用中だった場合や合計送信時間の上限に達した場合は、後で再試行するかどうかをスケッチ側で決めます。

## 受信側

[SimpleReceiver.ino](../examples/SimpleReceiver/SimpleReceiver.ino)を開きます。受信すると、シリアルモニターには送信元のStation ID全体が16進数で表示され、その後にメッセージが続きます。上の設定なら`4D20001  hello`です。受信側は返信しません。

```arduino
// Print the sender ID and received text without sending a reply.
#include <WioSX1262JP.h>

void setup() {
  Serial.begin(115200);
  // Choose one Network ID for your project. Use it on both boards.
  LoRaJP.setNetworkId(1234);
  // Choose a different Device ID for each board in that project.
  LoRaJP.setDeviceId(2);

  if (!LoRaJP.begin()) Serial.println("Radio init failed");
}

void loop() {
  // Check for a new text message from this network. No reply is sent.
  if (LoRaJP.receive()) {
    // Print the sender's Network ID and Device ID as one hexadecimal number.
    Serial.print(LoRaJP.senderId(), HEX);
    Serial.print("  ");
    Serial.println(LoRaJP.message());
  }
  delay(1);
}
```

[5バイトのW1ヘッダー](radio.md#peer-compatibility)には、形式を示す1バイトと32ビットのStation IDが入ります。Network IDが1234（`0x04D2`）、Device IDが1（`0x0001`）なら`0x04D20001`です。バイナリデータ、自動ID、診断については[SendReceive.ino](../examples/SendReceive/SendReceive.ino)と[詳細API](api.md#station-ids)をご覧ください。

## チャネルを選ぶ

両方のキットとも既定のチャネルはCH37（923.2 MHz）です。変更するには、送信側と受信側の両方でID設定を残し、その後の`begin()`呼び出しを次のコードに置き換えてください。

```arduino
// CH38 is 923.4 MHz. The default sensing and bandwidth allow CH24–38.
if (!LoRaJP.setChannel(38) || !LoRaJP.begin()) {
  Serial.println("Check the channel and radio");
  return;
}
Serial.println(LoRaJP.getChannel());       // 38
Serial.println(LoRaJP.getFrequencyKHz());  // 923400
```

起動後の変更には[`LoRaJP.setChannel(38)`](api.md#manual-channel-selection)だけを呼び、結果を確認します。呼び出した基板だけが周波数を変更して受信を再開するので、相手側も同じチャネルに合わせてください。Network IDやチャネルの混雑に応じた自動切り替えはありません。

## 日本国内の運用条件

WioSX1262JPは、Seeed Studioが示した条件とARIBで定める時間・チャネルの組み合わせに照らして、無線設定を確認します。既定値は923.2 MHz、125 kHz、SF7、CR 4/5、8 dBmです。

キャリアセンスのしきい値は−80 dBmで固定です。Seeedが示したキャリアセンス時間は128 µs以上で、ライブラリの既定値は6 msです。

| 確認したいこと | 参照先 |
| --- | --- |
| モジュールの表示、アンテナ、出力、認証された周波数 | [技適証明書と対象機器](japan-giteki.ja.md#実機の確認) |
| キットとRF試験条件に関するSeeed Studioの見解 | [Seeedの回答の要約](japan-giteki.ja.md#seeedの技術サポートからの回答) |
| パラメーターの値とドライバーの判定方法 | [Seeedの条件とライブラリの実装](japan-giteki.ja.md#ライブラリの判定方法) |
| チャネル、帯域幅、キャリアセンス時間、送信時間、休止時間の組み合わせ | [ARIB STD-T108の組み合わせと1時間の上限](japan-giteki.ja.md#周波数ごとのキャリアセンスと送信時間) |
| Station IDの長さと電気通信回線への接続 | [識別符号の条件](japan-giteki.ja.md#無線局の識別) |

`hello`を送る場合、アプリのデータ5バイトにヘッダー5バイトを加えた予測送信時間は41.216 msです。ドライバーが1回の試行に確保する時間は48.219 msで、60回なら約2.89秒です。データ量や無線設定によって試算は変わります。

`hello`の送信に成功した後は50 msの休止が必要です。この例では60秒の送信間隔に収まります。ライブラリはスケッチのタイマーとは別に、直近1時間の合計送信時間を確認します。[この例を手元で確認する](#送信設定の事前チェック)

ソフトウェアのチェックだけでは完成品の適合性を判断できません。[実機での確認項目](japan-giteki.ja.md#b2b接続と実機での確認項目)もご覧ください。

## その他のスケッチ例

| スケッチ | 動作 |
| --- | --- |
| [PayloadLimits](../examples/PayloadLimits/PayloadLimits.ino) | 送信できる最大バイト数と、8バイトのレコードが何件入るかを確認します。保存済みの使用量は保持します。履歴がないと、今送れる量が1時間ゼロのままになる場合があります。送信はしません。 |
| [ChannelSelect](../examples/ChannelSelect/ChannelSelect.ino) | 受信中にシリアルモニターからCH37とCH38を切り替えます。送信はしません。 |
| [MixedTraffic](../examples/MixedTraffic/MixedTraffic.ino) | 毎分の状態送信と、次の定期送信を待たずにセンサーの警報を送る処理を組み合わせます。 |
| [SendReceive](../examples/SendReceive/SendReceive.ino) | 1分ごとに`hello`を自動送信し、その合間に受信します。チャネル、残りの送信時間、無線エラーを表示します。 |
| [CheckSettings](../examples/CheckSettings/CheckSettings.ino) | 5秒ごとに既定の8 dBmと上限を超える14 dBmを比較します。無線機には設定を書き込みません。 |
| [Bench](../examples/Bench/Bench.ino) | 30秒ごとに手元でテキストのフレームを作り、送信時間を試算します。 |
| [SensorLoopback](../examples/SensorLoopback/SensorLoopback.ino) | 6バイトのバイナリデータに変換し、設定を確認してからメモリ上で23.5 °Cと3810 mVに戻します。 |
| [ReceiveOnly](../examples/ReceiveOnly/ReceiveOnly.ino) | 生のパケットを受信し、長さと取得できた信号の測定値を表示します。データ本体の記録やACKの送信はしません。 |

Arduino CLIでコンパイルする場合は、ボードのプラットフォームをインストールしてからライブラリのルートで次のコマンドを実行します。

```sh
arduino-cli lib install RadioLib@7.7.1
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 --library "$PWD" examples/SendReceive
```

## API

[APIリファレンス](api.md)・[設定リファレンス](settings.md)・[AIを使った開発](ai.md)・[LoRaWANの送信設定の確認](lorawan.md)

どちらのAPIを使う場合も`<WioSX1262JP.h>`をインクルードします。[定期送信や必要なときのテキスト送信](api.md#simple-arduino-sketches)には`LoRaJP`を使います。バイナリデータや詳しい送信結果を扱うには`WioSX1262JP::Radio`を使ってください。バイト数、戻り値、復旧時の動作は[APIリファレンス](api.md)で確認できます。

| 関数 | 動作と戻り値 |
| --- | --- |
| `Radio::begin(settings)` | 検証済みの設定をコピーして半二重の無線機を初期化します。既定値は923.2 MHz、BW125、SF7、CR 4/5、8 dBmです。戻り値が0なら受信中です。 |
| `Radio::send(bytes, length)`または`Radio::send(text)` | 毎回チャネルの電波の強さを確認し、同期式で1回送信を試みて`TxResult`を返します。自動再送や応答確認は行いません。 |
| `Radio::begin(settings, networkId, deviceId)` | Station IDの両方の値を設定し、同じNetwork IDのW1メッセージだけを受け付けます。 |
| `Radio::begin(settings, stationId)` | IDを省略するか`nullptr`を渡すと、保存済みの自動IDを使用します。1～`0xFFFFFFFF`の一意な整数を指定すると、今回の起動中はその値を使います。どちらもネットワークでの絞り込みはしません。[Station IDの詳細](api.md#station-ids) |
| `Radio::poll(frame)` | W1パケットを受信し、Station IDとアプリデータを取り出します。 |
| `checkPacket(settings, applicationBytes)` | `send`が使用するP2Pフレーム長と確保する送信時間を確認します。チャネルの測定や実際の送信履歴の照会は行いません。 |
| `planUplink(settings, phyBytes)` | 将来のネットワークアダプター向けにPHYパケット全体を試算します。W1ヘッダーや固定の周期は前提にしません。 |
| `checkFrame(settings)` | [日本向けの共通判定処理](settings.md#single-frame-checks-for-other-libraries)でLoRaフレームを1件確認します。送信スケジュールは別途確認が必要です。 |
| `check(settings)` | 指定した条件で定期送信するときの問題をすべて返します。受信機の設定は変わりません。 |
| `timeOnAirUs(length)` | 固定設定でのパケット送信時間をマイクロ秒で試算します。長さが1～255バイトの範囲外なら0を返します。 |
| `Receiver::begin()` | B2B受信機を初期化します。戻り値が0なら受信中です。成功後の再呼び出しも可能です。 |
| `Receiver::poll(frame)` | 次のパケットを待たずにDIO1を確認します。戻り値は`idle`、`received`、`rejected`、`fault`のいずれかで、`received`のときだけフレームにデータが入ります。 |
| `parkForBench()` | 装着した無線機を初期化してウォームスリープを要求します。戻り値を確認してください。再起動まで受信との併用はできません。 |
| `Bench::begin(settings)` | 手元でのシミュレーション用タイマーを開始します。Wioモジュールにはアクセスしません。 |
| `Bench::simulate(bytes, length, out)`または`Bench::simulate(text, out)` | バイナリバッファーまたはNUL終端文字列をRAMにコピーします。終端文字は含みません。結果は`invalid`、`waiting`、`blocked`、`simulated`のいずれかです。 |

生のパケットを受信する`Receiver`の設定は923.2 MHz、BW125、SF7、CR 4/5、同期ワード0x12、明示ヘッダー、CRC、プリアンブル8です。1～255バイトを受け付けます。

`frame.bytes`を読む前に`frame.length`を確認し、受信データは未検証のバイナリとして扱ってください。`rssiDbm`と`snrDb`を使う前には`metricsValid`を確認します。CRCには送信元を認証する機能はありません。

受信機はパケットを取り込むたびに短時間だけ受信を止めてから再開するため、間隔が短いパケットを取りこぼすことがあります。割り込みの外で、1つのタスクからポーリングしてください。異常時は`result.error`を確認し、少し待ってから再初期化します。本ライブラリのエラー−30001～−30011とRadioLibのエラーは[エラーコード一覧](radio.md#faults)を参照してください。

無線機の役割は再起動まで切り替えられません。RAM上のシミュレーションは指定した周期と理想的なフレームモデルを使用し、無線機にはアクセスしません。

## パケットを送る

定期送信とエラー処理の例は[SendReceive](../examples/SendReceive/SendReceive.ino)をご覧ください。すべての送信側に[起動時の条件](radio.md#time-and-storage)が適用されます。`send`の呼び出し1回につき送信は最大1回です。結果を確認してから次の処理を決めます。

```cpp
const uint8_t data[] = { 0x01, 0x00, 0x02 };
const auto tx = WioSX1262JP::Radio::send(data, sizeof(data));
if (tx.state == WioSX1262JP::TxState::sent) {
  Serial.println("Radio reported TxDone");
}
```

| 結果 | 対応 |
| --- | --- |
| `sent` | 無線機からTxDoneが通知され、受信に戻りました。相手への到達は未確認です。 |
| `rejected` | `tx.report`を読み、データ長、無線設定、周期を修正します。 |
| `busy`、`stale` | チャネルが使用中だったか、測定値が古くなりました。次の試行時は再度キャリアセンスが必要です。 |
| `wait`、`budget` | 起動時の待機、送信間隔、送信後の休止、直近1時間の上限のいずれかにより、まだ試行できません。 |
| `fault` | `tx.error`と`tx.attempted`を確認します。試行済みならすでに電波が出た可能性があります。原因を解消してから再初期化します。 |

### 何バイト送れるか

`LoRaJP.begin()`が成功したら、アプリが送るデータのバイト数だけを指定してください。W1ヘッダーの5バイトはライブラリが加算します。UTF-8文字列なら`strlen(text)`で終端文字を除いたバイト数を取得できます。ライブラリはパケットを分割したり、末尾を切り捨てたりしません。

| 確認したいこと | 呼び出し | 既定の設定での例 |
| --- | --- | --- |
| 1回に送れる最大サイズは？ | `LoRaJP.maxPayloadBytes()` | 起動後の待機中でも245バイトです。 |
| 20バイトを送るにはあと何ミリ秒待つ？ | `LoRaJP.timeUntilSendMs(20)` | 0なら試行できます。正の値は次に確認するまでのミリ秒数です。 |
| 今すぐ試せるのは何バイトまで？（詳細API） | `WioSX1262JP::Radio::maxPayloadBytesNow()` | 0なら待機が必要です。1時間の上限が近くても小さなパケットなら送れる場合があります。 |

戻り値は3つとも`int32_t`で受け取ります。負の値はエラーです。これらの照会では送信時間の確保やキャリアセンスは行いません。必ず`send()`の結果も確認してください。スケッチ全体は[PayloadLimits](../examples/PayloadLimits/PayloadLimits.ino)をご覧ください。

### 任意の10倍休止

`LoRaJP.begin()`の前に`LoRaJP.setTenfoldPause(true)`を呼ぶと、送信のたびに、そのパケットで計上した時間の10倍以上休止します。既定はオフです。どちらの設定でも、必要な休止と合計送信時間の管理は続きます。

休止中に`send()`を呼ぶと、すぐに`TxState::wait`が返ります。未送信の警報はスケッチ側で保持し、後で再試行してください。

既定の設定で20バイトのアプリデータを送ると、送信時間として68.704 msを計上します。10倍休止を有効にすると、送信後の休止時間が50 msから687.040 msに延びます。[プランナーで両方の設定を比較する](planner.md#payload-limits-and-the-optional-pause)

### 電源断に備えた送信時間の保存

既定ではRAMとRTCメモリで送信履歴を管理します。ディープスリープから正常に復帰すれば、直近の使用量と休止時間を引き継げます。電源断や通常のリセットで履歴を失った場合、起動時の4秒待機で確保できるのは直前の送信に対する休止時間だけです。それ以前の送信時間はアプリ側で管理してください。

電源断後も履歴を復元するには、起動するたびに初期化の前に`LoRaJP.setAirtimePersistence(true)`を呼びます。詳細APIを使う場合は、`Radio::begin(settings)`の前に`settings.persistAirtime = true`とします。`nvsWriteIntervalSec`には正の値を指定してください。

保存を無効にして初期化すると、**保存済みの送信時間が消えます**。自動生成したStation IDは残ります。

NVSには、累積使用量の上限値を通常1秒単位で保存します。ドライバーは必要な場合だけ、キャリアセンスの前にこの上限値を引き上げます。例えば9秒分が保存されていれば、電源を入れ直した直後に使えるのは最大351秒です。NVSへの保存が有効でも、RTCの履歴とNVSの上限値がどちらもなければ1時間待ちます。[書き込み回数と復旧の仕組み](radio.md#time-and-storage)もご覧ください。

あらかじめ電源を切るタイミングが分かっている場合は、送信要求を止めて、電源が安定しているうちに`LoRaJP.saveAirtime()`を呼びます。NVSへの保存が有効なら、復元した使用量を含め、直近1時間に計上した送信時間を保存します。

保存に成功した場合や保存内容がすでに最新だった場合は`true`が返ります。`false`なら電源を切る前に[原因を確認](api.md#save-before-power-off)してください。送信のたびに呼ぶとフラッシュの消耗が増えることがあります。

[無線の実装資料](radio.md)にパケットの互換性、エラーコード、不揮発性メモリ、時間管理の詳細があります。W1フレームのStation IDは読み取り可能で、アプリデータは平文です。CRCとIDでは送信者を認証できません。

## 送信計画を立てる

[プランナー](https://erictakei.github.io/WioSX1262JP/)にデータサイズと送信タイミングを入力すると、待ち時間や1時間の上限を確認できます。定期送信と突発送信を組み合わせた場合も、送信要求ごとに何バイト送れるかを試算できます。休止設定を反映したArduinoのコード例も生成できます。

結果の読み方と手元でのビルド方法は[プランナーのガイド](planner.md)をご覧ください。

## 送信設定の事前チェック

C++17コンパイラーのあるPOSIX環境なら、リポジトリのルートからArduinoと共通の判定処理を実行できます。

```sh
./tools/check applicationBytes=5 periodMs=60000
```

ハードウェアと送信スケジュールに関する指摘を確認してください。出力超過やチャネル間隔の誤りがあると診断結果が表示され、終了コードは0以外になります。

```sh
./tools/check payloadBytes=20 powerDbm=14 frequencyKHz=923300
```

## 開発

C++17コンパイラーとPython 3があれば、`./test/run.sh`で実機を使わずにテストできます。`RADIOLIB_SRC`にRadioLib 7.7.1の`src`ディレクトリの絶対パスを指定すると、LoRaWANのコンパイルも確認します。実機を評価するときは[運用条件と実機での確認項目](japan-giteki.ja.md)も参照してください。本プロジェクトはSeeed Studio、Kiwa、RadioLibから独立しています。

送信時間の計算結果をRadioLibと比較するには、指定バージョンのRadioLibの静的ライブラリをCMakeでビルドし、C++20コンパイラーを使います。[比較テスト](../test/phy_timing.cpp)ではバスを初期化せずに、RadioLibのSX1262用送信時間の計算処理を呼び出します。

データ長、帯域幅、時間区分、拡散率、符号化率、プリアンブルを変えて、171,360通りを比較します。計算結果が一致しても、実際に電波を出している時間は別途測定する必要があります。

```sh
radio=/absolute/path/to/RadioLib-7.7.1
build=$(mktemp -d)
cmake -S "$radio" -B "$build"
cmake --build "$build"
RADIOLIB_SRC="$radio/src" RADIOLIB_ARCHIVE="$build/libRadioLib.a" ./test/run.sh
```
