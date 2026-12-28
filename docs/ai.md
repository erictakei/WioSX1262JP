# Review a project with Codex or Claude Code

The repository includes [shared instructions](../AGENTS.md). [CLAUDE.md](../CLAUDE.md) imports them. The two skills have the same content and run the same offline checker. No global installation, API key, board or network connection is required to run that checker.

| Client | Repository skill | Explicit invocation |
| --- | --- | --- |
| [Codex](https://developers.openai.com/codex/skills/) | [.agents/skills/wio-sx1262-jp](../.agents/skills/wio-sx1262-jp/SKILL.md) | `$wio-sx1262-jp` |
| [Claude Code](https://code.claude.com/docs/en/skills) | [.claude/skills/wio-sx1262-jp](../.claude/skills/wio-sx1262-jp/SKILL.md) | `/wio-sx1262-jp` |

Open the checkout in the client and start a new session after installing or changing the skill. For another project, copy the appropriate `wio-sx1262-jp` folder under its project skills directory, keeping any existing project instructions intact. Set `WIO_SX1262_JP_ROOT` to the absolute path of the trusted library checkout before starting the client. Refresh copied skills when the library changes. Arduino dependencies alone do not install skills in a consumer project.

Use [the Seeed evidence and ARIB operating conditions](japan-giteki.md) as the sources for Japanese operating limits. Cite the applicable condition for each proposed restriction. Distinguish implementation overhead, hardware support and hardware checks from mandatory radio conditions. Treat the number of senders as an optional traffic estimate. Never impose a channel-wide quota, infer unknown traffic or turn a coexistence recommendation into a device rejection.

Try this prompt after invoking the skill.

> Review a 9-byte application payload in a W1 packet every 30 seconds at 923.2 MHz, BW125, SF7, CR 4/5 and 14 dBm on this kit in Japan. Use checker defaults for other values. Report every finding and its source. Keep the sketch offline.

Expect a `power` error. Using the default 8 dBm leaves the four hardware verification items and a live schedule check. Ask the assistant to list assumed inputs, calculated airtime, hardware checks and any untested paths. Check [the source notes](japan-giteki.md) yourself before relying on its interpretation.

## Plan traffic and generate an example

The [traffic planner](planner.md) accepts periodic and event-driven data, batches and varying lengths together. The UI and command-line tool use the same calculation and sketch generator. The optional command-line workflow needs Node.js 18 or newer and a C++17 compiler.

> Plan one transmitter at the default link, sending 20 bytes every ten seconds for 360 packets. At 10,050 ms two events trigger additional requests for 8 and 42 bytes at the same instant. Show the first delays, the next try times, and the peak hourly reservation. Generate and compile an Arduino example offline. Do not upload it.

Expect waits of 77 ms and 188 ms in this clear-channel simulation. Inspect the actual link, header, payload sizes and recovery behavior. The initial startup delay sits outside the timeline. The generated sketch uses synthetic bytes and **can transmit when flashed**. Ask for typical and worst bursts separately when the event rate is unknown.

The workflow aids review. Actual restrictions come from the library API, compilation checks and tests. A modified dependency or another sketch can bypass those boundaries. See [Claude Code memory and imports](https://code.claude.com/docs/en/memory).
