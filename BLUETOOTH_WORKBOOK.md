# Bluetooth workbook: the app talks to a device over BLE

Goal: the Android app (`../enlightened`) connects to an ESP32 device over
Bluetooth Low Energy and does everything it does over WiFi today: read
status and config, change settings, set the light, press buttons, test the
alarm, restart. Same app, same screens, same device API.

Why: a device without a usable WiFi (a bedside alarm clock, a node whose
network is down, a device not set up yet) can still be reached from the
phone, and WiFi credentials can be given over BLE instead of the setup
access point.

Not the goal: a second API. BLE carries the **existing HTTP API v2**
(`/api/status`, `/api/config`, `/api/led`, ...) as requests and answers.
The firmware handles them in the same code as HTTP, and the app swaps only
the transport.

## Current state (2026-11-07, branch `split`)

**App** (`../enlightened`, Angular 22, Ionic 8, Capacitor 8, Android only,
minSdk 22, targetSdk 35):

- Every device call is in `src/app/services/ledcontrol.service.ts`: eight
  operations, all `HttpClient` against `http://<Address><path>`, built
  through two helpers, `url()` and `requestOptions()` (the
  `X-Authorization` token).

  | Operation | Request | Timeout |
  | --- | --- | --- |
  | `getStatus` | `GET /api/status` | 2 s |
  | `getDeviceSettings` | `GET /api/config` | 2 s |
  | `applyDeviceSettings` | `PUT /api/config` (partial) | 3 s |
  | `setLight` | `POST /api/led` (partial) | 3 s |
  | `pressButton` | `POST /api/button/{1,2}` | 3 s |
  | `testAlarm` | `POST /api/alarm/test?seconds=` | 3 s |
  | `restartDevice` | `POST /restart` | 3 s |

- A device is `{Address, Name, ApiToken?, LastSeenIso?}`
  (`src/app/settings.ts`); `Address` is its identity. Devices are added by
  typing an address (`devices/device-inventory.store.ts`); there is no
  discovery.
- Errors are classified from `HttpErrorResponse`
  (`core/device-error.ts`: unreachable, unauthorized, rejected, ...).
- No Bluetooth plugin yet.

**Firmware:**

- The API lives in `src/webpage.cpp` (510 lines, 11 routes), written
  straight against `AsyncWebServerRequest`. There is no transport-neutral
  layer to call from BLE.
- ESP32 boards: Feather HUZZAH32 (ESP32, 4 MB, app partition 96.9% full),
  waveshare ESP32-S3 (8 MB, 36.6%), T-Energy S3 (16 MB, 16.8%). The ESP8266
  has no Bluetooth and stays out (split workbook decision).
- `Features` in `/api/status` already tells the app what a device has.

**Protocol:** `../enlightened-protocol` has schemas and vectors for the
device API v2 (`schemas/device-api`, `vectors/device-*`). A BLE transport
spec belongs there too.

## Design

### One API, two transports

```
app: LedcontrolService ── DeviceTransport ─┬─ HttpTransport (today's HttpClient)
                                           └─ BleTransport  (Capacitor BLE plugin)

firmware: api::handle(Request) -> Response ─┬─ HTTP adapter (AsyncWebServer, webpage.cpp)
                                            └─ BLE adapter  (NimBLE GATT server)
```

- **Firmware:** the route handlers move out of `webpage.cpp` into a
  transport-neutral router, `api::handle({method, path, query, body,
  token}) -> {status, body}`. The HTTP server and the BLE server are thin
  adapters around it. One implementation of every route, host-testable.
- **App:** `LedcontrolService` keeps its eight operations and their
  signatures. Underneath, a `DeviceTransport` with one method,
  `request(method, path, body?)`, has an HTTP implementation (today's code)
  and a BLE implementation. Screens and stores don't change.

### Envelope and framing over GATT

One custom GATT service with two characteristics:

| Characteristic | Properties | Direction |
| --- | --- | --- |
| `request` | write (with response) | app → device |
| `response` | notify | device → app |

A request is a JSON envelope, an answer likewise:

```json
{"id": 7, "method": "PUT", "path": "/api/config", "token": "...", "body": {"MeasureInterval": 30}}
{"id": 7, "status": 200, "body": {"...": "the stored document"}}
```

Bodies can be larger than one BLE packet (`GET /api/config` is about 2 KB).
Each message is sent as frames of at most `MTU - 3` bytes. The first frame
starts with the total length (4 bytes, little endian), and the receiver
collects frames until it has that many bytes. The app asks for MTU 517;
the device works with whatever is agreed (23 at worst). One request at a
time per connection; `id` lets the app drop a stale answer after a timeout.

The UUIDs, envelope schema, framing and vectors (envelope in, frames out,
for MTU 23 and 247) go into `enlightened-protocol` (`schemas/ble`,
`vectors/ble-*`). The firmware and the app test their framing against the
same vectors.

### Security

The device API protects writes with `ApiToken` (`X-Authorization`). Over
BLE the token travels in the envelope. That is not enough on its own: with
no token set, anyone in radio range could change the light or read the
config, and the config holds the WiFi credentials (writable over BLE).

Proposal (to decide in B0):

- LE Secure Connections with bonding. A device with a display shows a
  6-digit passkey; a device without one uses a passkey derived from its
  `ApiToken`, or Just Works only while a pairing window is open (opened by
  button 1 long press, closed after 2 min).
- Only bonded phones may write `request`. Unbonded connections see the
  service but get "pairing required".
- Secrets stay redacted in `GET /api/config` as over HTTP.

### Advertising and discovery

- The device advertises the service UUID and its `SensorID` as name.
- The app gets an "Add via Bluetooth" scan in the device list: it scans for
  the service UUID, shows name and RSSI, and pairs.
- A device is then `{Transport: 'ble', BleId, Name, ...}` instead of
  `{Address}`. Old stored devices without `Transport` are HTTP.
- A device that has both WiFi and BLE shows up as two entries at first.
  Merging them by `SensorID` comes later, if at all (open question).

### Flash and RAM

NimBLE-Arduino (h2zero) instead of the ESP-IDF Bluedroid stack: much
smaller and enough for one GATT server. Expected cost: on the order of
150-250 KB flash and 30-50 KB heap with WiFi running (measure in B0).

- **S3 boards:** fit easily.
- **Feather (4 MB):** does not fit in today's 1.25 MB app partition. The
  move to `min_spiffs.csv` (two 1.9 MB app slots, OTA kept, smaller FS)
  must be flashed over USB once, and it erases LittleFS. So back up the
  config first (secrets are redacted in the API, so the WiFi password is
  re-entered or restored over the serial console).
- **ESP8266:** no BLE, no change.
- A build flag `ENABLE_BLE` (on for the ESP32 envs) and `ble` in `Features`.

### WiFi and BLE together

ESP32 WiFi and BLE share one radio and time-slice it. Expect slower WiFi
throughput and slightly longer HTTP answers while a phone is connected.
Check that MQTT, uploads and the S4 behaviour (no blocking without a
server) still hold with BLE on. Deep-sleep nodes: BLE stays off unless
asked for (they are not reachable anyway while asleep).

## Phases

Rules: one commit per step, each builds all envs and passes host tests (as
in the split workbook). Firmware changes on `split`'s successor branch,
app changes in `../enlightened`, contract changes in `enlightened-protocol`
with a new tag.

### B0: decisions and baseline

- [ ] Decide the open questions below (security, boards, BLE on/off by
      default, plugin).
- [ ] Spike: a NimBLE GATT echo server on the waveshare S3 next to today's
      firmware. Record flash and heap with WiFi + MQTT + BLE connected.
- [ ] Spike: the chosen Capacitor BLE plugin on the phone: scan, connect,
      MTU 517, write + notify round trip. Check it supports Capacitor 8.

### B1: transport-neutral API in the firmware (no behaviour change)

- [ ] `lib/api`: `Request`/`Response` structs and `api::handle()`. Move the
      route logic out of `webpage.cpp` route by route (status, config,
      led, buttons, alarm test, restart).
- [ ] `webpage.cpp` becomes the HTTP adapter: builds a `Request` from
      `AsyncWebServerRequest` (body collection stays), sends the
      `Response`. The device page (`/`) and CORS stay HTTP-only.
- [ ] Host tests for `api::handle()` (status codes, 503 for missing
      features, token check, partial writes).
- [ ] `api_contract.py --mutations --commands` and `check_page.py` give the
      same results as before.

### B2: BLE contract in enlightened-protocol

- [ ] Service and characteristic UUIDs, envelope schema, framing rules,
      error answers (`400` bad envelope, `401`, `413` too large, `423`
      pairing required).
- [ ] Vectors: envelopes for each API route, and their frames at MTU 23
      and 247. `check.py` validates them. Tag `v1.1.0`.

### B3: firmware BLE adapter

- [ ] `lib/ble_api` (ESP32 only, `library.json` platform filter): NimBLE
      GATT server, frame assembly into a `Request`, `api::handle()` in
      `loop()` (not in the BLE callback, same rule as the web server's
      staged config), answer as notify frames.
- [ ] Framing codec host-tested against the B2 vectors.
- [ ] Security as decided in B0 (bonding, passkey on the display or
      pairing window).
- [ ] `ENABLE_BLE`, `ble` in `Features`, config keys if B0 adds any
      (e.g. `BleEnabled`).
- [ ] Feather: partition change, documented with backup/restore steps.

### B4: transport seam in the app (no behaviour change)

- [ ] `DeviceTransport` interface; `HttpTransport` holds today's
      `HttpClient` code, timeouts and token header.
- [ ] `LedcontrolService` calls the transport; unit tests unchanged and
      green.
- [ ] `device-error.ts` classifies transport errors through a neutral
      shape (status code or "unreachable") instead of
      `HttpErrorResponse` only.

### B5: BLE transport in the app

- [ ] Capacitor BLE plugin; Android permissions (`BLUETOOTH_SCAN`,
      `BLUETOOTH_CONNECT` on 12+, location below 12).
- [ ] `BleTransport`: connect on demand, keep the connection while the app
      is in the foreground, MTU request, framing against the B2 vectors,
      one request at a time, timeouts sized for BLE (connect 5 s,
      request 3 s).
- [ ] `Device` gets `Transport` and `BleId`; storage migration keeps old
      devices as HTTP.
- [ ] "Add via Bluetooth" scan in the device list; pairing flow.
- [ ] `npm run check:protocol` covers the BLE vectors.

### B6: WiFi setup over BLE (optional)

- [ ] An unconfigured device advertises BLE; the app sets `WiFiName`,
      `WiFiPassword`, `SensorID` with one `PUT /api/config`, then restarts
      it. The setup access point stays as a fallback.

### Acceptance

- [ ] On the waveshare S3 and the Feather: every app screen works over BLE
      with WiFi off (router unplugged), including saving settings and the
      light controls.
- [ ] With WiFi and BLE both on: the S4 checks still pass (no server, no
      broker), heap stable over an hour with a phone connected.
- [ ] An unbonded phone cannot write; a wrong token answers 401.
- [ ] HTTP behaviour unchanged: `api_contract.py`, `check_page.py`, app
      over WiFi.

## Out of scope

- iOS (the app is Android only).
- OTA over BLE (too slow; OTA stays on WiFi).
- The device web page over BLE.
- Streaming status or readings by notify; the app keeps polling
  `/api/status`. A later step can add a `status` notify characteristic.
- BLE sensor nodes or a BLE gateway to go-iotedge.

## Open questions

1. **Security:** passkey on the display plus a pairing window on devices
   without one, or always require an `ApiToken` for BLE? Is Just Works
   during a button-opened window acceptable for the lamps?
2. **Boards:** both S3 boards and the Feather (needs the partition change
   and a USB flash), or S3 only?
3. **Default:** BLE on by default on ESP32 devices, or opt-in per device
   (`BleEnabled`)?
4. **App plugin:** `@capacitor-community/bluetooth-le` (check its
   Capacitor 8 support in B0) or a small own plugin?
5. **Same device twice:** keep WiFi and BLE as separate entries, or merge
   by `SensorID` and pick the transport that answers?
6. **Branch:** start from `split` once S4 is done, or from `main` after
   `split` is merged?
