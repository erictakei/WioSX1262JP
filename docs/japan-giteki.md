# Wio-SX1262 in Japan — Giteki certification and operating conditions

**English** | [日本語](japan-giteki.ja.md)

This guide covers direct terrestrial LoRa communication on the XIAO ESP32S3 B2B kit. The [driver](radio.md) checks radio settings and transmission history before sending. Check the certificate against the hardware and its intended use. Software checks alone cannot establish conformity of the assembled product.

## Match the actual hardware

**[Open the Japanese certificate 201-250230 / 00 (PDF hosted by Seeed)](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf)**. Kiwa Nederland B.V. issued this document on 30 April 2025. Match the marking **R 201-250230** on the delivered module and check the applicable record in the [MIC equipment search](https://www.tele.soumu.go.jp/giteki/SearchServlet?pageID=js01). The host's Wi-Fi and Bluetooth certification is separate.

| Certificate page | What to check |
| --- | --- |
| [2, Annex 1](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf#page=2) | Equivalence to the examined product, marking, three antennas and maximum 8 dBi gain in this edition. This summary alone cannot justify an antenna substitution. |
| [3, Annex 2](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf#page=3) | Supporting test report BL-SZ2531376-601 and technical standards. |
| [4, Annex 2](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf#page=4) | F1D, rated maximum 10 mW (10 dBm), 125 kHz with 38 centers and 250 kHz with 37 centers. |
| [5, Annex 3](https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/113991436-TELEC.pdf#page=5) | Wio-SX1262 and Wio-SX1262-N, with HW/SW v1.0 listed. The document does not identify a custom Arduino sketch or define its role. WioSX1262JP targets the B2B Wio-SX1262 only. |

Keep the original LoRa antenna and feed with the corresponding kit. The narrow FPC marked `860-930M A-03` and the broader `2.4G A-02` serve different radios. Verify the connector against the [Seeed kit guide](https://wiki.seeedstudio.com/wio_sx1262_with_xiao_esp32s3_kit/). Printed band labels alone cannot establish a part number. Account for feed loss, power tolerance, antenna gain and applicable EIRP limits together.

## What Seeed support explained

The maintainer summarized Seeed Studio’s technical guidance on the kit and the RF test conditions. Refer to the certificate above for the scope and listed characteristics.

- Seeed described the supplied FPC as part of the kit’s certification and reported that the updated test report lists **M01-0401060R0A (0.04 dBi)**. **M01-0401030R0A (2.36 dBi)** is a different part. Check the antenna part number on the supplied kit before use.
- Seeed used dedicated RF test firmware and described custom development with RadioLib as possible. This guidance does not certify individual sketches. Spreading factor, coding rate and preamble length affect airtime.
- For the tested operation, Seeed described at least 128 µs sensing, −80 dBm detection, a burst below 400 ms, more than 2 ms off and at most 360 seconds per hour. The reported 200 ms on and 4 ms off are test observations. Repeating that pair continuously would occupy about 3,529 seconds per hour.

## How the library applies the evidence

Start with the kit certificate and the explicit numerical conditions in Seeed's replies. Use ARIB STD-T108 Part 2 for combinations the replies leave open. Where both impose limits, the implementation applies both. An application cannot select a more permissive rule. The [profile constants](../src/detail/Profile.h) separate the sources from driver choices.

| Parameter | Seeed or certificate | How WioSX1262JP enforces it |
| --- | --- | --- |
| BW125 / BW250 | 920.6–928.0 / 920.7–927.9 MHz | Check the discrete 200 kHz grid, then the eligible units for the dwell. |
| Rated output | Maximum 10 dBm (10 mW) | Reject larger requests before initialization. The library defaults to 8 dBm. |
| Carrier sensing threshold | −80 dBm | Accept only −80. The software also blocks at equality. |
| Carrier sensing duration | Minimum 128 µs | Reject shorter requests. Measure from the first sample after settling. Apply the corresponding ARIB timing row. |
| Transmission | Under 400 ms in the tested mode | Include timeout margins. Short sensing across two units also requires a burst under 200 ms. |
| Off-time | More than 2 ms in the tested mode | Apply the longer of 2,001 µs and the applicable ARIB pause. See [timing and recovery](radio.md#time-and-storage). |
| Aggregate | 360 seconds per hour in the tested mode | Share one budget across channels, possible emissions and both dwell categories. [Default RAM + RTC tracking](radio.md#time-and-storage) loses history on power loss. Enable NVS recovery or account for missing usage externally. |

The driver fixes the sensing threshold at −80 dBm. It defaults to 6 ms of sensing and limits the duration to 20 ms. The driver checks the age of the last reading before and after issuing SetTx. If it exceeds 5 ms, the driver cancels the launch before issuing the command or reports a fault if the command has already been issued.

## Frequency, sensing and timing

The [Radio Equipment Regulations, Article 49-14](https://laws.e-gov.go.jp/law/325M50080000018#Mp-At_49_14), [Notification 49, section II.2(3)](https://public-comment.e-gov.go.jp/pcm/download?seqNo=0000316532#page=15) and [ARIB STD-T108 v1.5, Part 2, sections 3.4.1–3.4.4 (PDF)](https://www.arib.or.jp/english/html/overview/doc/5-STD-T108v1_5-E1.pdf#page=72) are relevant to this assessment. Check [ARIB's current edition](https://www.arib.or.jp/kikaku/kikaku_tushin/desc/std-t108.html) and the applicable Japanese texts before deployment.

The following comparison concerns independent beacons on one fixed radio channel. It excludes hopping, responses, retransmission exceptions and modes without carrier sense. Each 125 kHz waveform uses one 200 kHz unit. Each 250 kHz waveform spans two adjacent units. Avoid pairing CH32 with CH33.

| Dwell | Eligible units | Burst | Silence | Rolling hour |
| --- | --- | --- | --- | --- |
| At least 5 ms | CH24–38 | Under 4 s | At least 50 ms | No separate cap in this row |
| 128 µs to below 5 ms, one unit | CH33–61 | Under 400 ms | Above 6 through 200 ms, at least 2 ms. Above 200 ms, at least ten times the burst on the same channel. | At most 360 s per transmitter |
| 128 µs to below 5 ms, two units | Both within CH33–61 | Under 200 ms | Above 3 ms, at least 2 ms | At most 360 s per transmitter |

**923.2 MHz is CH37** in [ARIB STD-T108 Part 2, Table 3-11](https://www.arib.or.jp/english/html/overview/doc/5-STD-T108v1_5-E1.pdf#page=50). Both timing rows include that unit. The choice remains subject to the design's actual scope. A 6 ms dwell falls in the long row. Do not infer which row is authorized from a minimum time alone. The [checker](settings.md) conservatively overlays the supplier's numerical limits on both modes.

Require energy detection across every relevant unit at the antenna input, including non-LoRa signals. The software treats readings of −80 dBm and stronger as busy. Any `busyDbm` setting other than −80 returns `threshold`. Calibrate the actual detection point at the antenna input. Part 2 section 3.4.2 specifies a 200 kHz sensing bandwidth per unit. The wider SX1262 filters used here are an engineering approximation. Neither a nominal filter bandwidth nor LoRa preamble detection can establish compliance. Verify minimum sample density, settling and the delay from the last valid reading to RF onset. Fail closed on delayed or failed reads.

### Operating on a shared channel

[ARIB operating guidelines §§2.3 and 2.5](https://www.arib.or.jp/english/html/overview/doc/5-STD-T108v1_5-E1.pdf#page=109) discuss continuous clear time for coexisting periodic stations and channel changes when interference is expected or frequent. Section 2.5 recommends manual or automatic selection for categories above 1 mW. Coordinate any change on both peers, check the selected mode, sense the new channel before transmitting and keep the radio's existing time history. The planner compares fixed profiles only.

The device tracks its own transmissions. Nearby radios affect sensing and delivery. Estimated traffic from a known group never enters admission, imposes a channel quota or raises a per-radio allowance.

## B2B hardware and deployment checks

The [Wio-SX1262 datasheet, pp. 4–7 (PDF)](https://files.seeedstudio.com/products/SenseCAP/Wio_SX1262/Wio-SX1262_Module_Datasheet.pdf#page=4) describes DIO2 and the external gate. [Seeed's technical response](https://forum.seeedstudio.com/t/wio-sx1262-refsw-dio2-and-no-actual-schematic-for-the-module/294808/10) places DIO2 on CTRL and RF_SW on /CTRL and says RF_SW HIGH enables reception.

- The receiver uses SPI mode 0 at 2 MHz, SCK 7, MISO 8, MOSI 9, NSS 41, DIO1 39, reset 42, BUSY 40, GPIO38 RF_SW and 1.8 V TCXO. [RadioLib 7.7.1](https://github.com/jgromes/RadioLib/blob/7.7.1/src/modules/SX126x/SX126x.cpp#L53-L61) enables DIO2 in initialization. GPIO38 is driven HIGH for RX and LOW before TX. Check TX logic levels and switch timing on the specific board revision.
- Before deployment, verify the permitted host, switch path, full-channel sensing and physical emissions under appropriate test conditions. Record firmware hash, instrument calibration, conducted power, center frequency, occupied bandwidth, unwanted emissions and timing including clock failure, host reset and power loss.
- A predicted packet duration cannot stop the transmitter. Measure the programmed chip timeout and verify bounded bus waits, accounting for uncertain emissions, quiet time across restarts and fault handling even on failed recovery. Record any constraints from the certification holder.

## Station identification

[ARIB STD-T108 v1.5, Part 2, sections 3.4.4 and 3.6 (PDF, p. 77)](https://www.arib.or.jp/english/html/overview/doc/5-STD-T108v1_5-E1.pdf#page=77) distinguishes automatic transmission and reception of identification codes from the additional conditions for connection to a telecommunications circuit. Confirm which conditions apply to the complete product.

Where section 3.6 applies, the identification code itself must have at least 32 bits. Only station ID bytes count in this protocol. In grouped operation W1 serializes the 16-bit Network ID and 16-bit Device ID together as one 32-bit code. Filtering on the Network ID alone does not check the complete code against a registered peer. For example, a common one-byte format marker followed by a three-byte ID carries a 24-bit ID, regardless of application length. Use the whole modem payload when calculating airtime.

[Article 9 of the Terminal Facilities Regulations](https://laws.e-gov.go.jp/law/360M50001000031#Mp-At_9) defines the code in terms of identifying equipment and matching it during path setup. [JATE’s review guidance (PDF, p. 1)](https://www.jate.or.jp/jp/chousa/contents/pdf/dai9jyousinsa.pdf#page=1) describes checking for a match before connecting. `Radio::poll` extracts a nonzero ID from a broadcast. It does not establish a path or match the sender against registered peers. Check how the assembled product matches peer identifiers.
