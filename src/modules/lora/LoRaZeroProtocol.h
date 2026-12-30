#ifndef __LORA_ZERO_PROTOCOL_H__
#define __LORA_ZERO_PROTOCOL_H__
#include <Arduino.h>

// Message format of the CardputerZero stock LoRa app (Cap-LoRa-1262):
//   [0x80 | nickname length][nickname][optional 0x1D + 8 hex digits][text]
namespace lora_zero {

constexpr size_t MAX_PAYLOAD = 127;
constexpr size_t MAX_NICK = 10;
constexpr size_t MAX_TEXT = MAX_PAYLOAD - MAX_NICK - 1; // 116 bytes
constexpr size_t REPLY_REF = 9;

inline bool isPrintable(char c) { return c >= 0x20 && c <= 0x7E; }

// Keeps printable ASCII only, limited to 10 characters.
inline String cleanNick(const String &name) {
    String nick;
    for (size_t i = 0; i < name.length() && nick.length() < MAX_NICK; ++i) {
        if (isPrintable(name[i])) nick += name[i];
    }
    if (nick.length() == 0) nick = "Bruce";
    return nick;
}

inline String encode(const String &name, const String &text) {
    const String nick = cleanNick(name);
    String out;
    out += static_cast<char>(0x80 | nick.length());
    out += nick;
    out += text;
    return out;
}

// Returns "nick: text"; anything in another format is returned untouched.
inline String decode(const String &raw) {
    if (raw.length() == 0) return raw;
    const uint8_t marker = static_cast<uint8_t>(raw[0]);
    const size_t nickLen = marker & 0x7F;
    if (!(marker & 0x80) || nickLen == 0 || nickLen > MAX_NICK || raw.length() <= 1 + nickLen) return raw;
    for (size_t i = 1; i <= nickLen; ++i) {
        if (!isPrintable(raw[i])) return raw;
    }
    size_t start = 1 + nickLen;
    if (raw.length() > start + REPLY_REF && raw[start] == 0x1D) {
        bool isReply = true;
        for (size_t i = 1; i < REPLY_REF; ++i) {
            const char c = raw[start + i];
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) isReply = false;
        }
        if (isReply) start += REPLY_REF;
    }
    return raw.substring(1, 1 + nickLen) + ": " + raw.substring(start);
}

} // namespace lora_zero
#endif
