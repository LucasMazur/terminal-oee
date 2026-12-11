
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

// Pinos do display GC9A01
#define TFT_CS   21
#define TFT_DC   27
#define TFT_RST  4

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

void setup() {
    Serial.begin(115200);

    SPI.begin(18, -1, 23, TFT_CS);

    tft.begin();
    tft.fillScreen(GC9A01A_BLACK);

    tft.setTextSize(2);
    tft.setTextColor(GC9A01A_CYAN);

    int16_t x, y;
    uint16_t w, h;

    tft.getTextBounds(
        "HELLO WORLD",
        0, 0,
        &x, &y, &w, &h
    );

    tft.setCursor((240 - w) / 2, (240 - h) / 2);
    tft.println("HELLO WORLD");

    Serial.println("Display GC9A01 iniciado!");
}

void loop() {
}
