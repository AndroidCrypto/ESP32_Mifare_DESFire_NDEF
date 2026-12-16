# Mastering NDEF on Mifare DESFire EVx NFC Cards with an ESP32
**A Hands-On Guide to Reading and Writing NFC Forum Type 4 Tags with Serial Control, ST789 TFT Display, and a Bonus Captive Portal Web Interface**

This article extends my series on MIFARE DESFire EVx NFC smartcards by showing how to use DESFire tags as a standard storage medium for **NDEF messages** — making them readable by any modern Android or iOS smartphone without a custom app.

## Topics of This Tutorial
- Previous Tutorials on MIFARE DESFire EVx Cards
- Hardware and Software Used
- What Are NDEF Messages?
- How DESFire Implements NFC Forum Type 4 Tags (ISO 7816-4 Structure)
- Reading NDEF Tags via Pure ISO 7816-4 Commands (`IsoNdefReader.h`)
- Writing URL and Text Records with Serial Control & ST7789 TFT Display
- **Bonus:** Standalone Captive Portal Wi-Fi Access Point for Smartphone-Based NDEF Writing

---

## Hardware and Software Used

### Hardware & SPI Wiring

```text
+----------------------+---------------+---------------+
| Signal               | ESP32 Classic | ESP32-S3      |
+----------------------+---------------+---------------+
| PN532 SCK            | GPIO 32       | GPIO 10       |
| PN532 MISO           | GPIO 33       | GPIO 11       |
| PN532 MOSI           | GPIO 25       | GPIO 12       |
| PN532 SS (CS)        | GPIO 26       | GPIO 13       |
| PN532 IRQ            | GPIO 27       | GPIO 16       |
+----------------------+---------------+---------------+
| TFT BL               | GPIO 21       | GPIO 38       |
| TFT CS               | GPIO 15       | GPIO 6        |
| TFT DC               | GPIO 2        | GPIO 7        |
| TFT RST              | -1            | GPIO 5        |
| TFT MOSI             | GPIO 13       | GPIO 9        |
| TFT SCLK             | GPIO 14       | GPIO 8        |
+----------------------+---------------+---------------+
```

### Software Environment
- **Arduino IDE:** `v2.3.11` (macOS)
- **ESP32 Board Package:** `v3.3.13` (enable *USB CDC On Boot* for ESP32-S3)
- **`DESFire_AC` Library (`v1.0.1`):** [GitHub Repository](https://github.com)
- **`LovyanGFX`:** SPI graphics driver for the `170x320` ST7789 display
- **`Adafruit_PN532` (`v1.3.4`, modified):** Packet buffer increased to `128` bytes (`#define PN532_PACKBUFFSIZ 128`)

---

## What Are NDEF Messages?

**NDEF** (**NFC Data Exchange Format**) is a lightweight binary container defined by the **NFC Forum** so smartphones can read tags natively without custom apps:

1. **NDEF Message:** Top-level container holding one or more records.
2. **NDEF Record:** Starts with a header (`0xD1` for a single Short Record) and a record type — typically **`U` (`0x55`)** for URI/URL records (with 1-byte compression prefixes like `0x04` for `https://`) or **`T` (`0x54`)** for UTF-8 Text records (with language code `"en"`).

---

## How MIFARE DESFire Stores NDEF (NFC Forum Type 4 Tag)

MIFARE DESFire implements the **NFC Forum Type 4 Tag Specification** via an ISO-selectable application (`AID 0xEEEE10`, ISO FID `0xE110`, DF Name `D2 76 00 00 85 01 01`, `KeySettings 0x0F`, `2` AES-128 keys) and two Standard Data Files (`0xCD`) in `Plain` mode:

```text
+-----------------------+------+--------+----------+-------+---------+--------------------------------------+
| File Role             | FID  | ISO ID | Type     | Size  | Comm    | Access Rights (AR)                   |
+-----------------------+------+--------+----------+-------+---------+--------------------------------------+
| Capability Container  | 0x01 | 0xE103 | Std Data | 15 B  | Plain   | 0xE000 (Read: FREE, Write: Key #0)   |
| NDEF Data File        | 0x02 | 0xE104 | Std Data | 300 B | Plain   | 0xE000 (Read-Only) / 0xEEEE (Free)   |
+-----------------------+------+--------+----------+-------+---------+--------------------------------------+
```

### Maximum Usable Payload Lengths (Short Record `SR = 1`)
- **Text Record (`0x54`):** Up to **`252` UTF-8 characters** (`2B` NLEN + `4B` header + `1B` status + `2B` `"en"` = `9B` overhead).
- **URI Record (`0x55`):** Up to **`254` body characters** (`2B` NLEN + `4B` header + `1B` prefix = `7B` overhead), reaching **`265` characters** total with compressed prefixes like `https://www.` (`0x02`).

```text
+============================================================================+
|         MIFARE DESFIRE EVx - NFC FORUM TYPE 4 TAG MEMORY LAYOUT            |
+============================================================================+
| PICC ROOT LEVEL (AID: 0x000000)                                            |
|  └── ISO Application (DESFire AID: 0xEEEE10 | ISO FID: 0xE110)             |
|       ├── ISO DF Name : D2 76 00 00 85 01 01 (NFC Forum Type 4 Tag App)    |
|       ├── KeySettings : 0x0F (2x AES-128 Keys: #0 Master, #1 File Key)     |
|       │                                                                    |
|       ├── [File 0x01 | ISO FID: 0xE103] Capability Container (CC File)     |
|       │    ├── Type / Comm : Standard Data File (0xCD) | Plain             |
|       │    ├── Size / AR   : 15 Bytes | 0xE000 (Read: FREE, Write: Key #0) |
|       │    └── Content     : Mapping v2.0 | Max R/W | Link -> 0xE104 (300B)|
|       │                                                                    |
|       └── [File 0x02 | ISO FID: 0xE104] NDEF Data File (300 Bytes)         |
|            ├── Type / Comm : Standard Data File (0xCD) | Plain             |
|            ├── AccessRights: 0xE000 (Read-Only) or 0xEEEE (Writable)       |
|            └── Payload     : [NLEN (2B, Big-Endian)] || [NDEF Record ...]  |
+============================================================================+
```

---

## Reading NDEF Tags via Pure ISO 7816-4 Commands (`IsoNdefReader.h`)

Reading requires no DESFire authentication — only standard ISO 7816-4 APDUs:

1. Select Type 4 Tag DF Name: `00 A4 04 00 07 D2 76 00 00 85 01 01 00`
2. Select (`00 A4 00 0C 02 E1 03`) and read 15 bytes (`00 B0 00 00 0F`) from the CC file to locate `0xE104`.
3. Select `0xE104`, read the 2-byte `NLEN` length (`00 B0 00 00 02`), and fetch the payload in 48-byte `READ BINARY` (`0xB0`) chunks.

```cpp
NdefReadResult tagData = readIsoType4NdefTag(nfc);
if (tagData.ok) {
  Serial.println(tagData.payload.data());
}
```

---

## Writing URL and Text Records (`02_NDEF_Serial_And_Display.ino`)

The writer stays in non-blocking **Reader Mode** until you send a command over Serial (`115200` baud):

```text
+----------------------+------------------------------------------------------------------+
| Command              | Action                                                           |
+----------------------+------------------------------------------------------------------+
| [url] or u:[url]     | Queue an NDEF URI record (auto-prepends https:// if missing)     |
| [text] or t:[text]   | Queue an NDEF UTF-8 Text record (en, max 248 chars)              |
| ro:1 / ro:0          | Enable (0xE000) or disable (0xEEEE) smartphone Read-Only lock    |
| c                    | Cancel a pending write job and return immediately to Reader Mode |
| ?                    | Print the command reference table in the Serial Monitor          |
+----------------------+------------------------------------------------------------------+
```

### Smart Write Pipeline
1. **Low-Memory Guard (`< 200 B`):** Checks `plainGetFreeMemory()` and formats the PICC (AES with 2K3DES fallback) if needed.
2. **In-Place Overwrite:** Reuses an existing `300 B` File `0x02` inside `0xEEEE10` without recreating the application.
3. **Read-Only Protection:** Locks File `0x02` with `0xE000` (and CC byte 14 = `0xFF`) when `ro:1` is active.
4. **Readback & TFT Display:** Verifies the written record via `readIsoType4NdefTag()` and renders it wrapped on the ST789 display.

---

## Bonus: Captive Portal Wi-Fi Access Point (`03_NDEF_Premium`)

In 03_NDEF_Premium_CaptivePortal_Serial_Display.ino, NdefPortal::begin("DESFire-NDEF-Writer") launches an open SoftAP (192.168.4.1) with wildcard DNS redirection so smartphones automatically open the HTML5 NDEF Writer page. Web UI, Serial Monitor, and TFT display share the exact same queue state.
cpp NdefPortal::begin("DESFire-NDEF-Writer"); // Inside loop(): NdefPortal::update(); processSerialNdefCommands(); 

## Source Code

All sketches, headers, and the modified Adafruit_PN532 library are available in the ESP32_Mifare_DESFire_NDEF Repository alongside the DESFire_AC Library.
