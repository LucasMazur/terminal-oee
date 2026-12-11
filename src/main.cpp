#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#if __has_include("secrets.h")
  #include "secrets.h"
  #define TERMINAL_HAS_OTA_SECRET 1
#else
  #define TERMINAL_HAS_OTA_SECRET 0
#endif

// =====================================================
// TERMINAL OEE - Firmware v0.4.0
// ESP32 + GC9A01 240x240 + 4x TTP223
// Wi-Fi configuravel pela interface e OTA pela rede.
// =====================================================

// Display GC9A01
constexpr uint8_t TFT_CS = 21;
constexpr uint8_t TFT_DC = 27;
constexpr uint8_t TFT_RST = 4;
constexpr uint8_t TFT_SCK = 18;
constexpr uint8_t TFT_MOSI = 23;

// Sensores touch TTP223
constexpr uint8_t TOUCH_UP = 32;
constexpr uint8_t TOUCH_DOWN = 33;
constexpr uint8_t TOUCH_CONFIRM = 25;
constexpr uint8_t TOUCH_BACK = 26;
constexpr uint8_t TOUCH_ACTIVE_LEVEL = HIGH;
constexpr unsigned long DEBOUNCE_MS = 40;
constexpr unsigned long CONFIRM_LONG_PRESS_MS = 1600;

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
Preferences preferences;

struct TouchButton {
    uint8_t pin;
    const char* label;
    bool stablePressed;
    bool lastRawPressed;
    unsigned long lastChangeMs;
    unsigned long pressedAtMs;
    bool longPressHandled;
};

TouchButton buttons[] = {
    {TOUCH_UP, "CIMA", false, false, 0, 0, false},
    {TOUCH_DOWN, "BAIXO", false, false, 0, 0, false},
    {TOUCH_CONFIRM, "CONFIRMAR", false, false, 0, 0, false},
    {TOUCH_BACK, "VOLTAR", false, false, 0, 0, false}
};
constexpr uint8_t BUTTON_COUNT = sizeof(buttons) / sizeof(buttons[0]);

// Cores RGB565
constexpr uint16_t BG = GC9A01A_BLACK;
constexpr uint16_t CYAN = GC9A01A_CYAN;
constexpr uint16_t WHITE = GC9A01A_WHITE;
constexpr uint16_t YELLOW = GC9A01A_YELLOW;
constexpr uint16_t GREEN = GC9A01A_GREEN;
constexpr uint16_t RED = GC9A01A_RED;
constexpr uint16_t GREY = 0x8410;
constexpr uint16_t DARK_GREY = 0x4208;

enum class Screen : uint8_t {
    HOME, MENU, OP_SELECT, JUSTIFY, JUSTIFY_SENT, PRODUCTION,
    SETTINGS, WIFI_MENU, WIFI_SCANNING, WIFI_LIST, WIFI_PASSWORD,
    WIFI_CONNECTING, WIFI_RESULT
};

Screen currentScreen = Screen::HOME;
uint8_t menuSelection = 0;
uint8_t opSelection = 0;
uint8_t reasonSelection = 0;
uint8_t settingsSelection = 0;
uint8_t wifiMenuSelection = 0;
uint8_t networkSelection = 0;
uint8_t keyboardSelection = 0;

bool productionActive = false;
bool wifiConnected = false;
bool wifiScanFailed = false;
bool otaStarted = false;
bool otaInitializationChecked = false;
bool connectAttemptFinished = false;
bool connectAttemptSucceeded = false;
unsigned long connectStartedAt = 0;
unsigned long lastWifiPoll = 0;

String wifiSsid;
String wifiPassword;
String lastWifiMessage = "NAO CONECTADO";
String lastReason = "NAO INFORMADO";

constexpr uint8_t MAX_NETWORKS = 20;
String networkNames[MAX_NETWORKS];
int32_t networkRssi[MAX_NETWORKS];
uint8_t networkCount = 0;

const char* const menuItems[] = {
    "INICIAR PRODUCAO", "JUSTIFICAR PARADA",
    "CONSULTAR PRODUCAO", "CONFIGURACOES"
};
constexpr uint8_t MENU_COUNT = sizeof(menuItems) / sizeof(menuItems[0]);

const char* const opItems[] = {"OP-2026-001", "VOLTAR"};
constexpr uint8_t OP_COUNT = sizeof(opItems) / sizeof(opItems[0]);

const char* const reasons[] = {
    "FALTA DE MATERIAL", "AJUSTE DE MAQUINA", "MANUTENCAO",
    "AGUARDANDO OPERADOR", "VOLTAR"
};
constexpr uint8_t REASON_COUNT = sizeof(reasons) / sizeof(reasons[0]);

const char* const settingsItems[] = {"WI-FI", "INFORMACOES", "VOLTAR"};
constexpr uint8_t SETTINGS_COUNT = sizeof(settingsItems) / sizeof(settingsItems[0]);

const char* const wifiMenuItems[] = {"PROCURAR REDES", "STATUS DA REDE", "VOLTAR"};
constexpr uint8_t WIFI_MENU_COUNT = sizeof(wifiMenuItems) / sizeof(wifiMenuItems[0]);

// Teclado ciclico: CIMA/BAIXO escolhem caractere, OK insere.
const char KEYBOARD_CHARS[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
    " !@#$%&*()-_=+.,:;?";
constexpr uint8_t KEYBOARD_LENGTH = sizeof(KEYBOARD_CHARS) - 1;

const char* lastTouchLabel = nullptr;

// -----------------------------------------------------
// Desenho
// -----------------------------------------------------

void centeredText(const String& text, int16_t y, uint8_t size, uint16_t color) {
    int16_t x1, y1;
    uint16_t w, h;
    tft.setTextSize(size);
    tft.setTextColor(color);
    tft.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((240 - static_cast<int16_t>(w)) / 2, y);
    tft.print(text);
}

void centeredText(const char* text, int16_t y, uint8_t size, uint16_t color) {
    centeredText(String(text), y, size, color);
}

void drawHeader(const char* title) {
    centeredText(title, 20, 2, CYAN);
    tft.drawFastHLine(32, 48, 176, DARK_GREY);
}

void drawFooter(const char* hint = "CIMA/BAIXO  OK  VOLTAR") {
    tft.drawFastHLine(32, 207, 176, DARK_GREY);
    centeredText(hint, 216, 1, GREY);
}

void drawList(const char* const items[], uint8_t count, uint8_t selected,
              int16_t startY = 72) {
    uint8_t first = (selected > 2) ? selected - 2 : 0;
    for (uint8_t row = 0; row < 4 && first + row < count; row++) {
        uint8_t index = first + row;
        int16_t y = startY + row * 30;
        bool active = index == selected;
        if (active) {
            tft.fillRoundRect(20, y - 5, 200, 25, 6, 0x2104);
            tft.drawRoundRect(20, y - 5, 200, 25, 6, CYAN);
        }
        tft.setTextSize(1);
        tft.setTextColor(active ? YELLOW : WHITE);
        tft.setCursor(28, y + 2);
        tft.print(active ? "> " : "  ");
        tft.print(items[index]);
    }
}

void drawHome() {
    tft.fillScreen(BG);
    drawHeader("TERMINAL OEE");
    centeredText("MAQUINA", 65, 1, GREY);
    centeredText("INJETORA 01", 83, 2, WHITE);

    if (productionActive) {
        tft.fillRoundRect(42, 116, 156, 34, 8, 0x0320);
        centeredText("PRODUZINDO", 127, 2, GREEN);
        centeredText("OP-2026-001", 160, 1, WHITE);
    } else {
        tft.drawRoundRect(35, 116, 170, 34, 8, YELLOW);
        centeredText("AGUARDANDO OP", 127, 1, YELLOW);
        centeredText("MENU: CONFIRMAR", 160, 1, WHITE);
    }

    centeredText(WiFi.status() == WL_CONNECTED ? "WI-FI CONECTADO" : "WI-FI DESCONECTADO",
                 184, 1, WiFi.status() == WL_CONNECTED ? GREEN : GREY);
    drawFooter("OK: MENU");
}

void drawMenu() {
    tft.fillScreen(BG);
    drawHeader("MENU PRINCIPAL");
    drawList(menuItems, MENU_COUNT, menuSelection);
    drawFooter("CIMA/BAIXO  OK  VOLTAR");
}

void drawOpSelect() {
    tft.fillScreen(BG);
    drawHeader("SELECIONAR OP");
    drawList(opItems, OP_COUNT, opSelection, 91);
    centeredText("DADOS SIMULADOS", 174, 1, GREY);
    drawFooter();
}

void drawJustify() {
    tft.fillScreen(BG);
    drawHeader("JUSTIFICAR PARADA");
    drawList(reasons, REASON_COUNT, reasonSelection, 67);
    drawFooter("SELECIONE O MOTIVO");
}

void drawJustifySent() {
    tft.fillScreen(BG);
    drawHeader("JUSTIFICATIVA");
    centeredText("REGISTRADA", 78, 2, GREEN);
    centeredText("(SIMULACAO)", 105, 1, YELLOW);
    centeredText(lastReason, 145, 1, WHITE);
    drawFooter("OK: CONTINUAR");
}

void drawProduction() {
    tft.fillScreen(BG);
    drawHeader("PRODUCAO");
    if (productionActive) {
        centeredText("STATUS", 64, 1, GREY);
        centeredText("PRODUZINDO", 83, 2, GREEN);
        centeredText("OP-2026-001", 119, 2, WHITE);
        centeredText("INJETORA 01", 153, 1, GREY);
    } else {
        centeredText("NENHUMA OP", 91, 2, YELLOW);
        centeredText("PRODUCAO NAO INICIADA", 126, 1, WHITE);
    }
    drawFooter("OK/VOLTAR: MENU");
}

void drawSettings() {
    tft.fillScreen(BG);
    drawHeader("CONFIGURACOES");
    drawList(settingsItems, SETTINGS_COUNT, settingsSelection, 83);
    drawFooter();
}

void drawWifiMenu() {
    tft.fillScreen(BG);
    drawHeader("CONFIGURAR WI-FI");
    drawList(wifiMenuItems, WIFI_MENU_COUNT, wifiMenuSelection, 83);
    drawFooter();
}

void drawWifiScanning() {
    tft.fillScreen(BG);
    drawHeader("WI-FI");
    centeredText("PROCURANDO REDES", 88, 1, WHITE);
    centeredText("AGUARDE...", 119, 2, YELLOW);
    centeredText("PODE LEVAR ALGUNS", 153, 1, GREY);
    centeredText("SEGUNDOS", 169, 1, GREY);
}

void drawWifiList() {
    tft.fillScreen(BG);
    drawHeader("REDES DISPONIVEIS");
    if (networkCount == 0) {
        centeredText("NENHUMA REDE", 91, 2, YELLOW);
        centeredText("ENCONTRADA", 119, 2, YELLOW);
        drawFooter("VOLTAR: MENU WI-FI");
        return;
    }

    uint8_t first = (networkSelection > 2) ? networkSelection - 2 : 0;
    for (uint8_t row = 0; row < 4 && first + row < networkCount; row++) {
        uint8_t index = first + row;
        int16_t y = 66 + row * 32;
        bool active = index == networkSelection;
        if (active) {
            tft.fillRoundRect(15, y - 4, 210, 27, 5, 0x2104);
            tft.drawRoundRect(15, y - 4, 210, 27, 5, CYAN);
        }
        tft.setTextSize(1);
        tft.setTextColor(active ? YELLOW : WHITE);
        tft.setCursor(22, y + 3);
        String name = networkNames[index];
        if (name.length() > 17) name = name.substring(0, 17);
        tft.print(active ? "> " : "  ");
        tft.print(name);
        tft.setCursor(178, y + 3);
        tft.print(networkRssi[index]);
    }
    drawFooter("OK: SELECIONAR  VOLTAR");
}

String maskedPassword() {
    String result;
    for (size_t i = 0; i < wifiPassword.length(); i++) result += '*';
    return result;
}

void drawWifiPassword() {
    tft.fillScreen(BG);
    drawHeader("SENHA DO WI-FI");
    String ssid = wifiSsid;
    if (ssid.length() > 22) ssid = ssid.substring(0, 22);
    centeredText(ssid, 57, 1, WHITE);

    String masked = maskedPassword();
    if (masked.length() > 18) masked = masked.substring(masked.length() - 18);
    centeredText(masked.length() ? masked : "(VAZIA)", 78, 2, GREEN);

    char selected[2] = {KEYBOARD_CHARS[keyboardSelection], '\0'};
    tft.drawRoundRect(76, 111, 88, 43, 7, CYAN);
    centeredText(selected, 121, 2, YELLOW);

    centeredText("CIMA/BAIXO: CARACTERE", 165, 1, GREY);
    drawFooter("OK: INSERIR  VOLTAR: APAGAR");
    centeredText("SEGURE OK: CONECTAR", 193, 1, CYAN);
}

void drawWifiConnecting() {
    tft.fillScreen(BG);
    drawHeader("CONECTANDO");
    centeredText(wifiSsid, 85, 1, WHITE);
    centeredText("AGUARDE...", 119, 2, YELLOW);
}

void drawWifiResult() {
    tft.fillScreen(BG);
    drawHeader("WI-FI");
    if (connectAttemptSucceeded) {
        centeredText("CONECTADO!", 79, 2, GREEN);
        centeredText(wifiSsid, 112, 1, WHITE);
        centeredText(WiFi.localIP().toString(), 142, 1, CYAN);
    } else {
        centeredText("FALHA NA", 83, 2, RED);
        centeredText("CONEXAO", 109, 2, RED);
        centeredText("VERIFIQUE A SENHA", 145, 1, WHITE);
    }
    drawFooter("OK: VOLTAR");
}

void drawScreen() {
    switch (currentScreen) {
        case Screen::HOME: drawHome(); break;
        case Screen::MENU: drawMenu(); break;
        case Screen::OP_SELECT: drawOpSelect(); break;
        case Screen::JUSTIFY: drawJustify(); break;
        case Screen::JUSTIFY_SENT: drawJustifySent(); break;
        case Screen::PRODUCTION: drawProduction(); break;
        case Screen::SETTINGS: drawSettings(); break;
        case Screen::WIFI_MENU: drawWifiMenu(); break;
        case Screen::WIFI_SCANNING: drawWifiScanning(); break;
        case Screen::WIFI_LIST: drawWifiList(); break;
        case Screen::WIFI_PASSWORD: drawWifiPassword(); break;
        case Screen::WIFI_CONNECTING: drawWifiConnecting(); break;
        case Screen::WIFI_RESULT: drawWifiResult(); break;
    }
}

// -----------------------------------------------------
// Wi-Fi, armazenamento e OTA
// -----------------------------------------------------

void startWifiScan() {
    currentScreen = Screen::WIFI_SCANNING;
    drawScreen();

    WiFi.mode(WIFI_STA);
    // Nao desconectar uma rede ja ativa apenas para procurar SSIDs.
    delay(150);

    int found = WiFi.scanNetworks(false, true);
    networkCount = 0;

    if (found > 0) {
        for (int i = 0; i < found && networkCount < MAX_NETWORKS; i++) {
            String ssid = WiFi.SSID(i);
            if (ssid.length() == 0) continue;

            bool duplicate = false;
            for (uint8_t j = 0; j < networkCount; j++) {
                if (networkNames[j] == ssid) {
                    duplicate = true;
                    if (WiFi.RSSI(i) > networkRssi[j]) networkRssi[j] = WiFi.RSSI(i);
                    break;
                }
            }
            if (!duplicate) {
                networkNames[networkCount] = ssid;
                networkRssi[networkCount] = WiFi.RSSI(i);
                networkCount++;
            }
        }
    }

    WiFi.scanDelete();
    networkSelection = 0;
    currentScreen = Screen::WIFI_LIST;
    drawScreen();
}

void startWifiConnection() {
    if (wifiSsid.isEmpty()) return;

    currentScreen = Screen::WIFI_CONNECTING;
    drawScreen();

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());

    connectStartedAt = millis();
    connectAttemptFinished = false;
    connectAttemptSucceeded = false;
}

void saveWifiCredentials() {
    preferences.begin("terminal-oee", false);
    preferences.putString("wifi_ssid", wifiSsid);
    preferences.putString("wifi_pass", wifiPassword);
    preferences.end();
}

void configureOTA() {
    otaInitializationChecked = true;
#if TERMINAL_HAS_OTA_SECRET
    ArduinoOTA.setHostname("terminal-oee");
    ArduinoOTA.setPassword(OTA_PASSWORD);
    ArduinoOTA.onStart([]() {
        Serial.println("OTA: iniciando atualizacao.");
    });
    ArduinoOTA.onEnd([]() {
        Serial.println("\nOTA: atualizacao concluida.");
    });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("OTA: %u%%\r", (progress * 100U) / total);
    });
    ArduinoOTA.onError([](ota_error_t error) {
        Serial.printf("OTA: erro %u\n", error);
    });
    ArduinoOTA.begin();
    otaStarted = true;
    Serial.println("OTA habilitado. Hostname: terminal-oee");
#else
    otaStarted = false;
    Serial.println("OTA desabilitado: crie include/secrets.h com OTA_PASSWORD.");
#endif
}

void pollWifiConnection() {
    if (currentScreen != Screen::WIFI_CONNECTING || connectAttemptFinished) return;

    if (WiFi.status() == WL_CONNECTED) {
        connectAttemptSucceeded = true;
        connectAttemptFinished = true;
        wifiConnected = true;
        lastWifiMessage = WiFi.localIP().toString();
        saveWifiCredentials();
        configureOTA();
        currentScreen = Screen::WIFI_RESULT;
        drawScreen();
        Serial.print("Wi-Fi conectado. IP: ");
        Serial.println(WiFi.localIP());
    } else if (millis() - connectStartedAt >= 20000) {
        connectAttemptSucceeded = false;
        connectAttemptFinished = true;
        wifiConnected = false;
        currentScreen = Screen::WIFI_RESULT;
        drawScreen();
        Serial.println("Falha ao conectar ao Wi-Fi (timeout).");
    }
}

void loadSavedWifi() {
    preferences.begin("terminal-oee", true);
    wifiSsid = preferences.getString("wifi_ssid", "");
    wifiPassword = preferences.getString("wifi_pass", "");
    preferences.end();

    if (!wifiSsid.isEmpty()) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());
        Serial.print("Conectando a rede salva: ");
        Serial.println(wifiSsid);
    } else {
        WiFi.mode(WIFI_STA);
        Serial.println("Nenhuma rede Wi-Fi salva.");
    }
}

void pollWifiAtBoot() {
    if (WiFi.status() == WL_CONNECTED && !otaInitializationChecked) {
        wifiConnected = true;
        configureOTA();
    }
}

// -----------------------------------------------------
// Navegacao
// -----------------------------------------------------

void moveSelection(int8_t direction, uint8_t& selection, uint8_t count) {
    if (direction < 0) selection = (selection == 0) ? count - 1 : selection - 1;
    else selection = (selection + 1) % count;
}

void handleUp() {
    switch (currentScreen) {
        case Screen::MENU: moveSelection(-1, menuSelection, MENU_COUNT); break;
        case Screen::OP_SELECT: moveSelection(-1, opSelection, OP_COUNT); break;
        case Screen::JUSTIFY: moveSelection(-1, reasonSelection, REASON_COUNT); break;
        case Screen::SETTINGS: moveSelection(-1, settingsSelection, SETTINGS_COUNT); break;
        case Screen::WIFI_MENU: moveSelection(-1, wifiMenuSelection, WIFI_MENU_COUNT); break;
        case Screen::WIFI_LIST:
            if (networkCount) moveSelection(-1, networkSelection, networkCount);
            break;
        case Screen::WIFI_PASSWORD:
            moveSelection(-1, keyboardSelection, KEYBOARD_LENGTH);
            break;
        default: return;
    }
    drawScreen();
}

void handleDown() {
    switch (currentScreen) {
        case Screen::MENU: moveSelection(1, menuSelection, MENU_COUNT); break;
        case Screen::OP_SELECT: moveSelection(1, opSelection, OP_COUNT); break;
        case Screen::JUSTIFY: moveSelection(1, reasonSelection, REASON_COUNT); break;
        case Screen::SETTINGS: moveSelection(1, settingsSelection, SETTINGS_COUNT); break;
        case Screen::WIFI_MENU: moveSelection(1, wifiMenuSelection, WIFI_MENU_COUNT); break;
        case Screen::WIFI_LIST:
            if (networkCount) moveSelection(1, networkSelection, networkCount);
            break;
        case Screen::WIFI_PASSWORD:
            moveSelection(1, keyboardSelection, KEYBOARD_LENGTH);
            break;
        default: return;
    }
    drawScreen();
}

void handleConfirm() {
    switch (currentScreen) {
        case Screen::HOME:
            currentScreen = Screen::MENU;
            break;
        case Screen::MENU:
            if (menuSelection == 0) {
                opSelection = 0;
                currentScreen = Screen::OP_SELECT;
            } else if (menuSelection == 1) {
                reasonSelection = 0;
                currentScreen = Screen::JUSTIFY;
            } else if (menuSelection == 2) {
                currentScreen = Screen::PRODUCTION;
            } else {
                settingsSelection = 0;
                currentScreen = Screen::SETTINGS;
            }
            break;
        case Screen::OP_SELECT:
            if (opSelection == 0) {
                productionActive = true;
                currentScreen = Screen::HOME;
                Serial.println("OP-2026-001 iniciada (simulacao).");
            } else currentScreen = Screen::MENU;
            break;
        case Screen::JUSTIFY:
            if (reasonSelection == REASON_COUNT - 1) currentScreen = Screen::MENU;
            else {
                lastReason = reasons[reasonSelection];
                currentScreen = Screen::JUSTIFY_SENT;
                Serial.print("Justificativa simulada: ");
                Serial.println(lastReason);
            }
            break;
        case Screen::JUSTIFY_SENT:
        case Screen::PRODUCTION:
            currentScreen = Screen::MENU;
            break;
        case Screen::SETTINGS:
            if (settingsSelection == 0) {
                wifiMenuSelection = 0;
                currentScreen = Screen::WIFI_MENU;
            } else if (settingsSelection == 1) {
                currentScreen = Screen::WIFI_RESULT;
                connectAttemptSucceeded = WiFi.status() == WL_CONNECTED;
                wifiSsid = WiFi.SSID();
            } else currentScreen = Screen::MENU;
            break;
        case Screen::WIFI_MENU:
            if (wifiMenuSelection == 0) startWifiScan();
            else if (wifiMenuSelection == 1) {
                connectAttemptSucceeded = WiFi.status() == WL_CONNECTED;
                wifiSsid = WiFi.SSID();
                currentScreen = Screen::WIFI_RESULT;
            } else currentScreen = Screen::SETTINGS;
            break;
        case Screen::WIFI_LIST:
            if (networkCount > 0) {
                wifiSsid = networkNames[networkSelection];
                wifiPassword = "";
                keyboardSelection = 0;
                currentScreen = Screen::WIFI_PASSWORD;
            }
            break;
        case Screen::WIFI_PASSWORD:
            if (wifiPassword.length() < 63) wifiPassword += KEYBOARD_CHARS[keyboardSelection];
            break;
        case Screen::WIFI_RESULT:
            currentScreen = Screen::WIFI_MENU;
            break;
        default:
            break;
    }
    drawScreen();
}

void handleBack() {
    switch (currentScreen) {
        case Screen::HOME:
            return;
        case Screen::MENU:
            currentScreen = Screen::HOME;
            break;
        case Screen::OP_SELECT:
        case Screen::JUSTIFY:
        case Screen::PRODUCTION:
            currentScreen = Screen::MENU;
            break;
        case Screen::JUSTIFY_SENT:
            currentScreen = Screen::HOME;
            break;
        case Screen::SETTINGS:
            currentScreen = Screen::MENU;
            break;
        case Screen::WIFI_MENU:
            currentScreen = Screen::SETTINGS;
            break;
        case Screen::WIFI_LIST:
            currentScreen = Screen::WIFI_MENU;
            break;
        case Screen::WIFI_PASSWORD:
            if (wifiPassword.length() > 0) wifiPassword.remove(wifiPassword.length() - 1);
            else currentScreen = Screen::WIFI_LIST;
            break;
        case Screen::WIFI_CONNECTING:
            WiFi.disconnect();
            currentScreen = Screen::WIFI_PASSWORD;
            break;
        case Screen::WIFI_RESULT:
            currentScreen = Screen::WIFI_MENU;
            break;
        case Screen::WIFI_SCANNING:
            currentScreen = Screen::WIFI_MENU;
            break;
    }
    drawScreen();
}

void handleConfirmLongPress() {
    if (currentScreen == Screen::WIFI_PASSWORD) {
        if (wifiPassword.length() == 0) {
            Serial.println("Digite a senha antes de conectar.");
            return;
        }
        startWifiConnection();
    }
}

void processTouchButtons() {
    const unsigned long now = millis();

    for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
        TouchButton& button = buttons[i];
        const bool rawPressed = digitalRead(button.pin) == TOUCH_ACTIVE_LEVEL;

        if (rawPressed != button.lastRawPressed) {
            button.lastRawPressed = rawPressed;
            button.lastChangeMs = now;
        }

        if ((now - button.lastChangeMs) >= DEBOUNCE_MS &&
            rawPressed != button.stablePressed) {
            button.stablePressed = rawPressed;

            if (button.stablePressed) {
                button.pressedAtMs = now;
                button.longPressHandled = false;

                if (i == 0) handleUp();
                else if (i == 1) handleDown();
                else if (i == 3) handleBack();
            } else if (i == 2 && !button.longPressHandled) {
                handleConfirm();
            }
        }

        if (i == 2 && button.stablePressed && !button.longPressHandled &&
            (now - button.pressedAtMs) >= CONFIRM_LONG_PRESS_MS) {
            button.longPressHandled = true;
            handleConfirmLongPress();
        }
    }
}

// -----------------------------------------------------
// Setup e loop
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
        bool initialPressed = digitalRead(buttons[i].pin) == TOUCH_ACTIVE_LEVEL;
        buttons[i].stablePressed = initialPressed;
        buttons[i].lastRawPressed = initialPressed;
        buttons[i].lastChangeMs = millis();
    }

    Serial.println();
    Serial.println("================================");
    Serial.println(" TERMINAL OEE - FIRMWARE v0.4.0");
    Serial.println("================================");
    Serial.println("GPIO 32: CIMA");
    Serial.println("GPIO 33: BAIXO");
    Serial.println("GPIO 25: CONFIRMAR");
    Serial.println("GPIO 26: VOLTAR");
    Serial.println("Wi-Fi, Preferences e OTA inicializados.");

    loadSavedWifi();
    drawScreen();
}

void loop() {
    processTouchButtons();
    pollWifiConnection();
    pollWifiAtBoot();

    if (otaStarted) ArduinoOTA.handle();
}
