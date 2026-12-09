# Project SIPx

## About

Project SIPx is **not** meant to be another ready-to-use SIP framework like the ones already available out there.  
The goal here is to build a **low-level SIP toolkit** aimed at developers, DevOps engineers, and anyone who needs **full control over a SIP stack**.

The framework is intentionally designed to impose as little logic as possible.  
Instead of forcing predefined behaviors, SIPx hands most decisions over to the user.  
Every component is kept minimal and implements only the absolute basics.

The goal is to provide a SIP stack that makes it easy not only to generate and handle standard SIP calls, but also to simulate **edge cases**, protocol violations, and non-RFC-compliant behavior.  
This makes testing other SIP components (e.g. IMS P-CSCF, S-CSCF, AS, etc.) in error and corner-case scenarios extremely straightforward.

> **Note:**  
> Users of this framework should have solid knowledge of SIP and IMS.

---

## Modules

The following modules will be available in the final version:

- **SIP Parser** (`/parser`)
- **Log Writer** (`/logwriter`)
- **Register Logic** (`/register`)
- **Call Logic** (`/call`)
- **Media Handling** (`/media`)
- **Core Application** (`/app`)
- **Network Module** (`/network`)
- **Event-Handler** (`/eventhandler`)

Each module is fully standalone and can be extracted and integrated into other projects.  
(Some minor modifications might be required depending on your setup.)

Modules never depend on each other's concrete classes. Cross-cutting services such as logging are reached through small interfaces (e.g. `ILogWriter`) that are injected via the constructor and are optional — a module works without them.

Additional details for each module can be found in their respective subdirectories.

---

## Logging

All modules log through the `ILogWriter` interface (`logwriter/ILogWriter.h`). The interface consists of two functions only — `is_enabled(level)` and `log(level, module, message)` — so it can be backed by `SIPLogWriter` or by any other logging library through a small adapter.

```cpp
SIPLogWriter logger(LogConfig{ .level = LogLevel::Info });   // default log directory
SIPNetwork   net(logger);                                    // module with logging
SIPNetwork   quiet;                                          // NullLogger, no logging
```

`SIPLogWriter` is an asynchronous file logger:

- **Non-blocking for the engine** — `log()` copies the message into a fixed-size record and queues it; formatting and file I/O run in a dedicated backend thread.
- **One file per run** — `sipx_YYYYMMDD_HHMMSS_mmm.log` (UTC), opened once and kept open.
- **Default location** — `%LOCALAPPDATA%\SIPx\logs` on Windows, `$XDG_STATE_HOME/sipx/logs` (fallback `~/.local/state/sipx/logs`) on Linux, or any directory passed in `LogConfig`.
- **Line format** — `2026-12-08T13:01:00.123Z WARN  [parser]: message` (ISO 8601, UTC).
- **Safe shutdown** — pending messages are written before the logger is destroyed; `flush()` waits on demand.

Planned: lock-free ring buffers, buffered writes, overload protection, size-based rotation, syslog/Event Log sink for errors, a dedicated SIP trace channel and crash-safe signal handling.  
See [`logwriter/README.md`](logwriter/README.md) for details.

---

## Roadmap

| Module       | Status         |
|--------------|----------------|
| Parser       | ✔️ done        |
| Logwriter    | 🔧 in progress |
| Call         | ❌ not started  |
| Register     | 🔧 in progress  |
| Media        | ❌ not started  |
| Network      | 🔧 in progress  |
| App          | 🔧 in progress |
| EventHandler | ✔️ done        | 

---

## Support

If you encounter any issues, feel free to open an Issue in the repository.  
Please provide as much detail as possible so I can look into the problem quickly.

---

## Contribution

Pull requests are welcome!  
However, I reserve the right to modify or decline proposals depending on how well they fit the project’s goals.
