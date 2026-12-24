# Peripheral telemetry

Drivers register each logical port before USB starts and publish its latest payload. TIMER2 copies the records under `irq_lock()` into a latest-wins snapshot. The USB worker adds framing; the capture layer does not query individual drivers. The snapshot timestamp is the copy time, not the acquisition time of each sensor.

## Wire format

The existing six-byte envelope has type `0x01`, flags/request ID/sequence ID all zero, and little-endian `u16` payload length. The telemetry payload contains:

```text
0x09 | uptime_us:u64 LE | capture_sequence:u32 LE | records ...
record = port_id:u8 | length:u8 | payload[length]
```

The capture sequence increments before the latest-wins slot can overwrite a sample. Compare it modulo 2³² within one boot. Port IDs `0–3` name E1–E4 and `4–13` name A1–A10, independent of provider or order. Unconfigured ports are omitted. Reject duplicate, unregistered or truncated records.

Before streaming, read the schema with vendor interface IN request `0x06` (request 44 bytes): `version:u8=1 | count:u8 | (id:u8, kind:u8, encoding:u8)[count]`. Kinds `1–4` denote encoder counts, raw ADC, PWM pulse width in ns, and a vector. Encodings `1–3` denote signed little-endian `i16`, `i32`, and three `i16` values. For example, a different producer can claim A5 (ID 8) by disabling the A5 analog sensor and registering ID 8 with its own kind and encoding. Duplicate registration is rejected.

The current board uses six `i16` inputs and eight `i32` values for a 91-byte frame. The port registry reserves at most 109 record bytes so the full frame fits into one 128-byte ISO packet. `trikRuntime` needs the paired per-port decoder. The telemetry control requests and scalar port command encodings are unchanged; a scalar GET cannot decode a vector payload.

The schema describes readings. SET payloads are decoded by the selected port's command handler. The PWM handler retains the existing one-word pulse and two-word period/pulse forms; another port can register a setter with a different payload. I²C still allows up to eight bytes per SET payload.
