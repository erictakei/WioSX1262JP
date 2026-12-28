# WioSX1262JP development rules

Use the [library design principles](docs/design-principles.md) as the basis for API design, implementation and review.

This checkout targets the XIAO ESP32S3 with the Wio-SX1262 B2B kit in Japan. Read [the hardware evidence](docs/japan-giteki.md) and [checker contract](docs/settings.md) before editing the radio or advising on settings. Apply the [shared skill](.agents/skills/wio-sx1262-jp/SKILL.md) to consumer reviews.

- Use the guarded `Radio::send` path for all P2P transmissions. Preserve the separate raw listener and in-memory simulator. Read [radio behavior](docs/radio.md) before editing the transaction. Keep driver handles, raw SPI, arbitrary TX, bypass flags and hidden retries out of the public interface. Unsupported builds must fail. Never use real location logs as fixtures.
- Apply Seeed's explicit parameters first. Fill gaps with ARIB STD-T108 Part 2. Enforce both where they overlap. Keep test observations and driver margins separate from supplier limits. Never offer a carrier-sense threshold override.
- Keep application packet formats outside the library. Use `checkPacket` for P2P diagnostics and `check` for ideal timing. Report every error, unsupported condition and outstanding verification item. Never present a checker status as certification or approval to transmit.
- Cite public certificates and technical documents by direct URL. Do not add PDFs, support messages, private names, recordings or mail attachments. Clearly label the maintainer's summaries of supplier guidance.
- Write docs and examples in English. Keep the two skill copies identical. Run `./test/run.sh` and compile relevant examples on the pinned toolchain in [README](README.md). Keep tests offline. Record changes to assumptions and any tests that could not be run.
- Keep Japan-specific rules in WioSX1262JP only. A downstream adapter calls `planUplink` with effective settings and the full PHY payload length. Keep LoRaWAN network logic in the adapter. Never add the adapter as a dependency of this package.
- Review [the LoRaWAN uplink checks](docs/lorawan.md) before proposing a network adapter. Keep experiments out of the current radio API.
