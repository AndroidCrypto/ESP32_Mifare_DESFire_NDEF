# ESP32 Mifare DESFire NDEF

This repository provides example sketches and documentation for using MIFARE DESFire EV1, EV2, and EV3 smartcards as NFC Forum Type 4 NDEF tags on ESP32 and ESP32-S3 boards.

This repository accompanies the article **Mastering NDEF on Mifare DESFire EVx NFC Cards with an ESP32** published on Medium: https://medium.com/@androidcrypto/mastering-ndef-on-mifare-desfire-evx-nfc-cards-with-an-esp32-ee35eb433299?sharedUserId=androidcrypto

The full tutorial is also available directly in this repository as a [Markdown Version](Mifare_DESFire_EVx_NDEF_Tutorial_EN.md).

## Prerequisites & Related Repositories

- **Core Library:** Requires the [DESFire_AC Library](https://github.com) (`v1.0.1` or newer).
- **Hardware Wiring & Setup Guide:** For SPI pin mappings, display setup, and general DESFire basics, refer to the [AES Authentication Repository](https://github.com) and the accompanying [Medium AES Tutorial](https://medium.com).

> [!IMPORTANT]
> **Modified `Adafruit_PN532` Library Required**
> Copy the included `Adafruit_PN532_modified/` folder into your Arduino `libraries` directory (replacing the stock version). It increases the packet buffer size to `128` bytes (`PN532_PACKBUFFSIZ`) and extends timeouts for multi-frame DESFire transfers.

## Repository Contents

- **`01_NDEF_Serial_Only/`**: Standalone Type 4 NDEF reader and writer controlled strictly via the Serial Monitor (`115200` baud). No display or Wi-Fi needed.
- **`02_NDEF_Serial_And_Display/`**: Adds live status prompts and automatic line-wrapped payload rendering on a `170x320` ST7789 TFT display using LovyanGFX.
- **`03_NDEF_Premium_CaptivePortal_Serial_Display/`**: Launches an open Wi-Fi Access Point (`DESFire-NDEF-Writer`) with a Captive Portal Web UI synchronized with both the Serial Monitor and TFT display.
- **`Adafruit_PN532_modified/`**: Pre-configured PN532 driver (`v1.3.4`).
- **`Mifare_DESFire_EVx_NDEF_Tutorial_EN.md`**: Complete English tutorial in Markdown format.

## Quick Usage (Serial Commands)

All three sketches share the same Serial Monitor command interface (`115200` baud):

- **`u:<url>`** or any URL (e.g., `https://example.com`): Queues an NDEF URI record.
- **`t:<text>`** or plain text (up to `248` chars): Queues an NDEF UTF-8 Text record (`en`).
- **`ro:1` / `ro:0`**: Enables (`0xE000`) or disables (`0xEEEE`) smartphone Read-Only protection.
- **`c`**: Cancels a queued write job and returns to listening mode.

## Tested Environment

- **Arduino IDE:** `2.3.11` (macOS)
- **ESP32 Board Package:** `3.3.13` (Enable *USB CDC On Boot* for ESP32-S3)
- **DESFire_AC:** `1.0.1`
- **Adafruit_PN532:** `1.3.4` (modified)
