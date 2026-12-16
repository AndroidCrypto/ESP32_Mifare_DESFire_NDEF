DESFire_AC v1.0.1 | NDEF 03: Premium (Web AP + Serial + TFT)
This sketch is running on platform S3
Display is initialized.
Found chip PN532
Firmware ver. 1.6
[PN532] NFC Reader is ready.
DESFire_AC Library v1.0.1 (Major: 1, Minor: 0, Build: 1)
[CRYPTO] NIST AES-CMAC Self-Test PASSED! (K1/K2 & Padding verified)

========================================
 NDEF Captive Access Point Started
 SSID : DESFire-NDEF-Writer
 IP   : 192.168.4.1
 Mode : Listening (waiting for web command)
========================================

+------------------------------------------------------------------------------+
| NDEF SERIAL COMMANDS (SYNCHRONIZED WITH CAPTIVE PORTAL WEB UI & TFT)         |
+------------------------------------------------------------------------------+
| <url> or u:<url>   -> Queue NDEF URI record  (e.g. https://example.com)      |
| <text> or t:<text> -> Queue NDEF Text record (e.g. Hello DESFire!,max 248ch) |
| ro:1 / ro:0        -> Set Read-Only lock ON (1) or OFF (0)                   |
| c                  -> Cancel pending write & return to listening mode        |
| ?                  -> Show this help                                         |
+------------------------------------------------------------------------------+

[PORTAL] Queued NDEF URI (22 bytes, Read-Only): "https://www.github.com"
[NDEF] Free PICC memory: 2048 bytes
[SUCCESS] NDEF verified: https://www.github.com
[NDEF] Write job finished. Back to listening mode.
[NFC] Card removed.
[NDEF URI ] https://www.github.com
[NFC] Card removed.

[SERIAL] Queued NDEF URI (43 bytes, Read-Only): "https://github.com/AndroidCrypto/DESFire_AC"
[NDEF] Free PICC memory: 2048 bytes
[SUCCESS] NDEF verified: https://github.com/AndroidCrypto/DESFire_AC
[NDEF] Write job finished. Back to listening mode.
[NFC] Card removed.
