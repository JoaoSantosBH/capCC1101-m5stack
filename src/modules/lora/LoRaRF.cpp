#if !defined(LITE_VERSION)
#include "LoRaRF.h"
#include "LoRaZeroProtocol.h"
#include "WString.h"
#include "core/bus_HAL.h"
#include "core/config.h"
#include "core/configPins.h"
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <core/sd_functions.h>
#include <RadioLib.h>
#include <core/display.h>
#include <core/mykeyboard.h>
#include <core/utils.h>
#include <globals.h>
#include <vector>

extern BruceConfigPins bruceConfigPins;

bool update = false;
String msg;
String rcvmsg;
String displayName;
bool intlora = true;
// scrolling thing
std::vector<String> messages;
int scrollOffset = 0;
const int maxMessages = 19;
const int maxHistory  = 30;

struct LoRaPreset {
    const char *name;
    uint8_t spreadingFactor;
    float bandwidthKhz;
    uint8_t codingRate;
    uint16_t preamble;
    uint8_t syncWord;
    bool zeroProtocol;
};

// Index is stored in /lora_settings.json as "LoRa_Preset". Do not reorder.
const LoRaPreset loraPresets[] = {
    {"Bruce",         9,  31.25f, 8, 8,  0x12, false},
    {"CardputerZero", 12, 125.0f, 5, 20, 0x34, true },
};
const int loraPresetCount = sizeof(loraPresets) / sizeof(loraPresets[0]);
int loraPreset = 0;

int contentWidth = tftWidth - 20;
int yStart = 35;
int yPos = yStart;
int ySpacing = 10;
int rightColumnX = tftWidth / 2 + 10;
SPIClass *loraSpi = nullptr;
Module *loraModule = nullptr;
SX1276 *lora1276 = nullptr;
SX1262 *lora1262 = nullptr;
volatile bool loraPacketReceived = false;
volatile bool loraInterruptEnabled = true;
enum class LoRaRadioVariant { SX1276, SX1262 };
LoRaRadioVariant loraRadioVariant = LoRaRadioVariant::SX1276;

int getLoraIrqPin() {
#ifdef LORA_IRQ
    return LORA_IRQ;
#else
    return bruceConfigPins.LoRa_bus.io2;
#endif
}

int getLoraBusyPin() {
#ifdef LORA_BUSY
    return LORA_BUSY;
#else
    return GPIO_NUM_NC;
#endif
}

int getLoraResetPin() { return bruceConfigPins.LoRa_bus.io0; }
int getLoraCsPin() { return bruceConfigPins.LoRa_bus.cs; }

void clearLoraRadio() {
    if (lora1276) {
        delete lora1276;
        lora1276 = nullptr;
    }
    if (lora1262) {
        delete lora1262;
        lora1262 = nullptr;
    }
    if (loraModule) {
        delete loraModule;
        loraModule = nullptr;
    }
}

void onLoraPacket() {
    if (!loraInterruptEnabled) return;
    loraPacketReceived = true;
}

SPIClass *selectLoraSPIBus() {
    SPIClass *bus =
        acquireSPIBus(bruceConfigPins.LoRa_bus.sck, bruceConfigPins.LoRa_bus.miso, bruceConfigPins.LoRa_bus.mosi);
    if (!bus) {
        Serial.println("No hardware SPI bus available for LoRa, falling back to default SPI");
        return &SPI;
    }
    return bus;
}

bool startLoraRadio(float bandMHz) {
    intlora = false;
    loraPacketReceived = false;
    loraInterruptEnabled = true;
    const int irqPin = getLoraIrqPin();
    if (getLoraCsPin() == GPIO_NUM_NC || bruceConfigPins.LoRa_bus.mosi == GPIO_NUM_NC ||
        bruceConfigPins.LoRa_bus.miso == GPIO_NUM_NC || bruceConfigPins.LoRa_bus.sck == GPIO_NUM_NC) {
        Serial.println("LoRa pins not configured!");
        displayError("LoRa pins not configured!", true);
        return false;
    }
    if (irqPin == GPIO_NUM_NC) {
        Serial.println("LoRa IRQ pin not configured!");
        displayError("LoRa IRQ pin not configured!", true);
        return false;
    }

    loraSpi = selectLoraSPIBus();
    clearLoraRadio();
    const int busyPin = (loraRadioVariant == LoRaRadioVariant::SX1262) ? getLoraBusyPin() : GPIO_NUM_NC;
    if (loraRadioVariant == LoRaRadioVariant::SX1262 && busyPin == GPIO_NUM_NC) {
        Serial.println("Warning: SX1262 selected but BUSY pin is not configured");
    }
    loraModule = new Module(getLoraCsPin(), irqPin, getLoraResetPin(), busyPin, *loraSpi);

    const LoRaPreset &preset = loraPresets[loraPreset];
    int state = RADIOLIB_ERR_NONE;
    if (loraRadioVariant == LoRaRadioVariant::SX1276) {
        lora1276 = new SX1276(loraModule);
        state = lora1276->begin(bandMHz);
        if (state == RADIOLIB_ERR_NONE) { lora1276->setDio0Action(onLoraPacket, CHANGE); }
        if (state == RADIOLIB_ERR_NONE) state = lora1276->setSpreadingFactor(preset.spreadingFactor);
        if (state == RADIOLIB_ERR_NONE) state = lora1276->setBandwidth(preset.bandwidthKhz);
        if (state == RADIOLIB_ERR_NONE) state = lora1276->setCodingRate(preset.codingRate);
        if (state == RADIOLIB_ERR_NONE) state = lora1276->setPreambleLength(preset.preamble);
        if (state == RADIOLIB_ERR_NONE) state = lora1276->setSyncWord(preset.syncWord);
        if (state == RADIOLIB_ERR_NONE) state = lora1276->startReceive();
    } else {
        lora1262 = new SX1262(loraModule);
        state = lora1262->begin(bandMHz);
        if (state == RADIOLIB_ERR_NONE) { lora1262->setDio1Action(onLoraPacket); }
        if (state == RADIOLIB_ERR_NONE) state = lora1262->setSpreadingFactor(preset.spreadingFactor);
        if (state == RADIOLIB_ERR_NONE) state = lora1262->setBandwidth(preset.bandwidthKhz);
        if (state == RADIOLIB_ERR_NONE) state = lora1262->setCodingRate(preset.codingRate);
        if (state == RADIOLIB_ERR_NONE) state = lora1262->setPreambleLength(preset.preamble);
        if (state == RADIOLIB_ERR_NONE) state = lora1262->setSyncWord(preset.syncWord);
        if (state == RADIOLIB_ERR_NONE) state = lora1262->startReceive();
    }

    if (state != RADIOLIB_ERR_NONE) {
        Serial.printf("Starting LoRa failed! Err %d\n", state);
        displayError("LoRa Init Failed", true);
        clearLoraRadio();
        return false;
    }
    intlora = true;
    Serial.println("LoRa Started");
    return true;
}

bool sendLoraMessage(String &payload) {
    if (!intlora) return false;
    loraInterruptEnabled = false;
    int state = RADIOLIB_ERR_NONE;
    if (loraRadioVariant == LoRaRadioVariant::SX1276 && lora1276) {
        state = lora1276->transmit(payload);
        lora1276->startReceive();
    } else if (loraRadioVariant == LoRaRadioVariant::SX1262 && lora1262) {
        state = lora1262->transmit(payload);
        lora1262->startReceive();
    } else {
        loraInterruptEnabled = true;
        return false;
    }
    loraInterruptEnabled = true;
    if (state != RADIOLIB_ERR_NONE) {
        Serial.printf("LoRa transmit failed: %d\n", state);
        displayError("LoRa send failed");
        return false;
    }
    return true;
}

static void pushMessage(const String &m);

void reciveMessage() {
    if (!loraPacketReceived || !intlora) return;
    loraInterruptEnabled = false;
    loraPacketReceived = false;
    String incoming;
    int state = (loraRadioVariant == LoRaRadioVariant::SX1262 && lora1262)
                    ? lora1262->readData(incoming)
                    : (lora1276 ? lora1276->readData(incoming) : -1);
    if (state == RADIOLIB_ERR_NONE) {
        rcvmsg = loraPresets[loraPreset].zeroProtocol ? lora_zero::decode(incoming) : incoming;
        Serial.println("Recived:" + rcvmsg);
        pushMessage(rcvmsg);
    } else {
        Serial.printf("LoRa read failed: %d\n", state);
    }
    if (loraRadioVariant == LoRaRadioVariant::SX1262 && lora1262) {
        lora1262->startReceive();
    } else if (lora1276) {
        lora1276->startReceive();
    }
    loraInterruptEnabled = true;
}

// render stuff

void render() {
    if (!update) return;
    tft.setTextSize(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(0x6DFC);
    if (!intlora) { tft.drawString("Lora Init Failed", 10, 13); }
    Serial.println(String(displayName));
    tft.drawString("USRN: " + String(displayName), 10, 25);

    int yPos = yStart;
    int endLine = scrollOffset + maxMessages;
    if (endLine > messages.size()) endLine = messages.size();
    for (int i = scrollOffset; i < endLine; i++) {
        tft.setTextColor(bruceConfig.priColor);
        tft.drawString(messages[i], 10, yPos);
        yPos += ySpacing;
    }
    update = false;
}

void loadMessages() {
    messages.clear();
    File file = LittleFS.open("/chats.txt", "r");
    while (file.available()) {
        String line = file.readStringUntil('\n');
        line.trim();
        if (line.length() > 0) messages.push_back(line);
    }
    file.close();
    // trim to last maxHistory and rewrite file if needed
    if ((int)messages.size() > maxHistory) {
        messages.erase(messages.begin(), messages.begin() + (messages.size() - maxHistory));
        File f = LittleFS.open("/chats.txt", "w");
        for (const auto &line : messages) f.println(line);
        f.close();
    }
    scrollOffset = ((int)messages.size() > maxMessages) ? (int)messages.size() - maxMessages : 0;
}

// Adds a message to the in-memory buffer and file, rotating oldest out when maxHistory is reached.
static void pushMessage(const String &m) {
    messages.push_back(m);
    if ((int)messages.size() > maxHistory) {
        messages.erase(messages.begin());
        // rewrite file with current history (keeps file bounded)
        File f = LittleFS.open("/chats.txt", "w");
        for (const auto &line : messages) f.println(line);
        f.close();
    } else {
        File f = LittleFS.open("/chats.txt", "a");
        f.println(m);
        f.close();
    }
    if ((int)messages.size() > maxMessages) scrollOffset = (int)messages.size() - maxMessages;
    update = true;
}

// optional call funcs
void sendmsg() {
    Serial.println("C bttn");
    tft.fillScreen(TFT_BLACK);
    if (!intlora) {
        tft.setTextColor(bruceConfig.priColor);

        tft.setTextColor(TFT_RED);
        tft.setTextSize(2);
        tft.setCursor(10, tftHeight / 2 - 10);
        tft.print("LoRa not init!");

        tft.drawCentreString("LoRa not initialized!", tftWidth / 2, tftHeight / 2, 2);
        delay(1500);
        update = true;
        return;
    }
    const bool zeroProtocol = loraPresets[loraPreset].zeroProtocol;
    msg = keyboard(msg, zeroProtocol ? lora_zero::MAX_TEXT : 256, "Message:");
    if (msg == "\x1B" || msg == "") {
        msg = "";
        update = true;
        return;
    }
    if (zeroProtocol && msg.length() > lora_zero::MAX_TEXT) {
        displayError("Message too long");
        update = true;
        return;
    }
    const String sender = zeroProtocol ? lora_zero::cleanNick(displayName) : displayName;
    const String text = msg;
    msg = sender + ": " + text;
    String payload = msg;
    if (zeroProtocol) payload = lora_zero::encode(sender, text);
    Serial.println(msg);
    if (!sendLoraMessage(payload)) {
        msg = "";
        update = true;
        return;
    }
    tft.fillScreen(TFT_BLACK);
    pushMessage(msg);
    msg = "";
}

void upress() {
    Serial.println("Up Pressed");
    if (scrollOffset > 0) {
        scrollOffset--;
        update = true;
    }
}

void downpress() {
    Serial.println("Down Pressed");
    if (scrollOffset < messages.size() - maxMessages) {
        scrollOffset++;
        update = true;
    }
}

void selectRadioVariant(JsonDocument &doc) {
    String stored = doc["LoRa_Radio"] | "SX1276";
    if (stored.equalsIgnoreCase("SX1262")) { loraRadioVariant = LoRaRadioVariant::SX1262; }
    std::vector<Option> radioOptions = {
        {"SX1276", []() {}},
        {"SX1262", []() {}}
    };
    int selected = loopOptions(
        radioOptions, MENU_TYPE_SUBMENU, "LoRa Radio", (loraRadioVariant == LoRaRadioVariant::SX1262) ? 1 : 0
    );
    if (selected >= 0) {
        loraRadioVariant = (selected == 1) ? LoRaRadioVariant::SX1262 : LoRaRadioVariant::SX1276;
        doc["LoRa_Radio"] = (loraRadioVariant == LoRaRadioVariant::SX1262) ? "SX1262" : "SX1276";
        File cfg = LittleFS.open("/lora_settings.json", "w");
        serializeJson(doc, cfg);
        cfg.close();
    }
}

void mainloop() {
    long pressStartTime = 0;
    bool isPressing = false;
    bool breakloop = false;
    while (true) {
        render();
        reciveMessage();
        if (breakloop) { break; }
#ifdef HAS_3_BUTTONS
        if (EscPress) {
            long _tmp = millis();

            LongPress = true;
            while (EscPress) {
                if (millis() - _tmp > 200) {
                    // start drawing arc after short delay; animate over 500ms
                    int sweep = 0;
                    long elapsed = millis() - (_tmp + 200);
                    if (elapsed > 0) sweep = 360 * elapsed / 500;
                    if (sweep > 360) sweep = 360;
                    tft.drawArc(
                        tftWidth / 2,
                        tftHeight / 2,
                        25,
                        15,
                        0,
                        sweep,
                        getColorVariation(bruceConfig.priColor),
                        bruceConfig.bgColor
                    );
                }
                vTaskDelay(10 / portTICK_PERIOD_MS);
            }
            // clear arc
            tft.drawArc(
                tftWidth / 2, tftHeight / 2, 25, 15, 0, 360, bruceConfig.bgColor, bruceConfig.bgColor
            );
            LongPress = false;
            // #endif

            // decide short vs long after release
            if (millis() - _tmp > 700) {
                // long press -> exit
                breakloop = true;
            } else {
                // short press -> scroll down; consume flag first
                check(EscPress);
                upress();
            }
        }

        if (check(NextPress)) downpress();
        if (check(SelPress)) sendmsg();
#else

        if (check(NextPress)) downpress();
        if (check(EscPress)) break;
        if (check(PrevPress)) upress();
        if (check(SelPress)) sendmsg();
#endif

        delay(20);
    }
}

void lorachat() {
    // set filesystem thing
    setupLittleFS();
    if (!LittleFS.exists("/chats.txt")) {
        File file = LittleFS.open("/chats.txt", "w");
        file.close();
        Serial.println("chat file created :)");
    }
    if (!LittleFS.exists("/lora_settings.json")) {
        Serial.println("creating lora settings .json file");
        JsonDocument doc;
        File file = LittleFS.open("/lora_settings.json", "w");
        doc["LoRa_Frequency"] = "868000000.00";
        doc["LoRa_Name"] = "JomarOLider";
        doc["LoRa_Radio"] = "SX1276";
        serializeJson(doc, file);
        file.close();
    }
    File file = LittleFS.open("/lora_settings.json", "r");
    JsonDocument doc;
    deserializeJson(doc, file);
    displayName = doc["LoRa_Name"].as<String>();
    double BAND = doc["LoRa_Frequency"].as<String>().toDouble();
    file.close();
    loraPreset = doc["LoRa_Preset"] | 0;
    if (loraPreset < 0 || loraPreset >= loraPresetCount) loraPreset = 0;
    selectRadioVariant(doc);
    float bandMHz = (BAND > 1000) ? BAND / 1000000.0f : BAND;
    if (bandMHz <= 0) {
        displayError("Invalid LoRa frequency", true);
        return;
    }
    tft.fillScreen(TFT_BLACK);
    update = true;
    Serial.println("Initializing LoRa...");
    Serial.println(
        "Pins: SCK:" + String(bruceConfigPins.LoRa_bus.sck) +
        " MISO:" + String(bruceConfigPins.LoRa_bus.miso) + " MOSI:" + String(bruceConfigPins.LoRa_bus.mosi) +
        " CS:" + String(bruceConfigPins.LoRa_bus.cs) + " RST:" + String(getLoraResetPin()) +
        " IRQ:" + String(getLoraIrqPin()) + "BAND: " + String(bandMHz) +
        "MHz Radio: " + ((loraRadioVariant == LoRaRadioVariant::SX1262) ? "SX1262" : "SX1276") +
        " Preset: " + loraPresets[loraPreset].name + " DisplayName:  " + displayName
    );

    if (!startLoraRadio(bandMHz)) {
        update = true;
        return;
    }
    tft.setTextWrap(true, true);
    tft.setTextDatum(TL_DATUM);
    loadMessages();
    mainloop();
}

// settings
// check the saving and loading
void changeusername() {
    tft.fillScreen(TFT_BLACK);
    String username = keyboard(username, 64, "");
    if (username == "" || username == "\x1B") return;
    File file = LittleFS.open("/lora_settings.json", "r");
    JsonDocument doc;
    deserializeJson(doc, file);
    file.close();
    doc["LoRa_Name"] = username;
    file = LittleFS.open("/lora_settings.json", "w");
    serializeJson(doc, file);
    file.close();
}

void chpreset() {
    JsonDocument doc;
    File file = LittleFS.open("/lora_settings.json", "r");
    if (file) {
        deserializeJson(doc, file);
        file.close();
    }

    int current = doc["LoRa_Preset"] | 0;
    if (current < 0 || current >= loraPresetCount) current = 0;
    std::vector<Option> presetOptions;
    for (int i = 0; i < loraPresetCount; ++i) presetOptions.push_back({loraPresets[i].name, []() {}});
    int selected = loopOptions(presetOptions, MENU_TYPE_SUBMENU, "LoRa Preset", current);
    if (selected < 0 || selected >= loraPresetCount) return;

    doc["LoRa_Preset"] = selected;
    if (loraPresets[selected].zeroProtocol) {
        doc["LoRa_Frequency"] = "904750000.00"; // BR_902 in the CardputerZero app
        doc["LoRa_Radio"] = "SX1262";
    }
    if (!doc["LoRa_Frequency"].is<const char *>()) doc["LoRa_Frequency"] = "434500000.00";
    if (!doc["LoRa_Radio"].is<const char *>()) doc["LoRa_Radio"] = "SX1276";
    if (!doc["LoRa_Name"].is<const char *>()) doc["LoRa_Name"] = "BruceTest";

    file = LittleFS.open("/lora_settings.json", "w");
    serializeJson(doc, file);
    file.close();
}

void chfreq() {
    tft.fillScreen(TFT_BLACK);
    setupLittleFS();
    char buf[15];
    if (!LittleFS.exists("/lora_settings.json")) {
        JsonDocument defaults;
        File f = LittleFS.open("/lora_settings.json", "w");
        defaults["LoRa_Frequency"] = "868000000.00";
        defaults["LoRa_Name"] = "JomarOLider";
        defaults["LoRa_Radio"] = "SX1276";
        serializeJson(defaults, f);
        f.close();
    }
    File file = LittleFS.open("/lora_settings.json", "r");
    JsonDocument doc;
    deserializeJson(doc, file);
    file.close();

    double dfreq = doc["LoRa_Frequency"].as<String>().toDouble();
    dfreq = dfreq / 1000000;
    snprintf(buf, sizeof(buf), "%.3f", dfreq);
    String freq = num_keyboard(buf, 12, "in Mhz");
    dfreq = freq.toDouble();
    if (dfreq == 0 || freq == "\x1B") {
        displayError("Invalid value");
        return;
    } else if (dfreq > 1000) {
        displayError("Invalid value, Exceeds 1Ghz");
        return;
    }
    dfreq = dfreq * 1000000;
    snprintf(buf, sizeof(buf), "%.2f", dfreq);
    doc["LoRa_Frequency"] = buf;

    file = LittleFS.open("/lora_settings.json", "w");
    serializeJson(doc, file);
    file.close();
}
#endif
