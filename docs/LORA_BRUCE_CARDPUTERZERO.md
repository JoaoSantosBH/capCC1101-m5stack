# LoRa entre o Bruce (Cardputer-Adv) e o app nativo do CardputerZero

**Objetivo:** permitir que o chat LoRa do Bruce, no profile **ADV 3in1**, envie e receba mensagens do app LoRa nativo do CardputerZero, sem perder a compatibilidade com outros Bruces.

**Estado:** patch escrito, ainda não compilado para ESP32 nem testado em aparelho. O formato das mensagens foi testado no computador contra o código do app do Zero.

## 1. O problema

Os dois rádios são SX1262, mas usam configurações diferentes. No LoRa, basta uma delas não bater para um lado ignorar o outro.

| Parâmetro | Bruce hoje | App do Zero (1.0.5, BR_902) |
|---|---|---|
| Frequência | 434,5 MHz (ajustável) | 904,75 MHz |
| Spreading factor | 9 | 12 |
| Largura de banda | 31,25 kHz | 125 kHz |
| Coding rate | 4/8 | 4/5 |
| Preâmbulo | 8 | 20 |
| Sync word | `0x12` | `0x34` |
| Formato | `nome: texto` | `[0x80 + tamanho do nome][nome][texto]` |

Só a frequência pode ser mudada pelo menu do Bruce. O resto está fixo em `src/modules/lora/LoRaRF.cpp`.

## 2. A solução

Criar dois presets, escolhidos em **LoRa → Change Preset**:

- **Bruce:** os valores atuais. Continua sendo o padrão.
- **CardputerZero:** os valores do app nativo, mais o formato de mensagem dele. Ao ser escolhido, também grava 904,75 MHz e SX1262.

| Arquivo | Mudança |
|---|---|
| `src/modules/lora/LoRaZeroProtocol.h` | Novo. Codifica e decodifica as mensagens do Zero |
| `src/modules/lora/LoRaRF.cpp` | Presets, sync word, envio, recepção e `chpreset()` |
| `src/core/menu_items/LoRaMenu.h` | Declara `chpreset()` |
| `src/core/menu_items/LoRaMenu.cpp` | Item "Change Preset" |

O preset fica salvo em `/lora_settings.json`, no campo `LoRa_Preset` (0 = Bruce, 1 = CardputerZero). Sem o campo, vale 0.

## 3. Aplicar

Base do patch: commit `78ec3ee` do [PR #2926](https://github.com/BruceDevices/firmware/pull/2926). Pela documentação do PR, o profile ADV 3in1 fica na branch `adv3in1`, então aplique nela.

1. Faça backup das configurações do Adv com o `bruce_config_manager.py`.
2. Copie este arquivo para a raiz do projeto e rode:

```bash
git checkout adv3in1
git checkout -b feat/lora-cardputerzero
sed -n '/^```diff$/,/^```$/p' LORA_BRUCE_CARDPUTERZERO.md | sed '1d;$d' > lora.patch
git apply --check lora.patch && git apply lora.patch
```

Se o `--check` falhar, a sua branch difere da base. Tente `git apply --3way lora.patch` ou faça as mudanças da seção 7 à mão.

3. Compile e grave:

```bash
pio run -e m5stack-cardputer
pio run -e m5stack-cardputer -t upload
```

Se usa o M5Launcher, gere o `.bin` do mesmo jeito que já faz e copie para o SD.

## 4. Configurar

**Encaixe as antenas nos dois aparelhos antes de ligar.**

**No Zero**
1. Atualize o app LoRa para a versão **1.0.3 ou mais nova**.
2. Feche outros apps que usem o rádio, como MeshZero e LoRa Decoder.
3. Abra o app, aceite o aviso e escolha a região **BR_902**.
4. Na tela **Info**, confira: 904,750 MHz, SF12, sync `0x34`.

**No Adv**
1. Selecione o profile **ADV 3in1** e deixe reiniciar.
2. Em **LoRa → Change Preset**, escolha **CardputerZero**.
3. Em **LoRa → Chat**, confirme **SX1262**.

## 5. Testar

Deixe os aparelhos a uns 2 metros um do outro.

- [ ] O projeto compila sem erros.
- [ ] O chat abre no Adv sem `LoRa Init Failed`.
- [ ] "oi" do Adv aparece no Zero com o nome separado do texto.
- [ ] "oi" do Zero aparece no Adv como `nome: oi`, sem caractere estranho.
- [ ] Uma resposta (reply) do Zero aparece no Adv sem código no começo.
- [ ] Uma mensagem de 116 caracteres chega inteira.
- [ ] Depois de reiniciar o Adv, o preset continua selecionado.
- [ ] Com o preset **Bruce** e a frequência original, o chat ainda funciona com outro Bruce, se houver um.

## 6. Se não funcionar

| Sintoma | Verifique |
|---|---|
| `LoRa Init Failed` | Profile ADV 3in1 e SX1262 selecionados. Veja o código do erro no monitor serial |
| Falha mesmo com tudo certo | O módulo pode não ter TCXO. Teste `lora1262->begin(bandMHz, 125.0, 9, 7, 0x12, 10, 8, 0)`; o último valor desliga o TCXO |
| O Adv envia e o Zero não recebe | Feche o app nativo e abra o **LoRa Decoder**, página RX, com 904,750 MHz, SF12, 125 kHz, CR 4/5 e sync `0x34` |
| O Decoder recebe, mas o app nativo não | Região e versão do app do Zero |
| O Decoder também não recebe | Antena, módulo ou TCXO do Adv |
| O Zero envia e o Adv não recebe | Pino de interrupção do LoRa: G4 no profile ADV 3in1 |

O aviso `BUSY pin is not configured` no serial é esperado: o módulo 3in1 não liga esse pino.

**Limites conhecidos**
- Uma mensagem curta leva cerca de 1,5 s para sair, e uma de 127 bytes, cerca de 5,3 s. O Adv fica parado durante o envio.
- No preset CardputerZero, o nome é cortado em 10 caracteres e perde os acentos.
- Voltar ao preset Bruce não restaura a frequência antiga. Ajuste em **Change Frequency**.
- As mensagens não são criptografadas. Qualquer rádio com a mesma configuração consegue ler.

**Para desfazer:** `git apply -R lora.patch` e recompile. Para só voltar ao comportamento antigo, escolha o preset **Bruce**.

## 7. Patch completo

```diff
diff --git a/src/core/menu_items/LoRaMenu.cpp b/src/core/menu_items/LoRaMenu.cpp
index 7dcccd5..c51070c 100644
--- a/src/core/menu_items/LoRaMenu.cpp
+++ b/src/core/menu_items/LoRaMenu.cpp
@@ -9,6 +9,7 @@ void LoRaMenu::optionsMenu() {
         {"Chat",             []() { lorachat(); }      },
         {"Change username",  []() { changeusername(); }},
         {"Change Frequency", []() { chfreq(); }        },
+        {"Change Preset",    []() { chpreset(); }      },
     };
     addOptionToMainMenu();
     String txt = "LoRa";
diff --git a/src/core/menu_items/LoRaMenu.h b/src/core/menu_items/LoRaMenu.h
index 8205368..2674370 100644
--- a/src/core/menu_items/LoRaMenu.h
+++ b/src/core/menu_items/LoRaMenu.h
@@ -6,6 +6,7 @@
 void lorachat();
 void changeusername();
 void chfreq();
+void chpreset();
 
 class LoRaMenu : public MenuItemInterface {
 public:
diff --git a/src/modules/lora/LoRaRF.cpp b/src/modules/lora/LoRaRF.cpp
index ce39fc8..9e58e34 100644
--- a/src/modules/lora/LoRaRF.cpp
+++ b/src/modules/lora/LoRaRF.cpp
@@ -1,5 +1,6 @@
 #if !defined(LITE_VERSION)
 #include "LoRaRF.h"
+#include "LoRaZeroProtocol.h"
 #include "WString.h"
 #include "core/bus_HAL.h"
 #include "core/config.h"
@@ -26,10 +27,23 @@ std::vector<String> messages;
 int scrollOffset = 0;
 const int maxMessages = 19;
 
-#define spreadingFactor 9
-#define SignalBandwidth 31.25E3
-#define codingRateDenominator 8
-#define preambleLength 8
+struct LoRaPreset {
+    const char *name;
+    uint8_t spreadingFactor;
+    float bandwidthKhz;
+    uint8_t codingRate;
+    uint16_t preamble;
+    uint8_t syncWord;
+    bool zeroProtocol;
+};
+
+// Index is stored in /lora_settings.json as "LoRa_Preset". Do not reorder.
+const LoRaPreset loraPresets[] = {
+    {"Bruce",         9,  31.25f, 8, 8,  0x12, false},
+    {"CardputerZero", 12, 125.0f, 5, 20, 0x34, true },
+};
+const int loraPresetCount = sizeof(loraPresets) / sizeof(loraPresets[0]);
+int loraPreset = 0;
 
 int contentWidth = tftWidth - 20;
 int yStart = 35;
@@ -119,24 +133,27 @@ bool startLoraRadio(float bandMHz) {
     }
     loraModule = new Module(getLoraCsPin(), irqPin, getLoraResetPin(), busyPin, *loraSpi);
 
+    const LoRaPreset &preset = loraPresets[loraPreset];
     int state = RADIOLIB_ERR_NONE;
     if (loraRadioVariant == LoRaRadioVariant::SX1276) {
         lora1276 = new SX1276(loraModule);
         state = lora1276->begin(bandMHz);
         if (state == RADIOLIB_ERR_NONE) { lora1276->setDio0Action(onLoraPacket, CHANGE); }
-        if (state == RADIOLIB_ERR_NONE) state = lora1276->setSpreadingFactor(spreadingFactor);
-        if (state == RADIOLIB_ERR_NONE) state = lora1276->setBandwidth(SignalBandwidth / 1000.0);
-        if (state == RADIOLIB_ERR_NONE) state = lora1276->setCodingRate(codingRateDenominator);
-        if (state == RADIOLIB_ERR_NONE) state = lora1276->setPreambleLength(preambleLength);
+        if (state == RADIOLIB_ERR_NONE) state = lora1276->setSpreadingFactor(preset.spreadingFactor);
+        if (state == RADIOLIB_ERR_NONE) state = lora1276->setBandwidth(preset.bandwidthKhz);
+        if (state == RADIOLIB_ERR_NONE) state = lora1276->setCodingRate(preset.codingRate);
+        if (state == RADIOLIB_ERR_NONE) state = lora1276->setPreambleLength(preset.preamble);
+        if (state == RADIOLIB_ERR_NONE) state = lora1276->setSyncWord(preset.syncWord);
         if (state == RADIOLIB_ERR_NONE) state = lora1276->startReceive();
     } else {
         lora1262 = new SX1262(loraModule);
         state = lora1262->begin(bandMHz);
         if (state == RADIOLIB_ERR_NONE) { lora1262->setDio1Action(onLoraPacket); }
-        if (state == RADIOLIB_ERR_NONE) state = lora1262->setSpreadingFactor(spreadingFactor);
-        if (state == RADIOLIB_ERR_NONE) state = lora1262->setBandwidth(SignalBandwidth / 1000.0);
-        if (state == RADIOLIB_ERR_NONE) state = lora1262->setCodingRate(codingRateDenominator);
-        if (state == RADIOLIB_ERR_NONE) state = lora1262->setPreambleLength(preambleLength);
+        if (state == RADIOLIB_ERR_NONE) state = lora1262->setSpreadingFactor(preset.spreadingFactor);
+        if (state == RADIOLIB_ERR_NONE) state = lora1262->setBandwidth(preset.bandwidthKhz);
+        if (state == RADIOLIB_ERR_NONE) state = lora1262->setCodingRate(preset.codingRate);
+        if (state == RADIOLIB_ERR_NONE) state = lora1262->setPreambleLength(preset.preamble);
+        if (state == RADIOLIB_ERR_NONE) state = lora1262->setSyncWord(preset.syncWord);
         if (state == RADIOLIB_ERR_NONE) state = lora1262->startReceive();
     }
 
@@ -183,7 +200,7 @@ void reciveMessage() {
                     ? lora1262->readData(incoming)
                     : (lora1276 ? lora1276->readData(incoming) : -1);
     if (state == RADIOLIB_ERR_NONE) {
-        rcvmsg = incoming;
+        rcvmsg = loraPresets[loraPreset].zeroProtocol ? lora_zero::decode(incoming) : incoming;
         Serial.println("Recived:" + rcvmsg);
         File file = LittleFS.open("/chats.txt", "a");
         file.println(rcvmsg);
@@ -256,12 +273,26 @@ void sendmsg() {
         update = true;
         return;
     }
-    msg = keyboard(msg, 256, "Message:");
-    if (msg == "\x1B") return;
-    msg = String(displayName) + ": " + msg;
-    if (msg == "") return;
+    const bool zeroProtocol = loraPresets[loraPreset].zeroProtocol;
+    msg = keyboard(msg, zeroProtocol ? lora_zero::MAX_TEXT : 256, "Message:");
+    if (msg == "\x1B" || msg == "") {
+        msg = "";
+        update = true;
+        return;
+    }
+    if (zeroProtocol && msg.length() > lora_zero::MAX_TEXT) {
+        displayError("Message too long");
+        update = true;
+        return;
+    }
+    const String sender = zeroProtocol ? lora_zero::cleanNick(displayName) : displayName;
+    const String text = msg;
+    msg = sender + ": " + text;
+    String payload = msg;
+    if (zeroProtocol) payload = lora_zero::encode(sender, text);
     Serial.println(msg);
-    if (!sendLoraMessage(msg)) {
+    if (!sendLoraMessage(payload)) {
+        msg = "";
         update = true;
         return;
     }
@@ -399,6 +430,8 @@ void lorachat() {
     displayName = doc["LoRa_Name"].as<String>();
     double BAND = doc["LoRa_Frequency"].as<String>().toDouble();
     file.close();
+    loraPreset = doc["LoRa_Preset"] | 0;
+    if (loraPreset < 0 || loraPreset >= loraPresetCount) loraPreset = 0;
     selectRadioVariant(doc);
     float bandMHz = (BAND > 1000) ? BAND / 1000000.0f : BAND;
     if (bandMHz <= 0) {
@@ -414,7 +447,7 @@ void lorachat() {
         " CS:" + String(bruceConfigPins.LoRa_bus.cs) + " RST:" + String(getLoraResetPin()) +
         " IRQ:" + String(getLoraIrqPin()) + "BAND: " + String(bandMHz) +
         "MHz Radio: " + ((loraRadioVariant == LoRaRadioVariant::SX1262) ? "SX1262" : "SX1276") +
-        " DisplayName:  " + displayName
+        " Preset: " + loraPresets[loraPreset].name + " DisplayName:  " + displayName
     );
 
     if (!startLoraRadio(bandMHz)) {
@@ -443,6 +476,35 @@ void changeusername() {
     file.close();
 }
 
+void chpreset() {
+    JsonDocument doc;
+    File file = LittleFS.open("/lora_settings.json", "r");
+    if (file) {
+        deserializeJson(doc, file);
+        file.close();
+    }
+
+    int current = doc["LoRa_Preset"] | 0;
+    if (current < 0 || current >= loraPresetCount) current = 0;
+    std::vector<Option> presetOptions;
+    for (int i = 0; i < loraPresetCount; ++i) presetOptions.push_back({loraPresets[i].name, []() {}});
+    int selected = loopOptions(presetOptions, MENU_TYPE_SUBMENU, "LoRa Preset", current);
+    if (selected < 0 || selected >= loraPresetCount) return;
+
+    doc["LoRa_Preset"] = selected;
+    if (loraPresets[selected].zeroProtocol) {
+        doc["LoRa_Frequency"] = "904750000.00"; // BR_902 in the CardputerZero app
+        doc["LoRa_Radio"] = "SX1262";
+    }
+    if (!doc["LoRa_Frequency"].is<const char *>()) doc["LoRa_Frequency"] = "434500000.00";
+    if (!doc["LoRa_Radio"].is<const char *>()) doc["LoRa_Radio"] = "SX1276";
+    if (!doc["LoRa_Name"].is<const char *>()) doc["LoRa_Name"] = "BruceTest";
+
+    file = LittleFS.open("/lora_settings.json", "w");
+    serializeJson(doc, file);
+    file.close();
+}
+
 void chfreq() {
     tft.fillScreen(TFT_BLACK);
     char buf[15];
diff --git a/src/modules/lora/LoRaZeroProtocol.h b/src/modules/lora/LoRaZeroProtocol.h
new file mode 100644
index 0000000..48f0dc0
--- /dev/null
+++ b/src/modules/lora/LoRaZeroProtocol.h
@@ -0,0 +1,57 @@
+#ifndef __LORA_ZERO_PROTOCOL_H__
+#define __LORA_ZERO_PROTOCOL_H__
+#include <Arduino.h>
+
+// Message format of the CardputerZero stock LoRa app (Cap-LoRa-1262):
+//   [0x80 | nickname length][nickname][optional 0x1D + 8 hex digits][text]
+namespace lora_zero {
+
+constexpr size_t MAX_PAYLOAD = 127;
+constexpr size_t MAX_NICK = 10;
+constexpr size_t MAX_TEXT = MAX_PAYLOAD - MAX_NICK - 1; // 116 bytes
+constexpr size_t REPLY_REF = 9;
+
+inline bool isPrintable(char c) { return c >= 0x20 && c <= 0x7E; }
+
+// Keeps printable ASCII only, limited to 10 characters.
+inline String cleanNick(const String &name) {
+    String nick;
+    for (size_t i = 0; i < name.length() && nick.length() < MAX_NICK; ++i) {
+        if (isPrintable(name[i])) nick += name[i];
+    }
+    if (nick.length() == 0) nick = "Bruce";
+    return nick;
+}
+
+inline String encode(const String &name, const String &text) {
+    const String nick = cleanNick(name);
+    String out;
+    out += static_cast<char>(0x80 | nick.length());
+    out += nick;
+    out += text;
+    return out;
+}
+
+// Returns "nick: text"; anything in another format is returned untouched.
+inline String decode(const String &raw) {
+    if (raw.length() == 0) return raw;
+    const uint8_t marker = static_cast<uint8_t>(raw[0]);
+    const size_t nickLen = marker & 0x7F;
+    if (!(marker & 0x80) || nickLen == 0 || nickLen > MAX_NICK || raw.length() <= 1 + nickLen) return raw;
+    for (size_t i = 1; i <= nickLen; ++i) {
+        if (!isPrintable(raw[i])) return raw;
+    }
+    size_t start = 1 + nickLen;
+    if (raw.length() > start + REPLY_REF && raw[start] == 0x1D) {
+        bool isReply = true;
+        for (size_t i = 1; i < REPLY_REF; ++i) {
+            const char c = raw[start + i];
+            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) isReply = false;
+        }
+        if (isReply) start += REPLY_REF;
+    }
+    return raw.substring(1, 1 + nickLen) + ": " + raw.substring(start);
+}
+
+} // namespace lora_zero
+#endif
```
