# Wio-SX1262 LoRa Transmission Planner for Japan

Enter packet sizes and intervals to estimate whether your periodic transmissions fit the hourly airtime limit. Add event-driven transmissions to see how long they would wait. This planner models Wio-SX1262 devices exchanging LoRa packets in Japan. It excludes LoRaWAN. Check individual packets with the [firmware checker](settings.md). The operating limits come from [Seeed’s kit conditions and ARIB STD-T108](japan-giteki.md). Driver timing and hardware verification are shown separately.

## Open the planner

[Open the planner on GitHub Pages](https://erictakei.github.io/WioSX1262JP/) to start with the current published settings. Select **GitHub** next to the library name to open the [English README](../README.md) or [Japanese README](../README.ja.md) in a new tab. This link and the installation link under the Arduino example follow the planner’s display language.

To use the settings from your local checkout, run this from the library root with a POSIX shell and C++17 compiler.

```sh
./tools/planner/build > planner.html
```

Open the file locally. It contains the firmware data and runs without a package manager or server. Rebuild it after a library change.

The planner opens in Japanese when the browser’s primary language is Japanese and in English otherwise. Select **日本語** or **English** in the upper right to switch without losing inputs, filters or the current page. A manual choice lasts until reload. Generated Arduino sketches, JSON and shell commands stay identical in both languages.

Hover over the **ⓘ** next to a setting, focus it with Tab, or tap it to see what to enter and how the setting affects the plan. Press Escape or tap outside to dismiss the explanation. Opening help keeps your inputs intact.

## Check a plan

Enter the application data for one transmitter. The result updates as you type. Use **Add data** to combine periodic and event-driven requests for that transmitter.

- **Periodic** starts with 20 bytes every 10 seconds. Enter seconds between starts with up to three decimal places. The preview counts requests in the first hour from the start of that stream. Set an explicit packet count to check a finite run.
- **Event-driven** starts with **Irregular (count unknown)**. This checks packet length and radio settings. The combined hourly use and maximum wait remain unknown. The timing table covers only requests with known timing.
- Choose **Specify time and count** to include an event in the calculation. Enter its start in seconds and the number of simultaneous requests. For events at different times add separate entries.

Choose **Load an example** then **Periodic and event-driven** to reproduce this case.

| Type | Start (s) | Size (bytes) | Interval (s) | Requests |
| --- | ---: | --- | ---: | --- |
| Periodic | 0 | 20 | 10 | 360 in the first hour |
| Event-driven | 10.05 | 8/42 | — | 2 at the same time |

- Enter a single byte count for fixed data or a repeating sequence such as `12/20/32`. Use the **serialized** length of each application message. The firmware adds W1 once to each one. A fixed size and fixed link have a constant time on air. For varying sizes, sum individual airtimes. LoRa symbol rounding can make a calculation using the average size inaccurate.
- For sporadic events, add a line per occurrence with count 1. For a batch, use one event with the total count. Enter each expected retry or reply on the sending radio's own timeline. Compare typical traffic with an explicit worst burst. Include earlier requests when reviewing an already active hour. An unknown peak event rate gives no worst-case guarantee.
- The default locks the standard profile. To explore alternatives choose **Compare all four profiles**. This ranks the largest packet first with the same packet checker. One profile is then used for the entire timeline. Match its frequency, bandwidth and modulation on both ends. A packet that cannot fit has no generated sketch.
- Requests run in time order, breaking ties by input line. The example queues delayed requests in that order. Applications can instead discard stale readings or prioritize alerts. Unbounded traffic can outpace the radio. A finite replay cannot predict an unbounded queue.

**Request** is when data becomes due. **Try at** is the next modeled driver call in whole milliseconds. **Wait** includes earlier work, post-TX pause and time to regain hourly headroom. It excludes the packet's own sensing and TX. Filter delays or hourly waits to find the first conflict. **Ends at** includes the final packet's slot. For the example, requests at 10,050 ms move to 10,127 ms and 10,238 ms. These offsets are estimates. Never hardcode them as permission to transmit.

The simulation starts with empty history on a minute boundary after startup. It assumes a clear channel, no processor delays, no resets and no unlisted traffic. It uses the firmware catalog for each size, adds settling and sensing, and budgets the whole TX reservation at the modeled end. **Peak hourly reservation** is the highest amount at admission including the proposed packet after waiting. As in [History](../src/detail/History.h), each end minute remains charged until that whole minute leaves the rolling hour. **Total on air** is the sum of estimated emissions over the entire run. A run can span multiple hours.

## Payload limits and the optional pause

**Maximum per packet** is the application byte limit for the chosen link with on-demand scheduling. It matches `Radio::maxPayloadBytes()` in the generated sketch. For a single fixed-size periodic stream, the summary estimates how many bytes fit at the requested interval including settling and sensing. The comparison table shows the periodic settings check alone. For example, with the optional pause and 756 ms between requests, the default profile passes the periodic check at up to 21 bytes. Including settling and sensing reduces the estimate to 17 bytes. The timeline shows any additional waits from the rolling history.

**Max at request** estimates how much could be tried at the requested time with the modeled history. A queued request, remaining pause or exhausted budget can make it zero. If 10 bytes fit and the request has 11, the replay waits for all 11. Actual devices should call `Radio::maxPayloadBytesNow()` when building a batch, or `Radio::timeUntilSendMs(n)` for a known length. Unscheduled events are excluded from the table.

Select **Use a 10× pause after every send** to try the optional setting. It starts off. Spacing out a batch leaves gaps for other transmitters, but a time-sensitive follow-up can also have to wait. The **ⓘ** compares the two pauses for the largest packet on the selected profile. If the required pause is already as long, the option has no additional effect. With 20 bytes on the default link, the checker's 50 ms pause becomes 687.040 ms. With a request at zero the next modeled call can start at 764 ms, including settling, sensing and the transmission. Required pauses and rolling usage remain in effect. The generated sketch, JSON and checker command carry the same selection.

## Generate an Arduino sketch

When all entries have known timing and the preview fits, use **Download .ino** or **Copy code**. Check any waits first. A packet with unknown timing prevents both sketch and JSON export so the example cannot silently omit it.

The downloaded `TrafficPlan.ino` **transmits when flashed**. Use the [pinned Arduino environment](../README.md) and verify the kit and antenna first. The example uses a stored automatic station ID, synthetic zero-filled bytes and one cursor per input line. It starts once after the first live wait clears and replays once per boot. It explicitly enables airtime persistence to preserve saved usage. Missing history can require an hour before time zero. See [recovery behavior](radio.md#time-and-storage).

Each row in `streams` has a start time and interval in milliseconds. The sketch compares each request with elapsed time from `esp_timer_get_time()`. Reports at 0, 10 and 20 seconds keep those target times even if an event occurs at 10.05 seconds. Radio waits can delay actual transmissions.

For ongoing reports, [SimpleSender](../examples/SimpleSender/SimpleSender.ino) and [PeriodicSensor](../examples/PeriodicSensor/PeriodicSensor.ino) pause for 60 seconds after each attempt. Processing time adds to that interval. To keep listening and measure the interval from the start of each attempt, use the `millis()` timer in [SendReceive](../examples/SendReceive/SendReceive.ino). Recheck the encoded size and radio settings for your application.

The generated replay uses `periodMs = 0` and keeps timing in application code. It asks `Radio::timeUntilSendMs(bytes)` before sampling and calls `Radio::send` with the actual length. A busy channel, stale sample, rejection or radio error stops the replay. Inspect `attempted` before handling uncertain results. For a real event source, capture data when the event occurs and queue it in your application. For fresh telemetry, sample just before sending. Changing the encoded length calls for a new timing check. No replay establishes delivery, certification or live RF conditions.

## Use the same plan from a terminal or AI skill

Use Node.js 18 or newer and the same C++17 toolchain. The **Use this plan with the AI skill** panel produces JSON with the chosen link pinned. Run the following in a directory where the output names are unused, from the checkout root.

```sh
printf '%s\n' '{"traffic":"0,20,10000,360\n10050,8/42,0,2"}' > requests.json
node tools/planner/traffic.js < requests.json
node tools/planner/traffic.js --events < requests.json
mkdir TrafficPlan
node tools/planner/traffic.js --sketch < requests.json > TrafficPlan/TrafficPlan.ino
```

Each line of `traffic` is `startMs,bytes` or `startMs,bytes,spacingMs,count`. Times are nonnegative integers. Use a positive count covering all sizes. The preview expands up to 100,000 requests for memory use. That bound applies only to the tool. Large numbers of distinct lines or sizes can also exceed the target board's memory. Compile the result for your board.

The JSON field `tenfoldPause` accepts a boolean and defaults to `false`. The integer checker uses `tenfoldPause=1` for true. The result gives `maxPayloadBytes` for the link and `maxBytesAtRequest` for each event in `--events`.

Other optional fields are `frequency` in kHz, `sf`, `cr` (denominator), `power` in dBm and `profile`. Profiles 0 and 1 use BW125 and BW250 with 6 ms sensing, respectively. Profiles 2 and 3 use the same bandwidths with 1 ms sensing. Omission locks profile 0. Explicit `null` compares profiles using `goal` of `"default"` or `"air"`. Check the returned `link` before using the example.

Default output is JSON with totals in microseconds, first delays in milliseconds and `status: "verification_required"`. A delay describes a shifted request. It does not invalidate the link. `--events` adds the whole packet list. `--sketch` writes only the generated source. Validation errors exit with code 2 and JSON on stderr. The [AI instructions](ai.md) describe the review workflow.

## Review the result

- **Radio settings and device count** lets you lock a link or compare profiles. Match the frequency, bandwidth, spreading factor and coding rate to the receiver. A blank frequency selects example centers. The default ranking favors the library profile among passing rows. Shortest airtime prioritizes airtime. An asterisk flags a receiver change. The planner does not switch channels during a run.
- **Radio settings and calculation details** checks the entered interval for a single, fixed-size periodic stream with an automatic count. For reservation R, interval P and one hour H, the estimate is `floor(H/P) × R + min(H mod P, R)` when P ≥ R. The minimum interval uses the firmware checker. For other plans the table and command check only the largest packet, with `periodMs=0`. The timing table evaluates the scheduled requests together, including finite batches and variable sizes.
- **Minimum without the option** comes from the firmware’s required pause for the reserved duration. The driver accounts for the timeout reservation and [restart handling](radio.md#time-and-storage). See the [supplier conditions and ARIB table](japan-giteki.md#frequency-sensing-and-timing).
- **Your transmitting devices** estimates the demand from N known transmitters sending an identical fixed-size periodic message with airtime A and period P as `N × A / P`. Exclude listeners and other users. Demand above 100% implies overlap on one channel. Lower demand still admits collisions. This estimate has no acceptance threshold and never changes the per-device verdict, command or profile ranking.

## Examples

With 923.2 MHz, BW125, 6 ms sensing, SF7, CR 4/5 and 8 dBm, one 20-byte application message uses 25 PHY bytes and an estimated 61.696 ms on air. At one message every ten seconds each device reserves about 24.733 seconds per hour.

| Known transmitters | Estimated airtime demand | Device check |
| ---: | ---: | --- |
| Unspecified | Not evaluated | Unchanged |
| 12 | 7.40% | Unchanged |
| 40 | 24.68% | Unchanged |
| 200 | 123.39% | Unchanged, overlapping transmissions required at this rate |

The same link rejects a 246-byte application message because the 401.500 ms reservation exceeds the burst limit. Waiting cannot fix that packet. Both peers need evaluation before changing settings. See the [catalog generator](../tools/planner/catalog.cpp) and [device comparison](../tools/planner/plan.js). Run `python3 test/planner.py` to verify native checker boundaries. Install Node.js to exercise the UI calculation tests as well.
