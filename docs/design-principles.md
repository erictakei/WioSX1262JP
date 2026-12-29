# WioSX1262JP design principles

**Make ordinary use simple, enforce the rules consistently, and leave the application free to choose its workload.**

These principles guide API design, implementation and review. The [API reference](api.md) describes what ships today.

## A design test

A sensor reports its health once a minute. Five seconds after a report, it detects a fault. Should it wait another 55 seconds to ask the radio to send an alert?

The one-minute interval belongs to health reporting. The alert deserves its own decision based on its size, the radio settings, recent transmissions and current channel conditions. If the radio must wait, the application needs to know why. It can then decide whether the alert will still be useful.

## Principles

1. **Design for reuse.** Keep project-specific packet formats, reporting intervals and retry policies in the application. A sensor, a handheld controller and a data logger should be able to share the same radio library.

2. **Learn from established libraries.** Before choosing an API, compare the official documentation, implementations and examples of several widely used communication libraries. Trace a sketch from initialization through sending, receiving and error handling. Compare naming, argument order, units, return values and the meaning of success. Adopt familiar conventions and useful designs. Explain the benefit to users when a different convention works better.

3. **Require as little configuration as possible.** Provide usable defaults. Derive framing overhead and airtime from the actual message and settings. Make effective values visible and report conflicts before transmission.

4. **Give every restriction a source.** Start with the [kit certificate and Seeed's explicit conditions](japan-giteki.md). Use ARIB STD-T108 Part 2 to fill gaps and enforce both where they overlap. Identify driver constraints, engineering margins and unverified hardware assumptions separately. A traffic estimate for several devices cannot create a channel quota.

5. **Let the application decide what to send and when.** The library decides whether the radio can transmit the requested packet now. Ordinary initialization should work without a reporting interval. Periodic, irregular, event-driven and batched traffic can coexist on one device.

6. **Separate forecasts from live decisions.** The [planner](planner.md) can estimate the cost of repeating a packet. For a real attempt, use the actual bytes, applicable radio conditions and [device-wide history](radio.md#time-and-storage). A hypothetical repeat rate must never veto a single event. Preserve known usage across reconfiguration and report uncertainty when history is missing.

7. **Make failures actionable.** Distinguish an oversized message, a required pause, an occupied channel and a hardware fault. Give the byte excess or earliest useful recheck time when known. If a packet may already have gone on air, expose that uncertainty so the application can avoid duplicate delivery.

8. **Respect device resources.** Account for energy, RAM, flash endurance and bytes on air. Evaluate storage strategies with both sparse events and bursts. Explain what a device can recover after sleep or power loss.

9. **Maintain one implementation of each rule.** Share radio calculations across firmware, offline tools and [protocol adapters](lorawan.md). Keep a single record of the radio's usage across channels and identifiers. A protocol adapter supplies its own framing and network behavior.

10. **Challenge assumptions from the user's perspective.** Follow complete sketches through realistic workloads. Include two events seconds apart after a quiet hour, a periodic report interrupted by an alarm, a backlog of mixed-size packets and a reboot during transmission. Check for unnecessary denials as well as unsafe sends. Before settling a public API, include an Arduino user review. Record what a person predicted from the sketch, what actually happened and which design decision changed. Keep AI feedback and automated checks separate.

11. **Treat documentation and examples as part of the product.** Start with the smallest working sender and receiver. Explain each parameter's meaning and units, the first attempt, what happens when the channel is busy and what success confirms. Show optional scheduling separately so readers can recognize which timing choices belong to the sketch.

## Review examples as a first-time Arduino user

Read just the sketch first. Without opening the API reference, can you tell what to connect, what the other board runs and what you will see in Serial Monitor? Explain unfamiliar pin names and describe the data that travels over the air.

Trace one reading from startup to reception. For each number, explain what it counts, its unit and why the example chose it. Show how a real input becomes bytes. For each wait, say why it happens, what the sketch skips and when it tries again. Distinguish a radio requirement from a delay chosen by the sketch.

Check the prediction against a normal run, a busy channel and a failed initialization. Can the reader tell whether a sensor was sampled, a message was sent or the receiver confirmed delivery? Start the sketch with a short description of the flow. Put a comment above a step only if the reason or unit is hard to infer. Keep setup and loop easy to scan. Aim for 20 lines in introductory sketches and move detailed recovery steps to the guide.
