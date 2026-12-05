<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0005 — Bambu printer connection

**Status:** Accepted for LAN (phase 2). Cloud sending rejected for now. Firmware work: not
started and will not be started without asking the owner.

## What exists in the fork

OrcaSlicer talks to Bambu printers through `BBLNetworkPlugin` / `BBLPrinterAgent`
(`src/slic3r/Utils/`), which load Bambu Lab's **closed-source** network plugin library at run
time. That plugin is not part of Slyce and is not covered by our licence. The printer-agent
boundary ([printer-agent.md](../HLSD/printer-agent.md)) lets us add an open agent beside it.

## What the protocol looks like (sources)

Community documentation and clients, all describing the same LAN protocol:

- [Doridian/OpenBambuAPI](https://github.com/Doridian/OpenBambuAPI) — protocol documentation
  (GFDL-1.3; we read it and implement from it, we don't copy its text into code).
- [BambuTools/bambulabs_api](https://github.com/BambuTools/bambulabs_api) (MIT) — Python client.
- [greghesp/ha-bambulab](https://github.com/greghesp/ha-bambulab) (MIT) — Home Assistant client.
- Bambu Lab's own [printer network ports](https://wiki.bambulab.com/en/general/printer-network-ports)
  page.

Summary (to be re-checked against those sources while implementing):
- **MQTT over TLS, port 8883**, user `bblp`, password = printer access code. Reports on
  `device/<serial>/report`, commands on `device/<serial>/request` as JSON with a `sequence_id`;
  `pushall` asks for a full state report.
- **FTPS (implicit TLS), port 990**, same credentials, for uploading the `.gcode.3mf`; a
  `project_file` MQTT command then starts the print.
- **Camera:** model-dependent. X-series use RTSP(S); A1/P1 use a JPEG stream over a TLS socket
  (port 6000 is reported); newer models are reported to use other ports. Verify per model.

## Bambu's authorisation change (honest summary)

- In January 2025 Bambu Lab announced an "Authorization Control" firmware change that requires
  authorised clients for many printer actions and blocked unofficial software (including
  OrcaSlicer) from controlling printers directly
  ([Hackaday](https://hackaday.com/2025/01/17/new-bambu-lab-firmware-update-adds-mandatory-authorization-control-system),
  [Tom's Hardware](https://www.tomshardware.com/3d-printing/bambu-lab-security-update-will-remove-orcaslicers-access),
  [Bambu blog](https://blog.bambulab.com/updates-and-third-party-integration-with-bambu-connect/)).
- Bambu's answer for third-party software is **Bambu Connect** (their app) and a **Developer
  Mode** that works only in **LAN-only mode**, does not require authorisation, and disconnects the
  printer from Bambu Cloud
  ([Bambu wiki: third-party integration](https://wiki.bambulab.com/en/software/third-party-integration)).
  Reports say X1 got it in firmware 01.08.05.00 (March 2025) and A/P series in June 2025
  ([All3DP](https://all3dp.com/4/bambu-labs-controversial-authorization-control-hits-budget-3d-printers/)).
- These sources are from 2025. Bambu's policy may have changed since; re-check current firmware
  notes before shipping phase 2.

## Decision

- Implement an **open LAN agent** (MQTT + FTPS + camera) behind the printer-agent boundary, for
  printers in LAN-only + Developer Mode. Document clearly in the UI that this disconnects the
  printer from Bambu Cloud.
- Keep upstream's Bambu network-plugin path available for users who choose to install Bambu's
  plugin; Slyce does not ship it.
- **Cloud sending: not implemented.** Doing it without Bambu's authorisation would mean
  extracting or impersonating Bambu's client credentials, which conflicts with their terms and
  with the brief's security rule. Revisit only if Bambu publishes an official third-party API.
- **Firmware reverse engineering / custom firmware: not started; will ask the owner first.**

## Re-check and build plan (2026-12-05, Duo 1)

**Bambu's rules today.** No 2026 change was found. Third-party control of a P1S still needs **LAN Only
mode with Developer Mode on**, both set on the printer's screen:
- The P1S path is Settings → WLAN → LAN Only, then Developer Mode on the same page, confirming a risk
  notice.
- Read-only status over MQTT works without it. Commands need it. A field report says unsigned commands
  fail with a verification error in LAN Only mode alone.
- The cost is losing Bambu Handy and cloud printing while it is on. Firmware updates then come by SD card
  or by briefly going back to the cloud.

Sources: [Rackrew handbook, checked
2026-10-30](https://rackrew.com/handbook/bambu-lan-only-developer-mode),
[P1S developer-mode guide](https://github.com/DinkFlex/bambu-p1s-developer-mode-calibration-guide/blob/main/README.md),
[owo-print field report](https://github.com/OwO-Workshop/owo-print/issues/9),
[Tom's Hardware](https://www.tomshardware.com/3d-printing/bambu-lab-removes-third-party-app-support-for-p-and-a-series-3d-printers).

**Protocol.** From OpenBambuAPI `mqtt.md`, `ftp.md`, `video.md` and `tls.md`. Those are GFDL-1.3
documentation: we implement from it and copy none of its text into code.
- **MQTT:** TLS on port 8883. User `bblp`, password the printer's LAN access code. The printer reports
  on `device/<serial>/report` and takes commands on `device/<serial>/request`.
  - `{"pushing":{"command":"pushall"}}` asks for the full state. The docs advise against sending it
    often on P1-series printers.
  - `print.project_file` starts a print. The `.gcode.3mf` is named by `url` (`ftp:///<file>`) and the
    plate by `param` (`Metadata/plate_<n>.gcode`). With `use_ams` set, `ams_mapping` is required.
  - `print.pause`, `print.resume` and `print.stop` control a running print.
  - P1-series printers send only changed fields after the first report.
- **Upload:** implicit FTPS on port 990, same credentials.
- **Camera (P1/A1):** a TLS socket on port 6000. It starts with an 80-byte login packet and then sends
  1280 × 720 JPEG frames, each behind a 16-byte header.
- **Certificates:** the printer's certificate is issued by Bambu Lab's CA, and its common name is the
  printer's **serial number**, so clients must send the serial as SNI and check the name against it.
  - The fork already ships Bambu's printer CA as `resources/cert/printer.cer` (subject
    `BBL CA2 RSA`, valid 2025–2050).
  - Older printers may chain to an earlier Bambu CA. If verification fails, the user is shown the
    certificate fingerprint and can choose to trust that one printer. Verification is never switched
    off silently.

**How it is built.** No new dependencies:
- **MQTT:** a small MQTT 3.1.1 client over Boost.Asio and OpenSSL, both already linked. It needs CONNECT,
  SUBSCRIBE, PUBLISH at QoS 0/1, PING and DISCONNECT.
- **FTPS:** the bundled libcurl, which is built with OpenSSL and FTP. The URL uses the serial as the
  host name, mapped to the printer's IP with `CURLOPT_RESOLVE`, so curl's SNI and name checks work as
  they should.

**Order.**
1. Protocol pieces with unit tests: MQTT packet encode/decode, command JSON, the camera frame parser.
2. A small command-line tool for the owner's P1S: connect, show status, upload a `.gcode.3mf`, start,
   pause, resume and stop. This allows LAN printing before any GUI work.
3. A `BambuLanPrinterAgent` behind the existing printer-agent boundary, so the Device tab and *Print*
   work in the current app. The new UI (Duo 2) then picks it up.
4. Camera, then printer discovery on the network. Until discovery exists, the IP, serial and access code
   are typed in; the printer shows all three on its screen.

**Steps 1 and 2 done (2026-12-05):** the `bambulan` library (`src/bambulan/`) and the `slyce-bambu-lan`
tool. Checked so far:
- **Unit tests** (`test_bambu_lan.cpp`): MQTT encoding and decoding, and the command and report JSON.
- **Against a local TLS stand-in and a fake printer broker:**
  - a certificate from an untrusted CA is refused, and its key is offered as a pin;
  - a wrong pin is refused;
  - a certificate whose name does not match the serial is refused;
  - a wrong access code is reported as such;
  - `status` reads the report;
  - `pause` is sent and the printer's success reply is read.
- **Not checked yet:**
  - the FTPS upload (no test server);
  - anything on a real printer.

  The first real test is the owner's P1S in LAN Only + Developer Mode.

**First real printer (2026-12-05).** The owner's P1S was on firmware in normal (cloud) mode with LAN Only
off:
- Ports 8883, 990 and 6000 answered.
- The certificate on 8883 and 990 is `CN=<serial>`, issued by `BBL CA`, and verifies against the bundled
  `resources/cert/printer.cer` with the serial as host name. No pin is needed.
- `status` logged in with the access code and read the printer's state: idle, nozzle 22.7 °C,
  bed 22.2 °C. Read-only status therefore works without Developer Mode.
- Commands (`light on/off`, the harmless check) and printing still need LAN Only + Developer Mode, and
  have not been tried on the printer yet.

