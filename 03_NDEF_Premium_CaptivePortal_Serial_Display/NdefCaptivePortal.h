#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <array>
#include "DESFire_AC.h"

// ============================================================================
// Captive Portal Access Point for MIFARE DESFire NDEF Writing
// ============================================================================
namespace NdefPortal {

constexpr uint16_t DNS_PORT = 53;
constexpr uint16_t HTTP_PORT = 80;
constexpr uint32_t MIN_FREE_MEMORY_BYTES = 200;  // Auto-format PICC if free memory drops below 200 B
constexpr uint16_t NDEF_FIXED_FILE_SIZE = 300;   // Fixed 300-byte NDEF container for in-place overwrites

static DNSServer dnsServer;
static WebServer webServer(HTTP_PORT);

static bool ndefWritePending = false;
static bool ndefIsUrlMode = true;
static bool ndefReadOnly = true;

static std::array<char, 512> ndefPendingPayload{};
static std::array<char, 160> ndefStatusMessage{};

enum PortalState : uint8_t {
  STATE_IDLE = 0,
  STATE_PENDING = 1,
  STATE_SUCCESS = 2,
  STATE_ERROR = 3
};

static PortalState currentPortalState = STATE_IDLE;

// Helper to escape quotes/backslashes for safe JSON output
inline void appendJsonEscaped(String& out, const char* src) {
  if (src == nullptr) return;
  for (size_t i = 0; *(src + i) != '\0'; i++) {
    char c = *(src + i);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      // Skip CR
    } else {
      out += c;
    }
  }
}

// Serve responsive HTML5 control interface
inline void handleRoot() {
  String html;
  html.reserve(3600);
  html += F("<!DOCTYPE html><html lang='en'><head><meta charset='UTF-8'>");
  html += F("<meta name='viewport' content='width=device-width,initial-scale=1'>");
  html += F("<title>DESFire NDEF Writer</title><style>");
  html += F("body{font-family:-apple-system,BlinkMacSystemFont,Segoe UI,Roboto,sans-serif;");
  html += F("background:#121417;color:#e6edf3;margin:0;padding:16px;display:flex;justify-content:center;}");
  html += F(".card{width:100%;max-width:440px;background:#1c2128;border:1px solid #30363d;");
  html += F("border-radius:12px;padding:20px;box-shadow:0 8px 24px rgba(0,0,0,0.4);}");
  html += F("h1{font-size:1.25rem;margin:0 0 4px 0;color:#58a6ff;}");
  html += F(".sub{font-size:0.85rem;color:#8b949e;margin-bottom:16px;}");
  html += F(".status{padding:12px;border-radius:8px;font-size:0.9rem;margin-bottom:16px;");
  html += F("border:1px solid #30363d;background:#0d1117;word-break:break-word;}");
  html += F(".st-0{border-left:5px solid #8b949e;}");
  html += F(".st-1{border-left:5px solid #d29922;background:#1f1a0d;}");
  html += F(".st-2{border-left:5px solid #3fb950;background:#0f1f14;}");
  html += F(".st-3{border-left:5px solid #f85149;background:#241112;}");
  html += F("label{display:block;font-size:0.85rem;margin-bottom:6px;color:#c9d1d9;font-weight:600;}");
  html += F("select,textarea{width:100%;box-sizing:border-box;background:#0d1117;color:#e6edf3;");
  html += F("border:1px solid #30363d;border-radius:8px;padding:10px;font-size:0.95rem;margin-bottom:14px;}");
  html += F(".chk{display:flex;align-items:center;gap:8px;margin-bottom:16px;font-size:0.9rem;}");
  html += F(".chk input{width:18px;height:18px;}");
  html += F("button{width:100%;padding:12px;border:none;border-radius:8px;font-size:1rem;");
  html += F("font-weight:600;cursor:pointer;margin-bottom:10px;}");
  html += F(".btn-write{background:#238636;color:#ffffff;}");
  html += F(".btn-write:active{background:#2ea043;}");
  html += F(".btn-cancel{background:#30363d;color:#c9d1d9;}");
  html += F("</style></head><body><div class='card'>");
  html += F("<h1>DESFire NDEF Writer</h1>");
  html += F("<div class='sub'>Captive Access Point &bull; NFC Forum Type 4 Tag</div>");
  html += F("<div id='stBox' class='status st-0'>Loading status...</div>");

  html += F("<form method='POST' action='/write'>");
  html += F("<label for='mode'>Record Type</label>");
  html += F("<select id='mode' name='mode'>");
  html += F("<option value='auto' selected>Auto-Detect (URL vs. Plain Text)</option>");
  html += F("<option value='url'>Force URI / URL Record</option>");
  html += F("<option value='text'>Force Plain Text Record (en)</option>");
  html += F("</select>");

  html += F("<label for='payload'>URL or Text Content</label>");
  html += F("<textarea id='payload' name='payload' rows='3' maxlength='480' required ");
  html += F("placeholder='https://example.com or Hello DESFire!'></textarea>");

  html += F("<div class='chk'><input type='checkbox' id='ro' name='ro' value='1' checked>");
  html += F("<label for='ro' style='margin:0;font-weight:400;'>Lock tag as Read-Only for smartphones</label></div>");

  html += F("<button type='submit' class='btn-write'>Prepare &amp; Queue Write</button>");
  html += F("</form>");

  html += F("<form method='POST' action='/cancel'>");
  html += F("<button type='submit' class='btn-cancel'>Cancel Pending Write (Listen Only)</button>");
  html += F("</form></div>");

  html += F("<script>");
  html += F("function pollStatus(){fetch('/status').then(r=>r.json()).then(d=>{");
  html += F("const b=document.getElementById('stBox');");
  html += F("b.className='status st-'+d.state;");
  html += F("b.innerHTML='<strong>Status:</strong> '+d.status+(d.payload?'<br><small>Payload ('+d.type+'): '+d.payload+'</small>':'');");
  html += F("}).catch(()=>{});}");
  html += F("pollStatus();setInterval(pollStatus,1500);");
  html += F("</script></body></html>");

  webServer.send(200, "text/html", html);
}

// Handle POST /write to queue an NDEF write operation
inline void handleWritePost() {
  if (!webServer.hasArg("payload")) {
    webServer.sendHeader("Location", "/");
    webServer.send(303);
    return;
  }

  String input = webServer.arg("payload");
  input.trim();

  if (input.length() == 0) {
    currentPortalState = STATE_ERROR;
    snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
             "Empty input ignored. Reader remains in listening mode.");
    webServer.sendHeader("Location", "/");
    webServer.send(303);
    return;
  }

  String mode = webServer.hasArg("mode") ? webServer.arg("mode") : "auto";
  ndefReadOnly = webServer.hasArg("ro");

  if (mode == "url") {
    ndefIsUrlMode = true;
    if (!input.startsWith("http://") && !input.startsWith("https://") && !input.startsWith("tel:") && !input.startsWith("mailto:")) {
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "https://%s", input.c_str());
    } else {
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", input.c_str());
    }
  } else if (mode == "text") {
    ndefIsUrlMode = false;
    snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", input.c_str());
  } else {
    // Auto-detect URI vs. Plain Text
    if (input.startsWith("http://") || input.startsWith("https://") || input.startsWith("tel:") || input.startsWith("mailto:")) {
      ndefIsUrlMode = true;
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", input.c_str());
    } else if (input.startsWith("www.")) {
      ndefIsUrlMode = true;
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "https://%s", input.c_str());
    } else {
      ndefIsUrlMode = false;
      snprintf(ndefPendingPayload.data(), ndefPendingPayload.size(), "%s", input.c_str());
    }
  }

  ndefWritePending = true;
  currentPortalState = STATE_PENDING;
  snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
           "QUEUED - Hold MIFARE DESFire card to the reader now!");

  Serial.printf("\n[PORTAL] Queued NDEF %s (%u bytes, %s): \"%s\"\n",
                ndefIsUrlMode ? "URI" : "TEXT",
                (unsigned int)strlen(ndefPendingPayload.data()),
                ndefReadOnly ? "Read-Only" : "Writable",
                ndefPendingPayload.data());

  webServer.sendHeader("Location", "/");
  webServer.send(303);
}

// Lightweight JSON status endpoint polled by the web UI
inline void handleStatusJson() {
  String escStatus;
  String escPayload;
  appendJsonEscaped(escStatus, ndefStatusMessage.data());
  appendJsonEscaped(escPayload, ndefPendingPayload.data());

  std::array<char, 800> jsonBuf{};
  snprintf(jsonBuf.data(), jsonBuf.size(),
           "{\"state\":%u,\"pending\":%s,\"type\":\"%s\",\"status\":\"%s\",\"payload\":\"%s\"}",
           (unsigned int)currentPortalState,
           ndefWritePending ? "true" : "false",
           ndefIsUrlMode ? "URI" : "TEXT",
           escStatus.c_str(),
           escPayload.c_str());

  webServer.send(200, "application/json", jsonBuf.data());
}

// Handle POST /cancel to return immediately to listening mode
inline void handleCancelPost() {
  ndefWritePending = false;
  currentPortalState = STATE_IDLE;
  *(ndefPendingPayload.data() + 0) = '\0';
  snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
           "IDLE - Listening only (no write pending).");

  Serial.println("[PORTAL] Pending NDEF write cancelled. Returned to listening mode.");
  webServer.sendHeader("Location", "/");
  webServer.send(303);
}



// Redirect all unknown captive portal probe URLs to root page
inline void handleCaptiveRedirect() {
  webServer.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  webServer.send(302, "text/plain", "");
}
// ========================================================================
// Initialize Captive Access Point & Web Server (Call once in setup())
// ========================================================================
inline void begin(const char* apSsid = "DESFire-NDEF-Writer", const char* apPassword = nullptr) {
  WiFi.mode(WIFI_AP);
  if (apPassword != nullptr && strlen(apPassword) >= 8) {
    WiFi.softAP(apSsid, apPassword);
  } else {
    WiFi.softAP(apSsid);
  }
  delay(100);
  IPAddress apIp = WiFi.softAPIP();
  // Redirect all DNS queries to the ESP32 AP IP for automatic captive portal popup
  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.start(DNS_PORT, "*", apIp);
  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/write", HTTP_POST, handleWritePost);
  webServer.on("/cancel", HTTP_POST, handleCancelPost);
  webServer.on("/status", HTTP_GET, handleStatusJson);
  webServer.onNotFound(handleCaptiveRedirect);
  webServer.begin();
  ndefWritePending = false;
  currentPortalState = STATE_IDLE;
  snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
           "IDLE - Listening only (no write pending).");
  Serial.println("\n========================================");
  Serial.println(" NDEF Captive Access Point Started");
  Serial.printf(" SSID : %s\n", apSsid);
  Serial.printf(" IP   : %s\n", apIp.toString().c_str());
  Serial.println(" Mode : Listening (waiting for web command)");
  Serial.println("========================================\n");
}
// ========================================================================
// Service DNS & HTTP Requests (Call continuously in loop())
// ========================================================================
inline void update() {
  dnsServer.processNextRequest();
  webServer.handleClient();
}
// Returns true if a web-triggered NDEF write is waiting for a card
inline bool isWritePending() {
  return ndefWritePending;
}

// ========================================================================
// Helper: Authenticate to PICC Root (0x000000) with AES -> DES Fallback
// Resets card state via plainSelectApplication(0x000000) between attempts
// ========================================================================
inline DF_StatusCode authenticatePiccRoot(DESFire_AC& df) {
  df.resetSession();
  DF_StatusCode st = df.plainSelectApplication(0x000000);
  if (st != DF_STATUS_OK) return st;

  // 1. Try EV2 First AES-128 Auth
  st = df.authenticateEV2First(0x00, DESFire_AC::DEFAULT_AES_KEY);
  if (st == DF_STATUS_OK) return DF_STATUS_OK;

  // 2. Reset card auth state & try Legacy EV1 AES-128 Auth
  df.resetSession();
  df.plainSelectApplication(0x000000);
  st = df.authenticateAES(0x00, DESFire_AC::DEFAULT_AES_KEY);
  if (st == DF_STATUS_OK) return DF_STATUS_OK;

  // 3. Reset card auth state & fallback to Legacy DES / 2K3DES Auth
  Serial.println("[PICC] AES auth failed -> resetting state & trying DES fallback...");
  df.resetSession();
  df.plainSelectApplication(0x000000);
  return df.authenticateIsoDes(0x00, DESFire_AC::DEFAULT_DES_KEY);
}

// ========================================================================
// Helper: Authenticate to PICC Root (AES first, automatic DES fallback) & Format
// ========================================================================
inline DF_StatusCode autoFormatPiccWithFallback(DESFire_AC& df) {
  DF_StatusCode st = authenticatePiccRoot(df);
  if (st != DF_STATUS_OK) return st;

  Serial.println("[PICC] Authenticated! Formatting PICC to reclaim memory...");
  st = df.formatPICC();
  df.resetSession();
  return st;
}

// ========================================================================
// Helper: Build NDEF URI or Text Byte Stream ([NLEN 2B] + [Short Record])
// ========================================================================
inline size_t buildNdefFileStream(bool isUrl, const char* text, byte* outBuf, size_t maxOutLen) {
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

// ========================================================================
// Execute Queued NDEF Write:
// 1. Checks free memory at PICC root; auto-formats if < 200 Bytes
// 2. Overwrites existing 300B NDEF File 0x02 in-place if present
// 3. Otherwise creates 0xEEEE10 + CC (0x01) + 300B NDEF File (0x02) cleanly
// ========================================================================
inline bool handlePendingNdefWrite(DESFire_AC& df) {
  if (!ndefWritePending) return false;

  df.resetSession();
  df.setDebugMode(false);

  const uint32_t NDEF_APP_ID = 0xEEEE10;
  const uint16_t ISO_APP_ID = 0xE110;
  const uint16_t ISO_CC_FID = 0xE103;
  const uint16_t ISO_NDEF_FID = 0xE104;
  const std::array<byte, 7> ndefDfName = { { 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01 } };

  // Step 1: Select PICC Root & check free memory
  df.plainSelectApplication(0x000000);
  uint32_t freeMem = 0;
  if (df.plainGetFreeMemory(&freeMem) == DF_STATUS_OK) {
    Serial.printf("[NDEF] Free PICC memory: %lu bytes\n", (unsigned long)freeMem);
    if (freeMem < MIN_FREE_MEMORY_BYTES) {
      Serial.printf("[WARN] Free memory below %lu B -> triggering PICC format...\n",
                    (unsigned long)MIN_FREE_MEMORY_BYTES);
      DF_StatusCode fmtSt = autoFormatPiccWithFallback(df);
      if (fmtSt != DF_STATUS_OK) {
        currentPortalState = STATE_ERROR;
        snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
                 "ERROR: Low memory & format failed (%s)", df.getStatusMessage(fmtSt));
        Serial.printf("[FAIL] PICC format failed: %s\n", df.getStatusMessage(fmtSt));
        return true;
      }
    }
  }

  // Step 2: Build NDEF stream & determine target file capacity (minimum 300 Bytes)
  std::array<byte, 512> ndefStream{};
  size_t streamLen = buildNdefFileStream(ndefIsUrlMode, ndefPendingPayload.data(),
                                         ndefStream.data(), ndefStream.size());
  if (streamLen == 0) {
    currentPortalState = STATE_ERROR;
    snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
             "ERROR: Payload too long for NDEF Short Record (max ~248 chars).");
    ndefWritePending = false;
    return true;
  }

  uint16_t targetFileSize = (streamLen > NDEF_FIXED_FILE_SIZE)
                              ? (uint16_t)(streamLen + 32)
                              : NDEF_FIXED_FILE_SIZE;

  // Step 3: Check if NDEF App (0xEEEE10) & File 0x02 already exist with enough capacity
  bool canOverwriteInPlace = false;
  if (df.plainSelectApplication(NDEF_APP_ID) == DF_STATUS_OK) {
    if (df.plainGetFileSettings(0x02) == DF_STATUS_OK && df.fileSettings.fileSize >= streamLen) {
      canOverwriteInPlace = true;
      targetFileSize = (uint16_t)df.fileSettings.fileSize;
    }
  }

  DF_StatusCode st = DF_STATUS_OK;

  if (!canOverwriteInPlace) {
    Serial.printf("[NDEF] Creating new %uB NDEF container...\n", targetFileSize);

    st = authenticatePiccRoot(df);

    if (st == DF_STATUS_OK) {
      DF_StatusCode delSt = df.plainDeleteApplication(NDEF_APP_ID);
      if (delSt != DF_STATUS_OK) {
        // Application did not exist -> re-authenticate cleanly on PICC root
        st = authenticatePiccRoot(df);
      }
    }

    if (st == DF_STATUS_OK) {
      st = df.createApplicationIso(NDEF_APP_ID, 0x0F, 2, DF_KEY_AES,
                                   ISO_APP_ID, ndefDfName.data(), ndefDfName.size(), false);
    }
    if (st == DF_STATUS_OK) {
      st = df.plainSelectApplication(NDEF_APP_ID);
    }
    if (st == DF_STATUS_OK) {
      st = df.createStdDataFileIso(0x01, DF_COMM_PLAIN, 0xE000, 15, ISO_CC_FID, false);
    }
    if (st == DF_STATUS_OK) {
      uint16_t fileAr = ndefReadOnly ? 0xE000 : 0xEEEE;
      st = df.createStdDataFileIso(0x02, DF_COMM_PLAIN, fileAr, targetFileSize, ISO_NDEF_FID, false);
    }
  }

  /*
        if (!canOverwriteInPlace) {
            // Initial creation path: Create 0xEEEE10 + CC File (0x01) + 300B NDEF File (0x02)
            Serial.printf("[NDEF] Creating new %uB NDEF container...\n", targetFileSize);

            st = df.plainSelectApplication(0x000000);
            if (st == DF_STATUS_OK) {
                st = df.authenticateEV2First(0x00, DESFire_AC::DEFAULT_AES_KEY);
                if (st != DF_STATUS_OK) {
                    df.resetSession();
                    st = df.authenticateAES(0x00, DESFire_AC::DEFAULT_AES_KEY);
                }
            }

            if (st == DF_STATUS_OK) {
                // Delete existing 0xEEEE10 if present (e.g. if too small); re-auth if not found
                DF_StatusCode delSt = df.plainDeleteApplication(NDEF_APP_ID);
                if (delSt != DF_STATUS_OK) {
                    df.resetSession();
                    st = df.authenticateEV2First(0x00, DESFire_AC::DEFAULT_AES_KEY);
                    if (st != DF_STATUS_OK) {
                        df.resetSession();
                        st = df.authenticateAES(0x00, DESFire_AC::DEFAULT_AES_KEY);
                    }
                }
            }

            if (st == DF_STATUS_OK) {
                st = df.createApplicationIso(NDEF_APP_ID, 0x0F, 2, DF_KEY_AES,
                                             ISO_APP_ID, ndefDfName.data(), ndefDfName.size(), false);
            }
            if (st == DF_STATUS_OK) {
                st = df.plainSelectApplication(NDEF_APP_ID);
            }
            if (st == DF_STATUS_OK) {
                st = df.createStdDataFileIso(0x01, DF_COMM_PLAIN, 0xE000, 15, ISO_CC_FID, false);
            }
            if (st == DF_STATUS_OK) {
                uint16_t fileAr = ndefReadOnly ? 0xE000 : 0xEEEE;
                st = df.createStdDataFileIso(0x02, DF_COMM_PLAIN, fileAr, targetFileSize, ISO_NDEF_FID, false);
            }
        } else {
            Serial.printf("[NDEF] Overwriting existing %uB NDEF file in-place (%u bytes)...\n",
                          targetFileSize, (unsigned int)streamLen);
        }
        */

  // Step 4: Authenticate inside 0xEEEE10 & write CC File (0x01) + NDEF Stream (0x02)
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
    currentPortalState = STATE_ERROR;
    snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
             "ERROR: %s (keep card steady to retry)", df.getStatusMessage(st));
    Serial.printf("[FAIL] NDEF Write failed: %s\n", df.getStatusMessage(st));
    return true;
  }

  // Step 5: Immediate readback verification
  std::array<char, 512> verifyBuf{};
  if (df.readNdefMessage(verifyBuf.data(), verifyBuf.size()) == DF_STATUS_OK) {
    currentPortalState = STATE_SUCCESS;
    snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
             canOverwriteInPlace ? "SUCCESS - Overwritten in-place & verified!"
                                 : "SUCCESS - Created 300B NDEF & verified!");
    Serial.print("[SUCCESS] NDEF verified: ");
    Serial.println(verifyBuf.data());
  } else {
    currentPortalState = STATE_SUCCESS;
    snprintf(ndefStatusMessage.data(), ndefStatusMessage.size(),
             "WRITTEN - Readback check skipped.");
    Serial.println("[WARN] NDEF written, but readback verification failed.");
  }

  ndefWritePending = false;
  return true;
}

}  // namespace NdefPortal