/*
  ============================================================================
  DESFire_AC Library - NDEF Example 02: Serial Monitor + ST7789 TFT Display
  ============================================================================
  Description:
    NFC Forum Type 4 Tag (NDEF) Reader & Writer for MIFARE DESFire EV1 / EV2 /
    EV3 smartcards controlled via the Serial Monitor (115200 baud) with live
    visual status and payload rendering on the 1.9" ST7789 (170x320) TFT
    display using LovyanGFX (no Wi-Fi / Captive Portal).

  Serial Commands:
    - Enter any URL (e.g. "https://example.com" or "u:example.com") to queue
      an NDEF URI record.
    - Enter any text (e.g. "Hello DESFire!" or "t:Hello DESFire!") to queue
      an NDEF UTF-8 Text record (language "en").
    - "ro:1" / "ro:0" : Toggle Read-Only lock for smartphones (default: ro:1).
    - "c"             : Cancel a pending write job and return to Idle screen.

  Required Project Headers:
    - Lov_Esp32_CYD_ST7789_170_320.h / Lov_Esp32_S3_ST7789_170_320.h
    - Ada_PN532.h, DESFire_AC.h, IsoNdefReader.h, NdefLandscapeDisplay.h
  ============================================================================
*/

#include <Arduino.h>
#include <array>

// ============================================================================
// Program & Version Metadata
// ============================================================================
const char* PROGRAM_VERSION = "DESFire_AC v1.0.1 | NDEF 02: Serial Monitor + TFT Display";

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
#include "NdefLandscapeDisplay.h"

bool COMM_DEBUG_PRINT = false;  // Set to true for raw ISO 7816-4 APDU hex dumps
DESFire_AC desfire(&nfc, COMM_DEBUG_PRINT);

// ============================================================================
// NDEF Writer Queue State
// ============================================================================
constexpr uint32_t MIN_FREE_MEMORY_BYTES = 200;
constexpr uint16_t NDEF_FIXED_FILE_SIZE = 300;

static bool ndefWritePending = false;
static bool ndefIsUrlMode = true;
static bool ndefReadOnly = true;
static std::array<char, 512> ndefPendingPayload{};
static std::array<char, 128> ndefLastError{};

// ============================================================================
// PICC Authentication & NDEF Stream Helpers
// ============================================================================
DF_StatusCode authenticatePiccRoot(DESFire_AC& df) {
  df.resetSession();
  DF_StatusCode st = df.plainSelectApplication(0x000000);
  if (st != DF_STATUS_OK) return st;

  st = df.authenticateEV2First(0x00, DESFire_AC::DEFAULT_AES_KEY);
  if (st == DF_STATUS_OK) return DF_STATUS_OK;

  df.resetSession();
  df.plainSelectApplication(0x000000);
  st = df.authenticateAES(0x00, DESFire_AC::DEFAULT_AES_KEY);
  if (st == DF_STATUS_OK) return DF_STATUS_OK;

  df.resetSession();
  df.plainSelectApplication(0x000000);
  return df.authenticateIsoDes(0x00, DESFire_AC::DEFAULT_DES_KEY);
}

size_t buildNdefFileStream(bool isUrl, const char* text, byte* outBuf, size_t maxOutLen) {
  if (text == nullptr || outBuf == nullptr || maxOutLen < 16) return 0;

  if (isUrl) {
    byte prefixCode = 0x00;
    size_t skipChars = 0;
    if (strncmp(text, "http://www.", 11) == 0) {
      prefixCode = 0x01;
      skipChars = 11;
    } else if (strncmp(text, "https://www.", 12) == 0) {
      prefixCode = 0x02;
      skipChars = 12;
    } else if (strncmp(text, "http://", 7) == 0) {
      prefixCode = 0x03;
      skipChars = 7;
    } else if (strncmp(text, "https://", 8) == 0) {
      prefixCode = 0x04;
      skipChars = 8;
    } else if (strncmp(text, "tel:", 4) == 0) {
      prefixCode = 0x05;
      skipChars = 4;
    } else if (strncmp(text, "mailto:", 7) == 0) {
      prefixCode = 0x06;
      skipChars = 7;
    }

    const char* uriBody = text + skipChars;
    size_t bodyLen = strlen(uriBody);
    size_t payloadLen = 1 + bodyLen;
    if (payloadLen > 255 || (6 + payloadLen) > maxOutLen) return 0;

    size_t recordLen = 4 + payloadLen;
    *(outBuf + 0) = (byte)((recordLen >> 8) & 0xFF);
    *(outBuf + 1) = (byte)(recordLen & 0xFF);
    *(outBuf + 2) = 0xD1;
    *(outBuf + 3) = 0x01;
    *(outBuf + 4) = (byte)payloadLen;
    *(outBuf + 5) = 0x55;
    *(outBuf + 6) = prefixCode;
    memcpy(outBuf + 7, uriBody, bodyLen);
    return 2 + recordLen;
  } else {
    const char* lang = "en";
    size_t langLen = 2;
    size_t textLen = strlen(text);
    size_t payloadLen = 1 + langLen + textLen;
    if (payloadLen > 255 || (6 + payloadLen) > maxOutLen) return 0;

    size_t recordLen = 4 + payloadLen;
    *(outBuf + 0) = (byte)((recordLen >> 8) & 0xFF);
    *(outBuf + 1) = (byte)(recordLen & 0xFF);
    *(outBuf + 2) = 0xD1;
    *(outBuf + 3) = 0x01;
    *(outBuf + 4) = (byte)payloadLen;
    *(outBuf + 5) = 0x54;
    *(outBuf + 6) = (byte)(langLen & 0x3F);
    memcpy(outBuf + 7, lang, langLen);
    memcpy(outBuf + 9, text, textLen);
    return 2 + recordLen;
  }
}

bool executePendingNdefWrite(DESFire_AC& df, bool& writeOkOut) {
  writeOkOut = false;
  if (!ndefWritePending) return false;

  df.resetSession();
  const uint32_t NDEF_APP_ID = 0xEEEE10;
  const uint16_t ISO_APP_ID = 0xE110;
  const uint16_t ISO_CC_FID = 0xE103;
  const uint16_t ISO_NDEF_FID = 0xE104;
  const std::array<byte, 7> ndefDfName = { { 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01 } };

  df.plainSelectApplication(0x000000);
  uint32_t freeMem = 0;
  if (df.plainGetFreeMemory(&freeMem) == DF_STATUS_OK && freeMem < MIN_FREE_MEMORY_BYTES) {
    Serial.printf("[WARN] Free memory (%lu B) < %lu B -> formatting PICC...\n",
                  (unsigned long)freeMem, (unsigned long)MIN_FREE_MEMORY_BYTES);
    DF_StatusCode fmtSt = authenticatePiccRoot(df);
    if (fmtSt == DF_STATUS_OK) fmtSt = df.formatPICC();
    if (fmtSt != DF_STATUS_OK) {
      snprintf(ndefLastError.data(), ndefLastError.size(), "Format failed: %s", df.getStatusMessage(fmtSt));
      Serial.printf("[FAIL] %s\n", ndefLastError.data());
      return true;
    }
  }

  std::array<byte, 512> ndefStream{};
  size_t streamLen = buildNdefFileStream(ndefIsUrlMode, ndefPendingPayload.data(),
                                         ndefStream.data(), ndefStream.size());
  if (streamLen == 0) {
    snprintf(ndefLastError.data(), ndefLastError.size(), "Payload too long (max ~248 chars)");
    Serial.printf("[FAIL] %s\n", ndefLastError.data());
    ndefWritePending = false;
    return true;
  }

  uint16_t targetFileSize = (streamLen > NDEF_FIXED_FILE_SIZE)
                              ? (uint16_t)(streamLen + 32)
                              : NDEF_FIXED_FILE_SIZE;

  bool canOverwriteInPlace = false;
  if (df.plainSelectApplication(NDEF_APP_ID) == DF_STATUS_OK) {
    if (df.plainGetFileSettings(0x02) == DF_STATUS_OK && df.fileSettings.fileSize >= streamLen) {
      canOverwriteInPlace = true;
      targetFileSize = (uint16_t)df.fileSettings.fileSize;
    }
  }

  DF_StatusCode st = DF_STATUS_OK;
  if (!canOverwriteInPlace) {
    Serial.printf("[NDEF] Creating new %uB Type 4 NDEF container...\n", targetFileSize);
    st = authenticatePiccRoot(df);
    if (st == DF_STATUS_OK) {
      if (df.plainDeleteApplication(NDEF_APP_ID) != DF_STATUS_OK) {
        st = authenticatePiccRoot(df);
      }
    }
    if (st == DF_STATUS_OK) {
      st = df.createApplicationIso(NDEF_APP_ID, 0x0F, 2, DF_KEY_AES,
                                   ISO_APP_ID, ndefDfName.data(), ndefDfName.size(), false);
    }
    if (st == DF_STATUS_OK) st = df.plainSelectApplication(NDEF_APP_ID);
    if (st == DF_STATUS_OK) st = df.createStdDataFileIso(0x01, DF_COMM_PLAIN, 0xE000, 15, ISO_CC_FID, false);
    if (st == DF_STATUS_OK) {
      uint16_t fileAr = ndefReadOnly ? 0xE000 : 0xEEEE;
      st = df.createStdDataFileIso(0x02, DF_COMM_PLAIN, fileAr, targetFileSize, ISO_NDEF_FID, false);
    }
  } else {
    Serial.printf("[NDEF] Overwriting existing %uB NDEF container in-place...\n", targetFileSize);
  }

  if (st == DF_STATUS_OK) {
    df.resetSession();
    st = df.authenticateEV2First(0x00, DESFire_AC::DEFAULT_AES_KEY);
    if (st != DF_STATUS_OK) {
      df.resetSession();
      st = df.authenticateAES(0x00, DESFire_AC::DEFAULT_AES_KEY);
    }
  }
  if (st == DF_STATUS_OK) {
    std::array<byte, 15> ccData = { { 0x00, 0x0F, 0x20, 0x00, 0x3B, 0x00, 0x34, 0x04, 0x06,
                                      (byte)((ISO_NDEF_FID >> 8) & 0xFF), (byte)(ISO_NDEF_FID & 0xFF),
                                      (byte)((targetFileSize >> 8) & 0xFF), (byte)(targetFileSize & 0xFF),
                                      0x00, (byte)(ndefReadOnly ? 0xFF : 0x00) } };
    st = df.writeData(0x01, 0, ccData.size(), ccData.data());
  }
  if (st == DF_STATUS_OK) {
    st = df.writeData(0x02, 0, streamLen, ndefStream.data());
  }
  if (st != DF_STATUS_OK) {
    snprintf(ndefLastError.data(), ndefLastError.size(), "Write failed: %s", df.getStatusMessage(st));
    Serial.printf("[FAIL] %s\n", ndefLastError.data());
    return true;
  }
  Serial.println("[OK]   NDEF record written successfully!");
  ndefWritePending = false;
  writeOkOut = true;
  return true;
}

void printSerialHelp() {
  Serial.println("\n+------------------------------------------------------------------------------+");
  delay(10);
  Serial.println("| NDEF SERIAL MONITOR COMMANDS (MAX 248 CHARS PER RECORD)                      |");
  delay(10);
  Serial.println("+------------------------------------------------------------------------------+");
  delay(10);
  Serial.println("| [url] or u:[url]   -> Queue NDEF URI record  (e.g. https://example.com)      |");
  delay(10);
  Serial.println("| [text] or t:[text] -> Queue NDEF Text record (e.g. Hello DESFire!, max 248)  |");
  delay(10);
  Serial.println("| ro:1 / ro:0        -> Set Read-Only lock ON (1) or OFF (0) (default: ON)     |");
  delay(10);
  Serial.println("| c                  -> Cancel pending write & return to listen mode           |");
  delay(10);
  Serial.println("| ?                  -> Show this help                                         |");
  delay(10);
  Serial.println("+------------------------------------------------------------------------------+");
  delay(10);
}

void processSerialInput() {
  if (Serial.available() <= 0) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  if (line == "?") {
    printSerialHelp();
    return;
  }
  if (line.equalsIgnoreCase("c")) {
    ndefWritePending = false;
    *(ndefPendingPayload.data() + 0) = '\0';
    Serial.println("[CANCEL] Pending NDEF write cleared. Listening for NDEF tags...");
    return;
  }
  if (line.equalsIgnoreCase("ro:1")) {
    ndefReadOnly = true;
    Serial.println("[CONFIG] Smartphone Read-Only lock: ENABLED (0xE000)");
    return;
  }
  if (line.equalsIgnoreCase("ro:0")) {
    ndefReadOnly = false;
    Serial.println("[CONFIG] Smartphone Read-Only lock: DISABLED (0xEEEE - Writable)");
    return;
  }
  if (line.startsWith("u:") || line.startsWith("U:")) {
    String url = line.substring(2);
    url.trim();
    if (url.length() == 0) return;
    ndefIsUrlMode = true;
    if (!url.startsWith("http://") && !url.startsWith("https://") && !url.startsWith("tel:") && !url.startsWith("mailto:")) {
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "https://%s", url.c_str());
    } else {
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", url.c_str());
    }
  } else if (line.startsWith("t:") || line.startsWith("T:")) {
    String txt = line.substring(2);
    txt.trim();
    if (txt.length() == 0) return;
    ndefIsUrlMode = false;
    snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", txt.c_str());
  } else {
    // Auto-detect URL vs. Plain Text
    if (line.startsWith("http://") || line.startsWith("https://") || line.startsWith("tel:") || line.startsWith("mailto:")) {
      ndefIsUrlMode = true;
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", line.c_str());
    } else if (line.startsWith("www.")) {
      ndefIsUrlMode = true;
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "https://%s", line.c_str());
    } else {
      ndefIsUrlMode = false;
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", line.c_str());
    }
  }
  ndefWritePending = true;
  Serial.printf("\n[QUEUED] NDEF %s (%s): % s \n ",
                ndefIsUrlMode
                  ? "URI"
                  : "TEXT",
                ndefReadOnly ? "Read-Only" : "Writable",
                ndefPendingPayload.data());
  Serial.println(">> Hold a MIFARE DESFire card to the reader now to write!");
}

// ============================================================================
// Arduino Setup & Main Loop
// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(500);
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
  showNdefLandscapeStartScreen();
  showNdefReaderIdleScreen();
  printSerialHelp();
  Serial.println("\n[READY] Listening for NDEF cards (or type URL/Text in Serial Monitor)...");
}
void loop() {
  processSerialInput();
  static uint32_t lastNfcPollMs = 0;
  static bool cardPresent = false;
  static bool showingResultScreen = false;
  static bool showingQueuedScreen = false;
  static uint32_t resultDisplayUntilMs = 0;
  // Update TFT prompt immediately when a write job is queued or cancelled via Serial Monitor
  if (ndefWritePending) {
    if (!showingQueuedScreen) {
      showingQueuedScreen = true;
      showingResultScreen = false;
      showNdefWriterQueuedScreen(ndefPendingPayload.data(), ndefIsUrlMode);
    }
  } else if (showingQueuedScreen) {
    showingQueuedScreen = false;
    showNdefReaderIdleScreen();
  }
  // Non-blocking NFC polling every 150 ms
  if (millis() - lastNfcPollMs >= 150) {
    lastNfcPollMs = millis();
    if (nfc.inListPassiveTarget()) {
      if (showingResultScreen) {
        resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
      }
      if (!cardPresent) {
        cardPresent = true;
        bool writeOk = false;
        if (executePendingNdefWrite(desfire, writeOk)) {
          showingQueuedScreen = false;
          if (writeOk) {
            NdefReadResult writtenNdef = readIsoType4NdefTag(nfc);
            if (writtenNdef.ok) {
              Serial.printf("[VERIFY] %s: %s\n",
                            (writtenNdef.kind == NDEF_KIND_URI) ? "NDEF URI" : "NDEF TEXT",
                            writtenNdef.payload.data());
              showNdefReaderResultScreen(writtenNdef);
            }
          } else {
            showNdefReaderErrorScreen(ndefLastError.data());
          }
          showingResultScreen = true;
          resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
        } else {
          NdefReadResult ndef = readIsoType4NdefTag(nfc);
          if (ndef.ok) {
            if (ndef.kind == NDEF_KIND_URI) {
              Serial.printf("[NDEF URI ] %s\n", ndef.payload.data());
            } else if (ndef.kind == NDEF_KIND_TEXT) {
              Serial.printf("[NDEF TEXT] (%s) %s\n", ndef.langCode.data(), ndef.payload.data());
            }
            showNdefReaderResultScreen(ndef);
          } else {
            Serial.println("[NDEF] Card detected, but no valid NDEF record found.");
            showNdefReaderErrorScreen("No valid NDEF record found");
          }
          showingResultScreen = true;
          resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
        }
      }
    } else if (cardPresent) {
      cardPresent = false;
      Serial.println("[NFC] Card removed.");
      resultDisplayUntilMs = millis() + NDEF_RESULT_DISPLAY_MS;
    }
  }
  // Return to Idle Screen once hold duration has elapsed after card removal
  if (showingResultScreen && !cardPresent && (int32_t)(millis() - resultDisplayUntilMs) >= 0) {
    showingResultScreen = false;
    showNdefReaderIdleScreen();
  }
}
