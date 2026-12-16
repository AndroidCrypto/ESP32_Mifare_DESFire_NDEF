/*
  ============================================================================
  DESFire_AC Library - NDEF Example 03: Premium Edition
  (Captive Portal Wi-Fi AP + Serial Monitor Control + ST7789 TFT Display)
  ============================================================================
  Description:
    Full-featured NFC Forum Type 4 Tag (NDEF) Reader & Writer for MIFARE
    DESFire EV1 / EV2 / EV3 smartcards combining three synchronized interfaces:
      1. Captive Access Point ("DESFire-NDEF-Writer") with responsive Web UI
         for smartphones/laptops (auto-popup DNS redirect + live JSON status).
      2. Interactive Serial Monitor control (115200 baud) sharing the exact
         same write queue and status state as the Web UI.
      3. Live 1.9" ST7789 (170x320) TFT status & payload display (LovyanGFX).

  Serial Commands (synchronized with Web UI):
    - <url> or u:<url>   -> Queue NDEF URI record  (e.g. https://example.com)
    - <text> or t:<text> -> Queue NDEF Text record (e.g. Hello DESFire!)
    - ro:1 / ro:0        -> Toggle Read-Only lock for smartphones (default: 1)
    - c                  -> Cancel pending write & return to listening mode
    - ?                  -> Show Serial command help

  Required Project Headers:
    - Lov_Esp32_CYD_ST7789_170_320.h / Lov_Esp32_S3_ST7789_170_320.h
    - Ada_PN532.h, DESFire_AC.h, IsoNdefReader.h,
      NdefCaptivePortal.h, NdefLandscapeDisplay.h
  ============================================================================
*/

#include <Arduino.h>
#include <array>

// ============================================================================
// Program & Version Metadata
// ============================================================================
const char* PROGRAM_VERSION = "DESFire_AC v1.0.1 | NDEF 03: Premium (Web AP + Serial + TFT)";

// ============================================================================
// Board-Specific Display & SPI Pin Configuration (ESP32 vs. ESP32-S3)
// ============================================================================
#if defined(CONFIG_IDF_TARGET_ESP32) || (defined(ARDUINO_ARCH_ESP32) && !defined(CONFIG_IDF_TARGET_ESP32S2) && !defined(CONFIG_IDF_TARGET_ESP32S3) && !defined(CONFIG_IDF_TARGET_ESP32C3) && !defined(CONFIG_IDF_TARGET_ESP32C5) && !defined(CONFIG_IDF_TARGET_ESP32C6) && !defined(CONFIG_IDF_TARGET_ESP32H2))
#define TFT_BL 21
#define TFT_CS 15
#define TFT_DC 2
#define TFT_RST -1
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_MISO -1
#include "Lov_Esp32_CYD_ST7789_170_320.h"
const uint8_t DISPLAY_LANDSCAPE = 3;

#define NFC_SCK 32
#define NFC_MISO 33
#define NFC_MOSI 25
#define NFC_SS 26
#define NFC_IRQ 27
#define NFC_RES -1
#define PROCESSOR_NAME "ESP32"

#elif defined(CONFIG_IDF_TARGET_ESP32S3) || defined(__ESP32_S3__)
#define TFT_BL 38
#define TFT_CS 6
#define TFT_DC 7
#define TFT_RST 5
#define TFT_MOSI 9
#define TFT_SCLK 8
#define TFT_MISO -1
const uint8_t DISPLAY_LANDSCAPE = 3;
#include "Lov_Esp32_S3_ST7789_170_320.h"

#define NFC_SCK 10
#define NFC_MISO 11
#define NFC_MOSI 12
#define NFC_SS 13
#define NFC_IRQ 16
#define NFC_RES -1
#define PROCESSOR_NAME "S3"
#endif

#include "Ada_PN532.h"
#include "DESFire_AC.h"
#include "IsoNdefReader.h"
#include "NdefCaptivePortal.h"
#include "NdefLandscapeDisplay.h"

bool COMM_DEBUG_PRINT = false;  // Set to true for raw ISO 7816-4 APDU hex dumps
DESFire_AC desfire(&nfc, COMM_DEBUG_PRINT);

// ============================================================================
// Serial Monitor Control (Synchronized with NdefPortal Web State)
// ============================================================================
void printSerialHelp() {
  Serial.println("\n+------------------------------------------------------------------------------+");
  Serial.println("| NDEF SERIAL COMMANDS (SYNCHRONIZED WITH CAPTIVE PORTAL WEB UI & TFT)         |");
  Serial.println("+------------------------------------------------------------------------------+");
  Serial.println("| <url> or u:<url>   -> Queue NDEF URI record  (e.g. https://example.com)      |");
  Serial.println("| <text> or t:<text> -> Queue NDEF Text record (e.g. Hello DESFire!,max 248ch) |");
  Serial.println("| ro:1 / ro:0        -> Set Read-Only lock ON (1) or OFF (0)                   |");
  Serial.println("| c                  -> Cancel pending write & return to listening mode        |");
  Serial.println("| ?                  -> Show this help                                         |");
  Serial.println("+------------------------------------------------------------------------------+");
}

void processSerialNdefCommands() {
  if (Serial.available() <= 0) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  if (line == "?") {
    printSerialHelp();
    return;
  }

  if (line.equalsIgnoreCase("c")) {
    NdefPortal::ndefWritePending = false;
    NdefPortal::currentPortalState = NdefPortal::STATE_IDLE;
    *(NdefPortal::ndefPendingPayload.data() + 0) = '\0';
    snprintf(NdefPortal::ndefStatusMessage.data(), NdefPortal::ndefStatusMessage.size(),
             "IDLE - Cancelled via Serial Monitor (listening only).");
    Serial.println("[SERIAL] Pending NDEF write cancelled. Returned to listening mode.");
    return;
  }

  if (line.equalsIgnoreCase("ro:1")) {
    NdefPortal::ndefReadOnly = true;
    Serial.println("[SERIAL] Smartphone Read-Only lock: ENABLED (0xE000)");
    return;
  }

  if (line.equalsIgnoreCase("ro:0")) {
    NdefPortal::ndefReadOnly = false;
    Serial.println("[SERIAL] Smartphone Read-Only lock: DISABLED (0xEEEE - Writable)");
    return;
  }

  if (line.startsWith("u:") || line.startsWith("U:")) {
    String url = line.substring(2);
    url.trim();
    if (url.length() == 0) return;
    NdefPortal::ndefIsUrlMode = true;
    if (!url.startsWith("http://") && !url.startsWith("https://") && !url.startsWith("tel:") && !url.startsWith("mailto:")) {
      snprintf(NdefPortal::ndefPendingPayload.data(), NdefPortal::ndefPendingPayload.size(),
               "https://%s", url.c_str());
    } else {
      snprintf(NdefPortal::ndefPendingPayload.data(), NdefPortal::ndefPendingPayload.size(),
               "%s", url.c_str());
    }
  } else if (line.startsWith("t:") || line.startsWith("T:")) {
    String txt = line.substring(2);
    txt.trim();
    if (txt.length() == 0) return;
    NdefPortal::ndefIsUrlMode = false;
    snprintf(NdefPortal::ndefPendingPayload.data(), NdefPortal::ndefPendingPayload.size(),
             "%s", txt.c_str());
  } else {
    if (line.startsWith("http://") || line.startsWith("https://") || line.startsWith("tel:") || line.startsWith("mailto:")) {
      NdefPortal::ndefIsUrlMode = true;
      snprintf(NdefPortal::ndefPendingPayload.data(), NdefPortal::ndefPendingPayload.size(),
               "%s", line.c_str());
    } else if (line.startsWith("www.")) {
      NdefPortal::ndefIsUrlMode = true;
      snprintf(NdefPortal::ndefPendingPayload.data(), NdefPortal::ndefPendingPayload.size(),
               "https://%s", line.c_str());
    } else {
      NdefPortal::ndefIsUrlMode = false;
      snprintf(NdefPortal::ndefPendingPayload.data(), NdefPortal::ndefPendingPayload.size(),
               "%s", line.c_str());
    }
  }

  NdefPortal::ndefWritePending = true;
  NdefPortal::currentPortalState = NdefPortal::STATE_PENDING;
  snprintf(NdefPortal::ndefStatusMessage.data(), NdefPortal::ndefStatusMessage.size(),
           "QUEUED via Serial - Hold MIFARE DESFire card to the reader now!");

  Serial.printf("\n[SERIAL] Queued NDEF %s (%u bytes, %s): \"%s\"\n",
                NdefPortal::ndefIsUrlMode ? "URI" : "TEXT",
                (unsigned int)strlen(NdefPortal::ndefPendingPayload.data()),
                NdefPortal::ndefReadOnly ? "Read-Only" : "Writable",
                NdefPortal::ndefPendingPayload.data());
}

// ============================================================================
// Arduino Setup & Main Loop
// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println(PROGRAM_VERSION);
  Serial.printf("This sketch is running on platform %s\n", PROCESSOR_NAME);

  pinMode(NFC_IRQ, INPUT_PULLUP);

  if (initDisplay()) {
    Serial.println("Display is initialized.");
  } else {
    Serial.println("ERROR: Display initialization failed");
  }

  setOrientation(DISPLAY_ORIENTATION_BOTTOM);
  setBrightness(120);
  setTextColor(COLOR_WHITE, COLOR_BLACK);

  if (!initNfc()) {
    Serial.println("ERROR: NFC Reader initialization failed. System halting.");
    while (1)
      ;
  }

  Serial.printf("DESFire_AC Library v%s (Major: %u, Minor: %u, Build: %u)\n",
                desfire.getVersionString(),
                desfire.getVersionMajor(),
                desfire.getVersionMinor(),
                desfire.getVersionBuild());

  if (desfire.runCmacSelfTest()) {
    Serial.println("[CRYPTO] NIST AES-CMAC Self-Test PASSED! (K1/K2 & Padding verified)");
  } else {
    Serial.println("[CRYPTO] ERROR: NIST AES-CMAC Self-Test FAILED!");
  }

  // Start the Captive Access Point ("DESFire-NDEF-Writer")
  NdefPortal::begin("DESFire-NDEF-Writer");

  showNdefLandscapeStartScreen();
  showNdefReaderIdleScreen();

  printSerialHelp();
}

void loop() {
  // 1. Service Captive Portal DNS, HTTP server & Serial Monitor commands continuously
  NdefPortal::update();
  processSerialNdefCommands();
  static uint32_t lastNfcPollMs = 0;
  static bool cardPresent = false;
  static bool showingResultScreen = false;
  static bool showingQueuedScreen = false;
  static uint32_t resultDisplayUntilMs = 0;
  // 2. React immediately when a write job is queued or cancelled via Web UI or Serial
  if (NdefPortal::isWritePending()) {
    if (!showingQueuedScreen) {
      showingQueuedScreen = true;
      showingResultScreen = false;
      showNdefWriterQueuedScreen(NdefPortal::ndefPendingPayload.data(),
                                 NdefPortal::ndefIsUrlMode);
    }
  } else if (showingQueuedScreen) {
    showingQueuedScreen = false;
    showNdefReaderIdleScreen();
  }
  // 3. Non-blocking NFC polling every 150 ms
  if (millis() - lastNfcPollMs >= 150) {
    lastNfcPollMs = millis();
    if (nfc.inListPassiveTarget()) {
      if (showingResultScreen) {
        resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
      }
      if (!cardPresent) {
        cardPresent = true;
        if (NdefPortal::handlePendingNdefWrite(desfire)) {
          Serial.println("[NDEF] Write job finished. Back to listening mode.");
          showingQueuedScreen = false;
          NdefReadResult writtenNdef = readIsoType4NdefTag(nfc);
          if (writtenNdef.ok) {
            showNdefReaderResultScreen(writtenNdef);
            showingResultScreen = true;
            resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
          } else if (NdefPortal::currentPortalState == NdefPortal::STATE_ERROR) {
            showNdefReaderErrorScreen(NdefPortal::ndefStatusMessage.data());
            showingResultScreen = true;
            resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
          }
        } else {
          NdefReadResult ndef = readIsoType4NdefTag(nfc);
          if (ndef.ok) {
            if (ndef.kind == NDEF_KIND_URI) {
              Serial.printf("[NDEF URI ] %s\n", ndef.payload.data());
            } else if (ndef.kind == NDEF_KIND_TEXT) {
              Serial.printf("[NDEF TEXT] (%s) %s\n",
                            ndef.langCode.data(), ndef.payload.data());
            }
            showNdefReaderResultScreen(ndef);
            showingResultScreen = true;
            resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
          } else {
            Serial.println("[NDEF] Card detected, but no valid NDEF record found.");
            showNdefReaderErrorScreen("No valid NDEF record found");
            showingResultScreen = true;
            resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
          }
        }
      }
    } else if (cardPresent) {
      cardPresent = false;
      Serial.println("[NFC] Card removed.");
      resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
    }
  }
  // 4. Return to Idle Screen once hold duration has elapsed after card removal
  if (showingResultScreen && !cardPresent && (int32_t)(millis() - resultDisplayUntilMs) >= 0) {
    showingResultScreen = false;
    showNdefReaderIdleScreen();
  }
}