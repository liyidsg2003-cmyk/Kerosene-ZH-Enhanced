// Kerosene - UTF-16 / IME text input queue (pure logic, unit tested offline).
// Guards the text box against surrogate pairs split across frames, IME result + WM_CHAR duplicates, and
// keeps timestamps so keys and message characters can be merged in arrival order.
#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace textqueue {

inline std::string utf8FromCodePoint(uint32_t cp) {
    char buf[8] = {};
    int n = 0;
    if (cp < 0x80) { buf[0] = char(cp); n = 1; }
    else if (cp < 0x800) { buf[0] = char(0xC0 | (cp >> 6)); buf[1] = char(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) { buf[0] = char(0xE0 | (cp >> 12)); buf[1] = char(0x80 | ((cp >> 6) & 0x3F)); buf[2] = char(0x80 | (cp & 0x3F)); n = 3; }
    else { buf[0] = char(0xF0 | (cp >> 18)); buf[1] = char(0x80 | ((cp >> 12) & 0x3F)); buf[2] = char(0x80 | ((cp >> 6) & 0x3F)); buf[3] = char(0x80 | (cp & 0x3F)); n = 4; }
    return std::string(buf, size_t(n));
}

struct CharEvent {
    std::string text;       // UTF-8
    uint64_t at = 0;        // message time (ms)
    uint32_t scan = 0;      // keyboard scan code when known (WM_CHAR lParam bits 16..23), else 0
    bool ime = false;       // from WM_IME_CHAR / WM_IME_COMPOSITION
    uint64_t seq = 0;       // arrival sequence (window thread), 0 when unknown
};

class Utf16Queue {
public:
    // Push raw UTF-16 code units (WM_CHAR / WM_IME_CHAR / IME result) with their message time and scan code.
    void pushUnits(const uint16_t* u, size_t n, uint64_t at, uint32_t scan = 0, bool ime = false) {
        if (!u || !n) return;
        for (size_t i = 0; i < n; ++i) pushUnit(u[i], at, scan, ime);
    }
    void pushUnit(uint16_t u, uint64_t at = 0, uint32_t scan = 0, bool ime = false) {
        if (u < 0x20u || u == 0x7Fu) return;   // control characters are handled as keys
        if (pendingHigh_ != 0 && !(u >= 0xDC00u && u <= 0xDFFFu)) {
            // the previous high surrogate had no matching low half: drop it, start fresh
            pendingHigh_ = 0;
        }
        if (pendingHigh_ != 0 && u >= 0xDC00u && u <= 0xDFFFu) {
            const uint32_t cp = 0x10000u + ((uint32_t(pendingHigh_) - 0xD800u) << 10) + (uint32_t(u) - 0xDC00u);
            pendingHigh_ = 0;
            events_.push_back({utf8FromCodePoint(cp), at, scan, ime});
            if (events_.size() > 1024) events_.pop_front();
            return;
        }
        if (u >= 0xD800u && u <= 0xDBFFu) { pendingHigh_ = u; return; }   // wait for the low half
        if (u >= 0xDC00u && u <= 0xDFFFu) return;                          // lone low surrogate: drop
        events_.push_back({utf8FromCodePoint(u), at, scan, ime});
        if (events_.size() > 1024) events_.pop_front();
    }
    // Push a whole code point; non-BMP is stored atomically as a pair (never split across pushes).
    void pushCodepoint(uint32_t cp, uint64_t at = 0, uint32_t scan = 0, bool ime = false) {
        if (cp < 0x20u || cp == 0x7Fu || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) return;
        if (cp <= 0xFFFFu) return pushUnit(uint16_t(cp), at, scan, ime);
        const uint32_t v = cp - 0x10000u;
        const uint16_t hi = uint16_t(0xD800u + (v >> 10)), lo = uint16_t(0xDC00u + (v & 0x3FFu));
        pendingHigh_ = 0;
        pushUnit(hi, at, scan, ime);
        pushUnit(lo, at, scan, ime);   // pendingHigh_ resolves on this same call
    }
    void pushText(const std::wstring& w, uint64_t at = 0, uint32_t scan = 0, bool ime = true) {
        for (wchar_t c : w) pushUnit(uint16_t(c), at, scan, ime);
    }
    // Take all complete characters in order; an unpaired trailing high surrogate stays for the next call.
    std::deque<CharEvent> take() {
        std::deque<CharEvent> out = std::move(events_);
        events_.clear();
        return out;
    }
    // Flush a pending high surrogate at end of input (dropped: never emit CESU-8).
    void flush() { pendingHigh_ = 0; }
    void clear() { events_.clear(); pendingHigh_ = 0; }
    uint16_t pendingHigh() const { return pendingHigh_; }
    size_t size() const { return events_.size(); }

    // IME result dedupe: WM_IME_COMPOSITION(GCS_RESULTSTR) and WM_IME_CHAR may deliver the same text.
    void addImeResult(const std::string& text, uint64_t at) {
        imeResults_.push_back({text, at});
        if (imeResults_.size() > 32) imeResults_.pop_front();
    }
    // True when a WM_CHAR/WM_IME_CHAR text echoes the next part of a recent IME result and arrives within the
    // dedupe window.  The matched prefix is CONSUMED from the stored result, so a multi-character result
    // followed by per-character WM_IME_CHAR echoes ("ni hao" -> "你" then "好") is deduped character by character.
    bool isDuplicate(const std::string& text, uint64_t at, uint64_t windowMs = 120) {
        if (text.empty()) return false;
        for (auto& r : imeResults_) {
            if (at >= r.at && at - r.at <= windowMs && r.text.size() >= text.size() &&
                r.text.compare(0, text.size(), text) == 0) {
                r.text.erase(0, text.size());
                return true;
            }
        }
        return false;
    }
    void pruneImeResults(uint64_t now, uint64_t windowMs = 500) {
        while (!imeResults_.empty() && now >= imeResults_.front().at && now - imeResults_.front().at > windowMs)
            imeResults_.pop_front();
    }
    void clearImeResults() { imeResults_.clear(); }

private:
    std::deque<CharEvent> events_;
    uint16_t pendingHigh_ = 0;
    struct ImeResult { std::string text; uint64_t at; };
    std::deque<ImeResult> imeResults_;
};

// Window message time (GetMessageTime, ms tick clock) is only trusted for the current press when it was seen
// within a short window of now; older values belong to an earlier press and must not override the press time.
inline bool freshMessageTime(uint32_t nowTick, uint32_t msgTime, uint32_t windowMs = 250) {
    return msgTime != 0 && uint32_t(nowTick - msgTime) <= windowMs;
}

struct KeyEvent {
    int vk = 0;
    uint64_t at = 0;
    uint32_t scan = 0;
};

// Merge key presses and message characters in arrival order: by time, keys before chars at the same ms
// (a key produces its WM_CHAR in the same millisecond).  Tests use this to verify Backspace+char order etc.
struct Step { bool isKey = false; size_t index = 0; };
inline std::vector<Step> orderInput(const std::vector<KeyEvent>& keys, const std::deque<CharEvent>& chars) {
    std::vector<Step> out;
    size_t ki = 0, ci = 0;
    while (ki < keys.size() || ci < chars.size()) {
        const bool takeKey = ki < keys.size() && (ci >= chars.size() || keys[ki].at <= chars[ci].at);
        if (takeKey) out.push_back({true, ki++});
        else out.push_back({false, ci++});
    }
    return out;
}

// True when a key press and a message character belong to the same physical key: matching scan code (when both
// known), or same text within a small time window when scan codes are unavailable.
inline bool sameCharText(const std::string& a, const std::string& b) {
    if (a == b) return true;
    // Caps Lock: keyToText does not read it while WM_CHAR does, so 'a' and 'A' can be the same physical key.
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        unsigned char x = static_cast<unsigned char>(a[i]), y = static_cast<unsigned char>(b[i]);
        if (x >= 'A' && x <= 'Z') x = static_cast<unsigned char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<unsigned char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}
inline bool samePhysicalKey(const KeyEvent& key, const std::string& keyText, uint32_t charScan,
                            const std::string& charText, uint64_t charAt) {
    if (!sameCharText(keyText, charText)) return false;
    if (key.scan && charScan) return key.scan == charScan;   // scan code identifies the physical key
    return key.at <= charAt + 3 && charAt <= key.at + 3;
}

// Cross-frame pairing: a key inserted by the key path this frame can be followed by its WM_CHAR next frame.
// Remember the last key's text/scan/time; an incoming char matching it within 60 ms is the same key and dropped.
struct PendingKey { bool active = false; uint32_t scan = 0; std::string text; uint64_t at = 0; };
inline bool consumePendingEcho(PendingKey& p, uint32_t charScan, const std::string& charText, uint64_t charAt,
                               uint64_t windowMs = 60) {
    if (!p.active) return false;
    if (charAt > p.at + windowMs) { p.active = false; return false; }
    if (!sameCharText(p.text, charText)) return false;
    if (p.scan && charScan && p.scan != charScan) return false;
    p.active = false;
    return true;
}

// ---- frame-level input planning (pure, unit tested) ----
struct KeyPress {
    int vk = 0;
    uint64_t at = 0;
    uint32_t scan = 0;
    bool ctrl = false, alt = false, shift = false;
    std::string text;       // the text this key would type via keyToText/charFor (empty when unknown / editing)
    bool editing = false;   // Backspace, Delete, arrows, Home/End, Enter, Esc, modifiers, Ctrl shortcuts
    bool repeatable = true;
};
struct FrameAction {
    enum Kind { Key, Char } kind = Char;
    size_t index = 0;       // index into keys or chars
    bool suppress = false;  // true: drop this action (duplicate of the same physical key already delivered by message)
};
// Merge keys and message characters in arrival order; a key at the same ms goes first.  A key's character path is
// suppressed ONLY when the same physical key already delivered a message character (same text, same scan or
// within a tiny time window).  Editing keys, modifiers and Ctrl shortcuts are never suppressed.  Characters are
// never deduped by value here (repeated 'aa' stay), only IME echo duplicates already present in the queue are
// handled by Utf16Queue::isDuplicate when the caller processes the character.
inline std::vector<FrameAction> planInputFrame(const std::vector<KeyPress>& keys, const std::deque<CharEvent>& chars) {
    std::vector<FrameAction> out;
    size_t ki = 0, ci = 0;
    while (ki < keys.size() || ci < chars.size()) {
        const bool takeKey = ki < keys.size() && (ci >= chars.size() || keys[ki].at <= chars[ci].at);
        if (takeKey) {
            const KeyPress& k = keys[ki];
            bool suppress = false;
            if (!k.editing && !k.text.empty()) {
                for (const CharEvent& ev : chars)
                    if (samePhysicalKey({k.vk, k.at, k.scan}, k.text, ev.scan, ev.text, ev.at)) { suppress = true; break; }
            }
            out.push_back({FrameAction::Key, ki, suppress});
            ++ki;
        } else {
            out.push_back({FrameAction::Char, ci, false});
            ++ci;
        }
    }
    return out;
}

}  // namespace textqueue
