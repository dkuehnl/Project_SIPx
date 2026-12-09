# Parser

Turns a raw SIP message into a plain `SIPMessage` struct — requests and responses alike.

The parser only **extracts text**. It does not convert values into numbers, does not evaluate SIP semantics and never repairs the input. What was on the wire is what ends up in the struct — including duplicates, malformed headers and broken start-lines — so higher-level modules can decide how to deal with non-RFC-compliant messages.

---

## Design Principles

- **Text only** — all values are stored as received; numeric conversion is done by the module that needs the value.
- **Nothing gets lost** — every line ends up in exactly one place (see [Header Handling](#header-handling)).
- **No evaluation** — a missing, empty or malformed header simply leaves its field empty.
- **Keep going** — a broken start-line or header never stops parsing; the rest of the message is parsed normally.
- **Self-contained result** — `SIPMessage` holds owned copies; the input buffer can be released after parsing.
- **Framing is the caller's job** — `parse_message()` expects exactly one complete message with CRLF line endings.
- **Loosely coupled** — usable standalone or within the SIPxApp, with or without logging and event dispatching.

---

## Architecture

```
raw message ─► SIPParser::parse_message() ─► start-line ─► header lines (unfolded) ─► dispatch ─► SIPMessage
                                                                                          │
                                                                   known-header table (constexpr)
                                                                   + bitset for duplicate detection
```

| Component | Responsibility |
|---|---|
| `SIPParser` | Entry point. Parses start-line, header lines and body; optionally reacts to `RAW_MESSAGE_RECEIVED` and dispatches `MESSAGE_PARSED`. |
| `SIPMessage` | Plain data struct without logic or getters. Holds start-line data, known headers in dedicated fields and all remaining lines as raw `Header` entries. |

Known headers are described in a single `constexpr` table (name, compact form, handler, list flag). Dispatching and duplicate detection are done centrally; the handlers only decompose values. Plain text and list headers share generic handler templates bound to the target field via member pointer.

---

## Start-Line

The start-line is checked **structurally only** — methods and status codes are not validated.

| Type | Structure | Fields |
|---|---|---|
| `REQUEST` | `Method SP Request-URI SP SIP/2.0` — three non-empty tokens, single SP | `method`, `request_uri` |
| `RESPONSE` | `SIP/2.0 SP Status-Code [SP Reason-Phrase]` | `status_code`, `reason` |
| `UNKNOWN` | anything else (e.g. missing URI, double SP, trailing SP, other version) | `malformed_start_line` (raw) |

`SIP/2.0` is compared case-sensitively, so e.g. `sip/2.0` results in `UNKNOWN`. In any case, headers and body are parsed normally.

---

## Header Handling

| Case | Field | `malformed_header` | `duplicate_header` | `unknown_header` |
|---|---|---|---|---|
| Known header, single occurrence | parsed | – | – | – |
| Known header, cannot be decomposed | empty | raw value | – | – |
| Single-value header, repeated | first occurrence | first, if malformed | every further occurrence (unparsed) | – |
| List header, multiple lines / values | all valid elements | each malformed element | – | – |
| Missing or empty header | empty | – | – | – |
| Unknown header (also repeated) | – | – | – | raw entry |
| Invalid line (no `:`, empty name, continuation line without preceding header) | – | `{"", whole line}` | – | – |

- The **first occurrence** of a single-value header occupies its field — even if it is malformed. Further occurrences are never parsed.
- The same applies to **parameters**: the first `tag`, `branch`, `transport` or `expires` fills its field, repeated ones stay in the remaining parameters.
- Long and compact form (`Call-ID` / `i`) count as the same header; matching is case-insensitive.
- Header names in `unknown_header`, `malformed_header` and `duplicate_header` are stored **as received**. Compact forms without dedicated field (e.g. `s` for Subject, `x` for Session-Expires) are not mapped to their long form.

### Line Folding

Continuation lines starting with SP/HTAB are appended to the preceding header before parsing; each LWS run is replaced by a single SP (RFC 3261 §7.3.1, §25.1). This also applies to the values stored in `unknown_header`, `malformed_header` and `duplicate_header`.

```
Subject: I know you're there,          ─►   "I know you're there, pick up the phone"
         pick up the phone
```

A continuation line directly after the start-line has no header to belong to and ends up in `malformed_header`.

### Whitespace

Optional whitespace defined by the grammar is accepted and dropped:

- around `/` and `:` in Via (`SIP / 2.0 / UDP host : 5060`) — `Via::transport` is stored as `SIP/2.0/UDP`
- SP or HTAB between number and method in CSeq
- around `;` and `=` of parameters

### URIs

From, To and Contact URIs are split into scheme, user, host, port and parameters. URI headers (`?hname=hvalue&...`) are appended to `uri_params` with their leading `?`:

```
<sip:a@b;transport=tcp?subject=x>   ─►   transport = "tcp", uri_params = "?subject=x"
```

For `tel` URIs the complete number ends up in `user`.

### Known Headers

| Header | Compact | Type | Field |
|---|---|---|---|
| Call-ID | `i` | single | `call_id` |
| Content-Length | `l` | single | `content_length` |
| Content-Type | `c` | single | `content_type` |
| Max-Forwards | – | single | `max_forwards` |
| From | `f` | single | `from` (`NameAddr`) |
| To | `t` | single | `to` (`NameAddr`) |
| CSeq | – | single | `cseq` (`CSeq`) |
| Via | `v` | list | `via` (`std::vector<Via>`) |
| Contact | `m` | list | `contacts` (`std::vector<Contact>`) |
| Route | – | list | `route` (raw entries) |
| Record-Route | – | list | `record_route` (raw entries) |
| Allow | – | list | `allow` |
| Supported | `k` | list | `supported` |
| Require | – | list | `require` |

A header counts as **malformed** only if it cannot be decomposed structurally:

| Header | Malformed if |
|---|---|
| From / To / Contact | unclosed `<` or `"`, quoted display-name without `<...>`, URI without or with empty scheme, empty host, unclosed `[`, trailing text after host |
| Via | sent-protocol not `name/version/transport`, no whitespace before sent-by, empty host, unclosed `[`, trailing text after host |
| CSeq | no SP/HTAB between number and method |

Plain string headers (Call-ID, Content-Length, Content-Type, Max-Forwards), token lists and Route entries are never malformed.

---

## Usage

```cpp
#include "parser/SIPParser.h"

SIPParser parser;   // no dispatcher, no logging

constexpr std::string_view raw =
    "INVITE sip:bob@b.example.com SIP/2.0\r\n"
    "Via: SIP/2.0/UDP pc1.a.example.com:5060;branch=z9hG4bK1\r\n"
    "From: <sip:alice@a.example.com>;tag=1\r\n"
    "To: <sip:bob@b.example.com>\r\n"
    "Call-ID: abc@a.example.com\r\n"
    "CSeq: 1 INVITE\r\n"
    "Content-Length: 0\r\n"
    "\r\n";

const SIPMessage msg = parser.parse_message(raw);

if (!msg.is_complete)                   { /* no header terminator found */ }
if (msg.type == MessageType::UNKNOWN)   { /* see msg.malformed_start_line */ }

std::cout << msg.cseq.method << '\n';           // "INVITE"
for (const auto& h : msg.duplicate_header) {    // unexpected repetitions
    std::cout << h.name << ": " << h.value << '\n';
}
```

`get_total_pkt_count()` and `get_incomplete_pkt_count()` return the number of `parse_message()` calls and how many of them were incomplete. A parser instance is **not thread-safe**; use one instance per thread.

### Event Integration

If an `EventDispatcher` is passed to the constructor, the parser registers itself as listener, parses `RAW_MESSAGE_RECEIVED` events and dispatches `MESSAGE_PARSED`. Dispatcher and `SIPLogWriter` are optional and not owned — the caller keeps them alive for the lifetime of the parser.

---

## Tests

Unit tests are written with GoogleTest and located in `testing/parser/`; test messages live in `SIPTestMessages.h`. Tests are built by default (`SIPX_BUILD_TESTS=ON`), target `sipx_parser_tests`.

---

## Files

| File | Content |
|---|---|
| `SIPParser.h/.cpp` | Parser class, known-header table, decomposition helpers |
| `SIPMessage.h` | `SIPMessage` and sub-structs (`NameAddr`, `Via`, `CSeq`, `Contact`, `Header`) |

---

## Limitations

- Leading CRLFs before the start-line (e.g. keep-alives on stream transports) are not skipped; the message is reported as `is_complete == false`.
- Messages with bare LF line endings are reported as `is_complete == false`.
