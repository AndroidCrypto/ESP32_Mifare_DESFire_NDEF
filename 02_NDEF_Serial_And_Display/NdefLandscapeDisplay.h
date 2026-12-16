#pragma once
#include <Arduino.h>
#include <array>
#include <LovyanGFX.hpp>
#include "DESFire_AC.h"
#include "IsoNdefReader.h"

extern LGFX tft;

// Top Landscape Header Sprite (320 x 70 px at Y = 0..69)
static LGFX_Sprite ndefLandHeaderSprite(&tft);
static bool ndefLandHeaderReady = false;

// Bottom Landscape Content Sprite (320 x 98 px at Y = 72..169)
static LGFX_Sprite ndefLandBodySprite(&tft);
static bool ndefLandBodyReady = false;

constexpr uint8_t  NdefLandscapeDisplayOrientation = 3; // Landscape orientation (1 or 3)

constexpr uint16_t LAND_WIDTH        = 320;
constexpr uint16_t LAND_HEADER_H     = 70;
constexpr uint16_t LAND_BODY_Y       = 72;
constexpr uint16_t LAND_BODY_H       = 98;

constexpr uint32_t NDEF_RESULT_DISPLAY_MS = 5000; // Hold result/error on screen for 5 seconds after card removal

// ============================================================================
// Helper: Draw Text with Automatic Word & URL Wrapping inside Sprite
// ============================================================================
inline void drawWrappedSpriteText(LGFX_Sprite& spr, const char* text,
                                  int16_t startX, int16_t startY,
                                  uint8_t charsPerLine, int16_t lineStepY,
                                  uint8_t maxLines) {
    if (text == nullptr || charsPerLine == 0 || maxLines == 0) return;

    size_t totalLen = strlen(text);
    size_t pos = 0;
    uint8_t lineIdx = 0;

    std::array<char, 64> lineBuf{};
    if (charsPerLine >= lineBuf.size()) {
        charsPerLine = (uint8_t)(lineBuf.size() - 1);
    }

    while (pos < totalLen && lineIdx < maxLines) {
        // Skip leading spaces on wrapped lines
        while (pos < totalLen && *(text + pos) == ' ') {
            pos++;
        }
        if (pos >= totalLen) break;

        size_t remaining = totalLen - pos;
        size_t take = (remaining > charsPerLine) ? charsPerLine : remaining;

        // If line does not end at string end, try breaking cleanly at last space
        if (pos + take < totalLen && *(text + pos + take) != ' ') {
            size_t lastSpace = 0;
            bool foundSpace = false;
            for (size_t i = 0; i < take; i++) {
                if (*(text + pos + i) == ' ') {
                    lastSpace = i;
                    foundSpace = true;
                }
            }
            if (foundSpace && lastSpace > 0) {
                take = lastSpace;
            }
        }

        memcpy(lineBuf.data(), text + pos, take);
        *(lineBuf.data() + take) = '\0';

        spr.drawString(lineBuf.data(), startX, (int16_t)(startY + (lineIdx * lineStepY)));

        pos += take;
        lineIdx++;
    }
}

// ============================================================================
// 1. Render Compact Landscape Header Sprite (320 x 70 px)
// ============================================================================
inline void showNdefLandscapeStartScreen() {
    tft.setRotation(NdefLandscapeDisplayOrientation); // Landscape orientation (320 x 170 px)
    tft.fillScreen(TFT_BLACK);

    if (!ndefLandHeaderReady) {
        ndefLandHeaderSprite.setColorDepth(16);
        ndefLandHeaderSprite.createSprite(LAND_WIDTH, LAND_HEADER_H);
        ndefLandHeaderReady = true;
    }

    uint16_t bgGrey = tft.color565(48, 50, 54);
    ndefLandHeaderSprite.fillSprite(bgGrey);
    ndefLandHeaderSprite.drawRect(1, 1, LAND_WIDTH - 2, LAND_HEADER_H - 2, TFT_LIGHTGREY);

    ndefLandHeaderSprite.setFont(&fonts::Font0);
    ndefLandHeaderSprite.setTextSize(2);
    ndefLandHeaderSprite.setTextDatum(TC_DATUM);

    // Line 1 (Y=8): Library Title
    ndefLandHeaderSprite.setTextColor(TFT_YELLOW, bgGrey);
    ndefLandHeaderSprite.drawString("DESFire_AC", LAND_WIDTH / 2, 8);

    // Line 2 (Y=27): Subtitle
    ndefLandHeaderSprite.setTextColor(TFT_WHITE, bgGrey);
    ndefLandHeaderSprite.drawString("NFC Library", LAND_WIDTH / 2, 27);

    // Line 3 (Y=46): Dynamic Version String
    std::array<char, 28> verLine{};
    snprintf(verLine.data(), verLine.size(), "Version %s", DESFire_AC::getVersionString());
    ndefLandHeaderSprite.setTextColor(TFT_CYAN, bgGrey);
    ndefLandHeaderSprite.drawString(verLine.data(), LAND_WIDTH / 2, 46);

    ndefLandHeaderSprite.pushSprite(0, 0);
}

// ============================================================================
// 2. Render Idle Prompt in Lower Landscape Sprite (320 x 98 px at Y = 72)
// ============================================================================
inline void showNdefReaderIdleScreen() {
    if (!ndefLandBodyReady) {
        ndefLandBodySprite.setColorDepth(16);
        ndefLandBodySprite.createSprite(LAND_WIDTH, LAND_BODY_H);
        ndefLandBodyReady = true;
    }

    uint16_t bgDark = tft.color565(24, 26, 30);
    ndefLandBodySprite.fillSprite(bgDark);
    ndefLandBodySprite.drawRect(1, 1, LAND_WIDTH - 2, LAND_BODY_H - 2, TFT_DARKGREY);

    ndefLandBodySprite.setFont(&fonts::Font0);
    ndefLandBodySprite.setTextSize(2);
    ndefLandBodySprite.setTextDatum(TC_DATUM);

    ndefLandBodySprite.setTextColor(TFT_ORANGE, bgDark);
    ndefLandBodySprite.drawString("READY - LISTENING", LAND_WIDTH / 2, 10);

    ndefLandBodySprite.setTextColor(TFT_LIGHTGREY, bgDark);
    ndefLandBodySprite.drawString("Hold an NDEF-enabled", LAND_WIDTH / 2, 40);
    ndefLandBodySprite.drawString("card to the reader", LAND_WIDTH / 2, 62);

    ndefLandBodySprite.pushSprite(0, LAND_BODY_Y);
}

// ============================================================================
// 3. Render NDEF Payload with Automatic Line Wrapping in Lower Sprite
// ============================================================================
inline void showNdefReaderResultScreen(const NdefReadResult& ndef) {
    if (!ndefLandBodyReady) {
        ndefLandBodySprite.setColorDepth(16);
        ndefLandBodySprite.createSprite(LAND_WIDTH, LAND_BODY_H);
        ndefLandBodyReady = true;
    }

    uint16_t bgDark = tft.color565(24, 26, 30);
    ndefLandBodySprite.fillSprite(bgDark);
    ndefLandBodySprite.drawRect(1, 1, LAND_WIDTH - 2, LAND_BODY_H - 2, TFT_DARKGREEN);

    ndefLandBodySprite.setFont(&fonts::Font0);
    ndefLandBodySprite.setTextDatum(TL_DATUM);

    // Header badge inside body sprite (Y=7)
    ndefLandBodySprite.setTextSize(2);
    std::array<char, 32> kindHeader{};
    if (ndef.kind == NDEF_KIND_URI) {
        ndefLandBodySprite.setTextColor(TFT_CYAN, bgDark);
        snprintf(kindHeader.data(), kindHeader.size(), "NDEF URI:");
    } else if (ndef.kind == NDEF_KIND_TEXT) {
        ndefLandBodySprite.setTextColor(TFT_GREEN, bgDark);
        snprintf(kindHeader.data(), kindHeader.size(), "NDEF TEXT (%s):", ndef.langCode.data());
    } else {
        ndefLandBodySprite.setTextColor(TFT_YELLOW, bgDark);
        snprintf(kindHeader.data(), kindHeader.size(), "NDEF RECORD:");
    }
    ndefLandBodySprite.drawString(kindHeader.data(), 10, 7);

    // Auto-scale font size based on payload length for optimal readability
    const char* text = ndef.payload.data();
    size_t len = strlen(text);
    ndefLandBodySprite.setTextColor(TFT_WHITE, bgDark);

    if (len <= 96) {
        // TextSize 2: 25 chars/line x 4 lines = up to 100 chars
        ndefLandBodySprite.setTextSize(2);
        drawWrappedSpriteText(ndefLandBodySprite, text, 10, 28, 25, 17, 4);
    } else {
        // TextSize 1: 50 chars/line x 6 lines = up to 300 chars
        ndefLandBodySprite.setTextSize(1);
        drawWrappedSpriteText(ndefLandBodySprite, text, 10, 28, 50, 11, 6);
    }

    ndefLandBodySprite.pushSprite(0, LAND_BODY_Y);
}

// ============================================================================
// 4. Render Non-NDEF / Error Notice in Lower Sprite
// ============================================================================
inline void showNdefReaderErrorScreen(const char* errorMsg) {
    if (!ndefLandBodyReady) {
        ndefLandBodySprite.setColorDepth(16);
        ndefLandBodySprite.createSprite(LAND_WIDTH, LAND_BODY_H);
        ndefLandBodyReady = true;
    }

    uint16_t bgDark = tft.color565(24, 26, 30);
    ndefLandBodySprite.fillSprite(bgDark);
    ndefLandBodySprite.drawRect(1, 1, LAND_WIDTH - 2, LAND_BODY_H - 2, TFT_RED);

    ndefLandBodySprite.setFont(&fonts::Font0);
    ndefLandBodySprite.setTextSize(2);
    ndefLandBodySprite.setTextDatum(TC_DATUM);

    ndefLandBodySprite.setTextColor(TFT_RED, bgDark);
    ndefLandBodySprite.drawString("READ NOTICE", LAND_WIDTH / 2, 12);

    ndefLandBodySprite.setTextColor(TFT_WHITE, bgDark);
    drawWrappedSpriteText(ndefLandBodySprite, errorMsg, 10, 40, 25, 18, 3);

    ndefLandBodySprite.pushSprite(0, LAND_BODY_Y);
}

// ============================================================================
// 5. Render Queued Write Prompt in Lower Sprite (320 x 98 px at Y = 72)
// ============================================================================
inline void showNdefWriterQueuedScreen(const char* payloadText, bool isUrl) {
    if (!ndefLandBodyReady) {
        ndefLandBodySprite.setColorDepth(16);
        ndefLandBodySprite.createSprite(LAND_WIDTH, LAND_BODY_H);
        ndefLandBodyReady = true;
    }

    uint16_t bgDark = tft.color565(34, 28, 12);
    ndefLandBodySprite.fillSprite(bgDark);
    ndefLandBodySprite.drawRect(1, 1, LAND_WIDTH - 2, LAND_BODY_H - 2, TFT_YELLOW);

    ndefLandBodySprite.setFont(&fonts::Font0);
    ndefLandBodySprite.setTextSize(2);
    ndefLandBodySprite.setTextDatum(TC_DATUM);

    ndefLandBodySprite.setTextColor(TFT_YELLOW, bgDark);
    ndefLandBodySprite.drawString(isUrl ? "WRITE URI QUEUED" : "WRITE TEXT QUEUED",
                                  LAND_WIDTH / 2, 10);

    ndefLandBodySprite.setTextColor(TFT_WHITE, bgDark);
    ndefLandBodySprite.drawString("Hold card to write!", LAND_WIDTH / 2, 34);

    // Show short preview of queued payload in smaller font below
    if (payloadText != nullptr && *payloadText != '\0') {
        ndefLandBodySprite.setTextDatum(TL_DATUM);
        ndefLandBodySprite.setTextSize(1);
        ndefLandBodySprite.setTextColor(TFT_CYAN, bgDark);
        drawWrappedSpriteText(ndefLandBodySprite, payloadText, 10, 62, 50, 11, 2);
    }

    ndefLandBodySprite.pushSprite(0, LAND_BODY_Y);
}
