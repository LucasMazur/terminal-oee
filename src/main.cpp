#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

// =====================================================
// TERMINAL OEE - Firmware v0.3.0
// ESP32 DevKit + display GC9A01 240x240 + 3x TTP223
// Interface demonstrativa: ainda sem comunicacao com OEE.
// =====================================================

// Display GC9A01
constexpr uint8_t TFT_CS = 21;
constexpr uint8_t TFT_DC = 27;
constexpr uint8_t TFT_RST = 4;
constexpr uint8_t TFT_SCK = 18;
constexpr uint8_t TFT_MOSI = 23;

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

// Sensores touch TTP223
constexpr uint8_t TOUCH_UP = 32;
constexpr uint8_t TOUCH_DOWN = 33;
constexpr uint8_t TOUCH_CONFIRM = 25;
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
    {TOUCH_UP, "CIMA", false, false, 0},
    {TOUCH_DOWN, "BAIXO", false, false, 0},
    {TOUCH_CONFIRM, "CONFIRMAR", false, false, 0}
};
constexpr uint8_t BUTTON_COUNT = sizeof(buttons) / sizeof(buttons[0]);

// Paleta RGB565
constexpr uint16_t BG = GC9A01A_BLACK;
constexpr uint16_t CYAN = GC9A01A_CYAN;
constexpr uint16_t WHITE = GC9A01A_WHITE;
constexpr uint16_t YELLOW = GC9A01A_YELLOW;
constexpr uint16_t GREEN = GC9A01A_GREEN;
constexpr uint16_t GREY = 0x8410;
constexpr uint16_t DARK_GREY = 0x4208;

// Telas
enum class Screen : uint8_t {
    HOME,
    MENU,
    OP_SELECT,
    JUSTIFY,
    JUSTIFY_SENT,
    PRODUCTION,
    SETTINGS
};

Screen currentScreen = Screen::HOME;
uint8_t menuSelection = 0;
uint8_t opSelection = 0;
uint8_t reasonSelection = 0;
bool productionActive = false;

const char* const menuItems[] = {
    "INICIAR PRODUCAO",
    "JUSTIFICAR PARADA",
    "CONSULTAR PRODUCAO",
    "CONFIGURACOES"
};
constexpr uint8_t MENU_COUNT = sizeof(menuItems) / sizeof(menuItems[0]);

const char* const opItems[] = {
    "OP-2026-001",
    "VOLTAR"
};
constexpr uint8_t OP_COUNT = sizeof(opItems) / sizeof(opItems[0]);

const char* const reasons[] = {
    "FALTA DE MATERIAL",
    "AJUSTE DE MAQUINA",
    "MANUTENCAO",
    "AGUARDANDO OPERADOR",
    "VOLTAR"
};
constexpr uint8_t REASON_COUNT = sizeof(reasons) / sizeof(reasons[0]);

const char* lastReason = "NAO INFORMADO";

// -----------------------------------------------------
// Desenho
// -----------------------------------------------------

void centeredText(const char* text, int16_t y, uint8_t size, uint16_t color) {
    int16_t x1, y1;
    uint16_t w, h;
    tft.setTextSize(size);
    tft.setTextColor(color);
    tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((240 - static_cast<int16_t>(w)) / 2, y);
    tft.print(text);
}

void drawHeader(const char* title) {
    centeredText(title, 23, 2, CYAN);
    tft.drawFastHLine(35, 51, 170, DARK_GREY);
}

void drawFooter(const char* hint = "CIMA/BAIXO  OK") {
    tft.drawFastHLine(35, 205, 170, DARK_GREY);
    centeredText(hint, 216, 1, GREY);
}

void drawList(const char* const items[], uint8_t count, uint8_t selected,
              int16_t startY = 76) {
    // Ate quatro opcoes visiveis por vez; a selecao acompanha a lista.
    const uint8_t first = (selected > 2) ? selected - 2 : 0;
    for (uint8_t row = 0; row < 4 && (first + row) < count; row++) {
        const uint8_t index = first + row;
        const int16_t y = startY + row * 29;
        const bool active = (index == selected);

        if (active) {
            tft.fillRoundRect(22, y - 5, 196, 25, 6, 0x2104);
            tft.drawRoundRect(22, y - 5, 196, 25, 6, CYAN);
        }

        tft.setTextSize(1);
        tft.setTextColor(active ? YELLOW : WHITE);
        tft.setCursor(31, y + 2);
        tft.print(active ? "> " : "  ");
        tft.print(items[index]);
    }
}

void drawHome() {
    tft.fillScreen(BG);
    drawHeader("TERMINAL OEE");

    centeredText("MAQUINA", 69, 1, GREY);
    centeredText("INJETORA 01", 87, 2, WHITE);

    if (productionActive) {
        tft.fillRoundRect(42, 124, 156, 34, 8, 0x0320);
        centeredText("PRODUZINDO", 135, 2, GREEN);
        centeredText("OP-2026-001", 169, 1, WHITE);
    } else {
        tft.drawRoundRect(42, 124, 156, 34, 8, YELLOW);
        centeredText("AGUARDANDO OP", 135, 1, YELLOW);
        centeredText("CONFIRMAR: MENU", 169, 1, WHITE);
    }

    drawFooter("CONFIRMAR: ABRIR MENU");
}

void drawMenu() {
    tft.fillScreen(BG);
    drawHeader("MENU PRINCIPAL");
    drawList(menuItems, MENU_COUNT, menuSelection);
    drawFooter("CIMA/BAIXO  CONFIRMAR");
}

void drawOpSelect() {
    tft.fillScreen(BG);
    drawHeader("SELECIONAR OP");
    drawList(opItems, OP_COUNT, opSelection, 91);
    centeredText("DADOS SIMULADOS", 174, 1, GREY);
    drawFooter("CIMA/BAIXO  CONFIRMAR");
}

void drawJustify() {
    tft.fillScreen(BG);
    drawHeader("JUSTIFICAR PARADA");
    drawList(reasons, REASON_COUNT, reasonSelection, 69);
    drawFooter("SELECIONE O MOTIVO");
}

void drawJustifySent() {
    tft.fillScreen(BG);
    drawHeader("JUSTIFICATIVA");
    centeredText("REGISTRADA", 83, 2, GREEN);
    centeredText("(SIMULACAO)", 111, 1, YELLOW);
    centeredText(lastReason, 151, 1, WHITE);
    drawFooter("CONFIRMAR: CONTINUAR");
}

void drawProduction() {
    tft.fillScreen(BG);
    drawHeader("PRODUCAO");

    if (productionActive) {
        centeredText("STATUS", 69, 1, GREY);
        centeredText("PRODUZINDO", 88, 2, GREEN);
        centeredText("OP-2026-001", 126, 2, WHITE);
        centeredText("MAQUINA: INJETORA 01", 161, 1, GREY);
    } else {
        centeredText("NENHUMA OP", 91, 2, YELLOW);
        centeredText("PRODUCAO NAO INICIADA", 126, 1, WHITE);
    }

    drawFooter("CONFIRMAR: VOLTAR AO MENU");
}

void drawSettings() {
    tft.fillScreen(BG);
    drawHeader("CONFIGURACOES");
    centeredText("TERMINAL OEE", 83, 2, WHITE);
    centeredText("FIRMWARE v0.3.0", 116, 1, CYAN);
    centeredText("ESP32 + GC9A01", 143, 1, GREY);
    centeredText("MODO OFFLINE / DEMO", 170, 1, YELLOW);
    drawFooter("CONFIRMAR: VOLTAR");
}

void renderScreen() {
    switch (currentScreen) {
        case Screen::HOME:         drawHome(); break;
        case Screen::MENU:         drawMenu(); break;
        case Screen::OP_SELECT:    drawOpSelect(); break;
        case Screen::JUSTIFY:      drawJustify(); break;
        case Screen::JUSTIFY_SENT: drawJustifySent(); break;
        case Screen::PRODUCTION:  drawProduction(); break;
        case Screen::SETTINGS:    drawSettings(); break;
    }
}

// -----------------------------------------------------
// Navegacao
// -----------------------------------------------------

void moveSelection(int8_t direction, uint8_t& selection, uint8_t count) {
    if (direction < 0) {
        selection = (selection == 0) ? count - 1 : selection - 1;
    } else {
        selection = (selection + 1) % count;
    }
}

void handleUp() {
    switch (currentScreen) {
        case Screen::MENU:
            moveSelection(-1, menuSelection, MENU_COUNT);
            break;
        case Screen::OP_SELECT:
            moveSelection(-1, opSelection, OP_COUNT);
            break;
        case Screen::JUSTIFY:
            moveSelection(-1, reasonSelection, REASON_COUNT);
            break;
        default:
            return;
    }
    renderScreen();
}

void handleDown() {
    switch (currentScreen) {
        case Screen::MENU:
            moveSelection(1, menuSelection, MENU_COUNT);
            break;
        case Screen::OP_SELECT:
            moveSelection(1, opSelection, OP_COUNT);
            break;
        case Screen::JUSTIFY:
            moveSelection(1, reasonSelection, REASON_COUNT);
            break;
        default:
            return;
    }
    renderScreen();
}

void handleConfirm() {
    switch (currentScreen) {
        case Screen::HOME:
            currentScreen = Screen::MENU;
            break;

        case Screen::MENU:
            switch (menuSelection) {
                case 0:
                    opSelection = 0;
                    currentScreen = Screen::OP_SELECT;
                    break;
                case 1:
                    reasonSelection = 0;
                    currentScreen = Screen::JUSTIFY;
                    break;
                case 2:
                    currentScreen = Screen::PRODUCTION;
                    break;
                case 3:
                    currentScreen = Screen::SETTINGS;
                    break;
            }
            break;

        case Screen::OP_SELECT:
            if (opSelection == 0) {
                productionActive = true;
                currentScreen = Screen::HOME;
                Serial.println("OP-2026-001 iniciada (simulacao).");
            } else {
                currentScreen = Screen::MENU;
            }
            break;

        case Screen::JUSTIFY:
            if (reasonSelection == REASON_COUNT - 1) {
                currentScreen = Screen::MENU;
            } else {
                lastReason = reasons[reasonSelection];
                currentScreen = Screen::JUSTIFY_SENT;
                Serial.print("Justificativa simulada: ");
                Serial.println(lastReason);
            }
            break;

        case Screen::JUSTIFY_SENT:
            currentScreen = Screen::HOME;
            break;

        case Screen::PRODUCTION:
        case Screen::SETTINGS:
            currentScreen = Screen::MENU;
            break;
    }

    renderScreen();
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

            // Aciona uma vez no inicio do toque.
            if (buttons[i].stablePressed) {
                Serial.print("TOUCH: ");
                Serial.println(buttons[i].label);

                if (i == 0) handleUp();
                else if (i == 1) handleDown();
                else handleConfirm();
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

    Serial.println();
    Serial.println("================================");
    Serial.println(" TERMINAL OEE - INTERFACE v0.3.0");
    Serial.println("================================");
    Serial.println("Touch 1 GPIO 32: CIMA");
    Serial.println("Touch 2 GPIO 33: BAIXO");
    Serial.println("Touch 3 GPIO 25: CONFIRMAR");
    Serial.println("Interface em modo demonstracao.");
    renderScreen();
}

void loop() {
    processTouchButtons();
}
