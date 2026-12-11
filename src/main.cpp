#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

// =====================================================
// TERMINAL OEE - Firmware v0.2.0
// Hardware: ESP32 DevKit (esp32dev) + GC9A01 240x240
// =====================================================

// Display GC9A01
constexpr uint8_t TFT_CS   = 21;
constexpr uint8_t TFT_DC   = 27;
constexpr uint8_t TFT_RST  = 4;
constexpr uint8_t TFT_SCK  = 18;
constexpr uint8_t TFT_MOSI = 23;

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

// Sensores capacitivos TTP223
constexpr uint8_t TOUCH_CIMA      = 32;
constexpr uint8_t TOUCH_BAIXO     = 33;
constexpr uint8_t TOUCH_CONFIRMAR = 25;

// TTP223 em configuracao padrao: HIGH enquanto tocado.
// Se o modulo estiver configurado como ativo em LOW,
// altere esta constante para LOW.
constexpr uint8_t TOUCH_ACTIVE_LEVEL = HIGH;
constexpr unsigned long DEBOUNCE_MS = 40;

struct TouchButton {
    uint8_t pin;
    const char* label;
    bool stablePressed;
    bool lastRawPressed;
    unsigned long lastChangeMs;
};

TouchButton buttons[] = {
    {TOUCH_CIMA, "CIMA", false, false, 0},
    {TOUCH_BAIXO, "BAIXO", false, false, 0},
    {TOUCH_CONFIRMAR, "CONFIRMAR", false, false, 0}
};

constexpr uint8_t BUTTON_COUNT = sizeof(buttons) / sizeof(buttons[0]);

// Cores auxiliares RGB565.
constexpr uint16_t COLOR_BACKGROUND = GC9A01A_BLACK;
constexpr uint16_t COLOR_CYAN = GC9A01A_CYAN;
constexpr uint16_t COLOR_WHITE = GC9A01A_WHITE;
constexpr uint16_t COLOR_YELLOW = GC9A01A_YELLOW;
constexpr uint16_t COLOR_GREEN = GC9A01A_GREEN;
constexpr uint16_t COLOR_GREY = 0x8410;

// -----------------------------------------------------
// Interface
// -----------------------------------------------------

void drawCenteredText(const char* text, int16_t y,
                      uint8_t textSize, uint16_t color) {
    int16_t x1, y1;
    uint16_t width, height;

    tft.setTextSize(textSize);
    tft.setTextColor(color);
    tft.getTextBounds(text, 0, 0, &x1, &y1, &width, &height);

    const int16_t x = (240 - static_cast<int16_t>(width)) / 2;
    tft.setCursor(x, y);
    tft.print(text);
}

void drawInterface(const char* lastTouch = nullptr) {
    tft.fillScreen(COLOR_BACKGROUND);

    drawCenteredText("TERMINAL OEE", 25, 2, COLOR_CYAN);
    tft.drawFastHLine(35, 55, 170, COLOR_GREY);

    drawCenteredText("TESTE DOS SENSORES", 78, 1, COLOR_WHITE);
    drawCenteredText("TOQUE EM UM BOTAO", 105, 1, COLOR_YELLOW);

    if (lastTouch != nullptr) {
        tft.drawRoundRect(25, 145, 190, 55, 8, COLOR_GREEN);
        drawCenteredText(lastTouch, 165, 2, COLOR_GREEN);
    } else {
        drawCenteredText("AGUARDANDO...", 165, 1, COLOR_GREY);
    }

    drawCenteredText("ESP32 - GC9A01", 218, 1, COLOR_GREY);
}

// -----------------------------------------------------
// Leitura dos sensores com debounce
// -----------------------------------------------------

void processTouchButtons() {
    const unsigned long now = millis();

    for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
        const bool rawPressed =
            (digitalRead(buttons[i].pin) == TOUCH_ACTIVE_LEVEL);

        if (rawPressed != buttons[i].lastRawPressed) {
            buttons[i].lastRawPressed = rawPressed;
            buttons[i].lastChangeMs = now;
        }

        if ((now - buttons[i].lastChangeMs) >= DEBOUNCE_MS &&
            rawPressed != buttons[i].stablePressed) {

            buttons[i].stablePressed = rawPressed;

            // Registrar somente a borda de pressionamento.
            if (buttons[i].stablePressed) {
                Serial.print("TOUCH DETECTADO: ");
                Serial.println(buttons[i].label);

                drawInterface(buttons[i].label);
            }
        }
    }
}

// -----------------------------------------------------
// Inicializacao
// -----------------------------------------------------

void setup() {
    Serial.begin(115200);
    delay(100);

    SPI.begin(TFT_SCK, -1, TFT_MOSI, TFT_CS);

    tft.begin();
    tft.setRotation(0);
    tft.setTextWrap(false);

    for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
        pinMode(buttons[i].pin, INPUT);

        const bool initialPressed =
            (digitalRead(buttons[i].pin) == TOUCH_ACTIVE_LEVEL);

        buttons[i].stablePressed = initialPressed;
        buttons[i].lastRawPressed = initialPressed;
        buttons[i].lastChangeMs = millis();
    }

    drawInterface();

    Serial.println();
    Serial.println("================================");
    Serial.println(" TERMINAL OEE - TESTE TOUCH");
    Serial.println("================================");
    Serial.println("Display GC9A01 iniciado.");
    Serial.println("Touch 1: GPIO 32 - CIMA");
    Serial.println("Touch 2: GPIO 33 - BAIXO");
    Serial.println("Touch 3: GPIO 25 - CONFIRMAR");
    Serial.println("Nivel ativo: HIGH");
    Serial.println("Aguardando comandos...");
}

void loop() {
    processTouchButtons();
}
