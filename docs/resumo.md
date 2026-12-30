# Resumo do Trabalho — Bruce Custom (M5Stack Cardputer-Adv)

**Repo remoto:** `jomar` → `https://github.com/JoaoSantosBH/capCC1101-m5stack.git`
**Binário gerado:** `BruceCustomJomar.jomar` → renomear para `.bin` ao copiar para o SD
**Compilar:** `pio run -e m5stack-cardputer` dentro de `BruceCustom/bruce/`

## Branches

| Branch | O que é |
|---|---|
| `cap-cc1101` | Branch principal — base de todas as features |
| `adv3in1` | Branch do profile ADV 3in1 (JosephCGS) — derivada de `cap-cc1101` |

**Hardware alvo:** M5Stack Cardputer-Adv com teclado TCA8418, codec ES8311, amplificador NS4168.

---

## 1. Perfis de Hardware (HW Profiles)

Sistema de 5 perfis persistidos em NVS (`Preferences`), sobrevivendo a reboot e reflash:

| # | Nome | Estado |
|---|------|--------|
| 0 | Cap CC1101 (M5-U219) | Validado — CC1101 + NFC ST25R3916 |
| 1 | Cap LoRa SX1262 | Beta — pinos RST/BUSY a validar |
| 2 | Stock/Shield terceiros | Validado |
| 3 | Grove GPS v1.1 | Validado — MAX2659, G1/G2 |
| 4 | ADV 3in1 (JosephCGS) | Validado — CC1101+LoRa+NRF24 |

Menu `Profile` adicionado ao topo do menu principal. Mudar para/de ADV 3in1 requer reboot automático (G8/G9 multiplexing configurado ao boot).

---

## 2. Problema Original Resolvido — Cap CC1101

O módulo não era reconhecido por duas razões:

- **Pinagem errada**: Bruce usava CS=13, GDO0=5 (shield de terceiros). O Cap CC1101 usa CS=G5, GDO0=G15, e G13 é o RF_SW0 (chave de banda).
- **Band switch ausente**: O módulo tem chaves RF do tipo SP3T para multiplexar 315/433/868/915 MHz via RF_SW0=G13 e RF_SW1=GDO2 do CC1101.

**Solução:** função `capCC1101SetBand(float freq)` em `src/modules/rf/rf_utils.cpp`, chamada automaticamente dentro de `setMHZ()`. Controla RF_SW0 via GPIO e RF_SW1 via registo `IOCFG2` do CC1101.

```
Banda      RF_SW0   RF_SW1
315 MHz    LOW      LOW
433 MHz    LOW      HIGH
868/915    HIGH     HIGH
```

---

## 3. NFC ST25R3916

O driver já existia no Bruce (`src/modules/rfid/ST25R3916.cpp`, 3342 linhas) com suporte a NFC-A/B/V/F, MIFARE Classic, emulação NDEF e ISO-DEP. Activado com 6 linhas em `applyHWProfile(HW_CAP_CC1101)`:

- CS = G6, IRQ = G4
- SPI compartilhado: SCK=G40, MOSI=G14, MISO=G39
- O menu RFID reconhece automaticamente e mostra `(ST25R-SPI)`

---

## 4. ADV 3in1 — G8/G9 Multiplexing

### Problema
No board JosephCGS ADV, G8/G9 são partilhados entre:
- TCA8418 (teclado) — I2C SDA=G8, SCL=G9
- ES8311 (codec de áudio) — também usa Wire1 em G8/G9
- NRF24 — CE=G8, SS=G9

### Solução Final — Reference Counting
G8/G9 ficam em OUTPUT por defeito após o boot. Cada acesso Wire1 usa uma janela breve com reference counting (`i2c_window_depth`). O contador evita que chamadas aninhadas (ex: `uiBeep→codec` dentro do `InputHandler`) terminem Wire1 prematuramente.

Foram necessárias 4 tentativas até chegar a esta solução:
1. Tentativas 1-3: `Wire1.end()` sem guard no ES8311 → crash ao abrir WiFi
2. Tentativa 4: flag `adv_keyboard_released` bloqueava `InputHandler` → Esc não funcionava no spectrum scan
3. **Solução final**: reference counting, sem flag de bloqueio (single-threaded, sem concorrência real)

---

## 5. Funcionalidades Adicionadas

### WiFi do SD Card
Ficheiro `/wifi.conf` na raiz do SD com pares `ssid/password`. Tentado automaticamente antes de pedir password pelo teclado.

### Defaults do SD Card
Ficheiro `/defaults.conf` na raiz do SD. Aplicado uma vez no boot, após carregar o config principal. Persiste no LittleFS. Suporta: `soundVolume`, `bright`, `dimmerSet`, `priColor`, `bgColor`, `ledColor`.

### Defaults Compilados Alterados

| Propriedade | Original | Custom |
|---|---|---|
| `soundVolume` | 100 | **50** |
| `bright` | 100 | **50** |
| `ledColor` | roxo (0x960064) | **laranja (0xFF6600)** |
| `priColor` (UI) | 0xA80F | **laranja RGB565 (0xFD20)** |
| LoRa chat name | BruceTest | **JomarOLider** |

### Som de Tecla (UI Click)
Task FreeRTOS dedicada (`uiBeepTask`) em `src/modules/others/audio.cpp`:
- `AudioOutputI2S` criado uma vez, nunca destruído entre beeps
- Primeiro beep após boot: 420ms de warmup
- Waveform de sino real: `v(t) = [sin(2π·f·t) + 0.25·sin(2π·f·2.756·t)] · e^(-9t)`
- Dispara no handler de keypress do TCA8418

---

## 6. Fixes

| Bug | Ficheiro | Fix |
|-----|----------|-----|
| GPS sai imediatamente (phantom Esc) | `gps_tracker.cpp`, `wardriving.cpp` | `vTaskDelay(300ms)` + `EscPress = false` após `GPSserial.begin()` — esvazia FIFO do TCA8418 |
| SD Card falha após M5Launcher | `sd_functions.cpp` | `SD.end() + sdcardSPI.end()` antes de montar + reset GPIO matrix |
| NRF24 conflito SPI com CC1101 | `nrf_common.cpp` | Deasserta CC1101 CS=HIGH no início de `nrf_start()` |
| ES8311 re-inicialização desnecessária | `interface.cpp` | Cache `static bool codecInitialized` em `_setup_codec_speaker()` |
| Reset ao abrir SD de 8GB | `sd_functions.cpp` | Yield temporal a cada 100ms em vez de por iterações (evita TWDT) |

---

## 6. LoRa — CardputerZero Preset ✅ (adv3in1, 2024-12-30)

Permite que o Bruce no profile ADV 3in1 comunique via chat LoRa com o app nativo do CardputerZero.

**Problema:** os dois rádios (ambos SX1262) usavam configurações incompatíveis:

| Parâmetro | Bruce | CardputerZero |
|---|---|---|
| Frequência | 434,5 MHz | 904,75 MHz |
| SF | 9 | 12 |
| BW | 31,25 kHz | 125 kHz |
| Coding rate | 4/8 | 4/5 |
| Preâmbulo | 8 | 20 |
| Sync word | `0x12` | `0x34` |
| Formato mensagem | `nome: texto` | `[0x80\|nicklen][nick][texto]` |

**Solução:** sistema de presets em **LoRa → Change Preset** (Bruce / CardputerZero), persistido em `/lora_settings.json` como `LoRa_Preset`. Ao escolher CardputerZero, grava automaticamente 904,75 MHz e SX1262.

**Para usar:**
1. No Zero: app LoRa 1.0.3+, região BR_902
2. No Adv: profile ADV 3in1 → LoRa → Change Preset → CardputerZero → Chat → SX1262

**Limites conhecidos:**
- Nome cortado a 10 chars, sem acentos no preset CardputerZero
- Voltar ao preset Bruce não restaura a frequência antiga (ajustar em Change Frequency)
- Latência: ~1,5 s por mensagem curta, ~5,3 s para 127 bytes

---

## 7. Mapa de Ficheiros Modificados

| Ficheiro | Branch | O que muda |
|---|---|---|
| `boards/m5stack-cardputer/hw_profiles.h` | ambas | Enum HWProfile (5 perfis) |
| `boards/m5stack-cardputer/interface.cpp` | ambas | `applyHWProfile()`, G8/G9 mux, codec cache, uiBeep |
| `boards/m5stack-cardputer/m5stack-cardputer.ini` | cap-cc1101 | Build flags, pin defines |
| `include/interface.h` | adv3in1 | `adv_flush/release/restore` |
| `src/core/menu_items/HWProfileMenu.cpp` | ambas | Menu perfis (5 entradas + reboot ADV) |
| `src/core/menu_items/LoRaMenu.h` | adv3in1 | Declara `chpreset()` |
| `src/core/menu_items/LoRaMenu.cpp` | adv3in1 | Item "Change Preset" |
| `src/core/menu_items/NRF24.cpp` | adv3in1 | `nrfRun()` wrapper |
| `src/modules/lora/LoRaRF.cpp` | adv3in1 | Presets, sync word, encode/decode, `chpreset()` |
| `src/modules/lora/LoRaZeroProtocol.h` | adv3in1 | Protocolo CardputerZero (ficheiro novo) |
| `src/modules/NRF24/nrf_common.cpp` | ambas | Deasserta CC1101 CS antes de init |
| `src/modules/rf/rf_utils.cpp` | cap-cc1101 | `isCapCC1101()` + `capCC1101SetBand()` |
| `src/core/wifi/wifi_common.cpp` | cap-cc1101 | `wifiPasswordFromSD()` |
| `src/core/config.h` | cap-cc1101 | Defaults: volume=50, bright=50, ledColor laranja |
| `src/core/theme.h` | cap-cc1101 | `DEFAULT_PRICOLOR` laranja (0xFD20) |
| `src/modules/others/audio.cpp` | cap-cc1101 | `uiBeepTask`, bell waveform |
| `src/core/sd_functions.cpp` | cap-cc1101 | Yield temporal, fix M5Launcher, defaults SD |
| `src/modules/gps/gps_tracker.cpp` | cap-cc1101 | Fix phantom Esc |
| `src/modules/gps/wardriving.cpp` | cap-cc1101 | Fix phantom Esc |

---

## SD Card — ficheiros de suporte

Pasta `sdcard/` na raiz do repo. Copiar para a raiz do cartão SD conforme necessário.

| Ficheiro | O que é | Git |
|---|---|---|
| `sdcard/wifi.conf.example` | Template de credenciais WiFi — renomear para `wifi.conf` | ✅ tracked |
| `sdcard/wifi.conf` | Credenciais reais | ❌ gitignored |
| `sdcard/defaults.conf` | Preferências de boot (volume, brilho, cores) | ❌ gitignored |
| `sdcard/*.bin` / `*.jomar` | Binários compilados | ❌ gitignored |

Formato do `wifi.conf`:
```
ssid=NOME_DA_REDE
password=PASSWORD
```

Formato do `defaults.conf`:
```
soundVolume=50
bright=60
dimmerSet=30
priColor=FD20
bgColor=0000
ledColor=FF6600
```

---

## Documentação adicional

- `docs/CUSTOMIZACOES.md` — referência detalhada de cada customização
- `docs/CAP_CC1101_CONTEXT.md` — contexto específico do Cap CC1101
- `docs/LORA_BRUCE_CARDPUTERZERO.md` — patch LoRa CardputerZero com checklist de testes
