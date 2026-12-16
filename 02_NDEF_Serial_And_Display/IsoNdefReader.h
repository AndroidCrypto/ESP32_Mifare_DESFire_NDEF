#pragma once
#include <Arduino.h>
#include <array>
#include <Adafruit_PN532.h>

enum NdefRecordKind : uint8_t {
    NDEF_KIND_NONE    = 0,
    NDEF_KIND_URI     = 1,
    NDEF_KIND_TEXT    = 2,
    NDEF_KIND_UNKNOWN = 3
};

struct NdefReadResult {
    bool ok = false;
    NdefRecordKind kind = NDEF_KIND_NONE;
    std::array<char, 8> langCode{};   // For Text records (e.g. "de", "en")
    std::array<char, 512> payload{}; // Decoded URL or UTF-8 Text
};

// ============================================================================
// Helper: Exchange a single ISO 7816-4 APDU via PN532 inDataExchange
// ============================================================================
static bool isoApduExchange(Adafruit_PN532& nfc, const byte* apdu, size_t apduLen,
                            byte* outData, size_t maxOut, size_t& outLen) {
    outLen = 0;
    std::array<byte, 96> rxBuf{};
    uint8_t rxLen = (uint8_t)rxBuf.size();

    if (!nfc.inDataExchange(const_cast<uint8_t*>(apdu), (uint8_t)apduLen, rxBuf.data(), &rxLen)) {
        return false;
    }
    if (rxLen < 2) return false;

    byte sw1 = *(rxBuf.data() + rxLen - 2);
    byte sw2 = *(rxBuf.data() + rxLen - 1);
    if (sw1 != 0x90 || sw2 != 0x00) {
        return false;
    }

    size_t payloadBytes = rxLen - 2;
    if (payloadBytes > maxOut) payloadBytes = maxOut;
    if (payloadBytes > 0 && outData != nullptr) {
        memcpy(outData, rxBuf.data(), payloadBytes);
    }
    outLen = payloadBytes;
    return true;
}

// ============================================================================
// Pure ISO 7816-4 NFC Forum Type 4 Tag Reader (No DESFire commands used!)
// ============================================================================
NdefReadResult readIsoType4NdefTag(Adafruit_PN532& nfc) {
    NdefReadResult res;

    size_t rxLen = 0;

    // 1. SELECT NDEF Application by ISO DF Name (D2 76 00 00 85 01 01)
    const std::array<byte, 13> cmdSelectApp = {{
        0x00, 0xA4, 0x04, 0x00, 0x07,
        0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01,
        0x00
    }};
    if (!isoApduExchange(nfc, cmdSelectApp.data(), cmdSelectApp.size(), nullptr, 0, rxLen)) {
        return res;
    }

    // 2. SELECT Capability Container (CC) File (0xE103)
    const std::array<byte, 7> cmdSelectCc = {{ 0x00, 0xA4, 0x00, 0x0C, 0x02, 0xE1, 0x03 }};
    if (!isoApduExchange(nfc, cmdSelectCc.data(), cmdSelectCc.size(), nullptr, 0, rxLen)) {
        return res;
    }

    // 3. READ BINARY 15 bytes from CC File (0x0000 .. 0x000E)
    const std::array<byte, 5> cmdReadCc = {{ 0x00, 0xB0, 0x00, 0x00, 0x0F }};
    std::array<byte, 16> ccBuf{};
    if (!isoApduExchange(nfc, cmdReadCc.data(), cmdReadCc.size(), ccBuf.data(), ccBuf.size(), rxLen) || rxLen < 15) {
        return res;
    }

    // Extract NDEF File ID from CC bytes 9 & 10 (usually 0xE1 0x04)
    byte ndefFidHi = *(ccBuf.data() + 9);
    byte ndefFidLo = *(ccBuf.data() + 10);

    // 4. SELECT NDEF Data File (e.g. 0xE104)
    const std::array<byte, 7> cmdSelectNdef = {{ 0x00, 0xA4, 0x00, 0x0C, 0x02, ndefFidHi, ndefFidLo }};
    if (!isoApduExchange(nfc, cmdSelectNdef.data(), cmdSelectNdef.size(), nullptr, 0, rxLen)) {
        return res;
    }

    // 5. READ BINARY 2-byte NLEN header (Offset 0x0000, Length 0x02)
    const std::array<byte, 5> cmdReadNlen = {{ 0x00, 0xB0, 0x00, 0x00, 0x02 }};
    std::array<byte, 4> nlenBuf{};
    if (!isoApduExchange(nfc, cmdReadNlen.data(), cmdReadNlen.size(), nlenBuf.data(), nlenBuf.size(), rxLen) || rxLen < 2) {
        return res;
    }

    uint16_t nlen = ((uint16_t)(*(nlenBuf.data() + 0)) << 8) | (uint16_t)(*(nlenBuf.data() + 1));
    if (nlen == 0 || nlen > 1024) {
        return res;
    }

    // 6. READ BINARY full NDEF message in 48-byte chunks (safe for PN532 buffer)
    byte* rawNdef = new byte[nlen];
    uint16_t offset = 2;
    uint16_t bytesRead = 0;

    while (bytesRead < nlen) {
        uint8_t chunk = (nlen - bytesRead > 48) ? 48 : (uint8_t)(nlen - bytesRead);
        std::array<byte, 5> cmdReadChunk = {{
            0x00, 0xB0,
            (byte)((offset >> 8) & 0xFF),
            (byte)(offset & 0xFF),
            chunk
        }};
        if (!isoApduExchange(nfc, cmdReadChunk.data(), cmdReadChunk.size(),
                             rawNdef + bytesRead, chunk, rxLen) || rxLen != chunk) {
            delete[] rawNdef;
            return res;
        }
        offset += chunk;
        bytesRead += chunk;
    }

    // 7. Decode Well-Known NDEF Record ('U' = URI, 'T' = Text)
    byte header = *(rawNdef + 0);
    bool isShortRecord = (header & 0x10) != 0;
    byte typeLen = *(rawNdef + 1);
    size_t idx = 2;

    uint32_t payloadLen = 0;
    if (isShortRecord) {
        payloadLen = *(rawNdef + idx++);
    } else {
        payloadLen = ((uint32_t)(*(rawNdef + idx)) << 24) |
                     ((uint32_t)(*(rawNdef + idx + 1)) << 16) |
                     ((uint32_t)(*(rawNdef + idx + 2)) << 8) |
                     ((uint32_t)(*(rawNdef + idx + 3)));
        idx += 4;
    }

    byte recType = (typeLen == 1) ? *(rawNdef + idx) : 0x00;
    idx += typeLen;

    if (recType == 0x55 && payloadLen >= 1) { // URI Record ('U')
        res.kind = NDEF_KIND_URI;
        byte prefixCode = *(rawNdef + idx++);
        const char* prefixStr = "";
        switch (prefixCode) {
            case 0x01: prefixStr = "http://www."; break;
            case 0x02: prefixStr = "https://www."; break;
            case 0x03: prefixStr = "http://"; break;
            case 0x04: prefixStr = "https://"; break;
            case 0x05: prefixStr = "tel:"; break;
            case 0x06: prefixStr = "mailto:"; break;
            default:   prefixStr = ""; break;
        }
        snprintf(res.payload.data(), res.payload.size(), "%s", prefixStr);
        size_t curLen = strlen(res.payload.data());
        size_t bodyLen = payloadLen - 1;
        if (curLen + 1 < res.payload.size()) {
            size_t copyLen = (bodyLen < (res.payload.size() - curLen - 1)) ? bodyLen : (res.payload.size() - curLen - 1);
            memcpy(res.payload.data() + curLen, rawNdef + idx, copyLen);
            *(res.payload.data() + curLen + copyLen) = '\0';
        }
        res.ok = true;
    } else if (recType == 0x54 && payloadLen >= 1) { // Text Record ('T')
        res.kind = NDEF_KIND_TEXT;
        byte statusByte = *(rawNdef + idx++);
        size_t langLen = statusByte & 0x3F;
        if (payloadLen > (1 + langLen)) {
            size_t langCopy = (langLen < res.langCode.size() - 1) ? langLen : (res.langCode.size() - 1);
            memcpy(res.langCode.data(), rawNdef + idx, langCopy);
            *(res.langCode.data() + langCopy) = '\0';
            idx += langLen;

            size_t textLen = payloadLen - 1 - langLen;
            size_t copyLen = (textLen < res.payload.size() - 1) ? textLen : (res.payload.size() - 1);
            memcpy(res.payload.data(), rawNdef + idx, copyLen);
            *(res.payload.data() + copyLen) = '\0';
            res.ok = true;
        }
    } else {
        res.kind = NDEF_KIND_UNKNOWN;
    }

    delete[] rawNdef;
    return res;
}
