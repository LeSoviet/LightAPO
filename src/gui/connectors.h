#pragma once

#include <algorithm>
#include <vector>

// A connector of a sound card. No Windows calls here, so the rules can be tested.

enum ConnectorRole {
    ROLE_LINE_IN = 0,
    ROLE_MICROPHONE = 1,
    ROLE_HEADPHONES = 2,
    ROLE_SPEAKERS = 4,
    ROLE_REAR = 5,
    ROLE_CENTER = 6,
    ROLE_SIDE = 7,
    ROLE_UNKNOWN = 0xFF
};

struct Jack {
    unsigned widget = 0;         // number inside the Realtek chip, 0 when its use cannot change
    bool located = true;         // it is known if it is at the front or at the back
    bool front = false;
    unsigned role = ROLE_UNKNOWN;
    unsigned color = 0;          // as the High Definition Audio standard numbers them, 0 = not known
    bool detects = true;         // it notices when something is plugged in
    bool plugged = false;
    unsigned supported_mask = 0; // roles it accepts, one bit each
};

// "Default device" of a connector in the High Definition Audio standard.
inline unsigned role_from_hda_device(unsigned device)
{
    switch (device) {
    case 0: case 1: return ROLE_SPEAKERS; // line out, speaker
    case 2: return ROLE_HEADPHONES;
    case 8: return ROLE_LINE_IN;
    case 10: return ROLE_MICROPHONE;
    default: return ROLE_UNKNOWN;         // digital outputs, CD, modem
    }
}

// Windows gives a color as 0xRRGGBB. 0 means that the driver does not say it.
inline unsigned hda_color(unsigned rgb)
{
    static const struct { unsigned number, rgb; } kColors[] = {
        { 2, 0x808080 }, { 3, 0x0000FF }, { 4, 0x00FF00 }, { 5, 0xFF0000 }, { 6, 0xFF8000 },
        { 7, 0xFFFF00 }, { 8, 0x800080 }, { 9, 0xFF80C0 }, { 14, 0xFFFFFF }, { 1, 0x000000 },
    };
    if (!rgb)
        return 0;
    unsigned best = 0;
    long least = 0x7FFFFFFF;
    for (const auto& c : kColors) {
        long distance = 0;
        for (int shift = 0; shift <= 16; shift += 8) {
            const long d = (long)((rgb >> shift) & 0xFF) - (long)((c.rgb >> shift) & 0xFF);
            distance += d * d;
        }
        if (distance < least) {
            least = distance;
            best = c.number;
        }
    }
    return best;
}

// Some Realtek drivers do not say where a connector is, but Windows knows it for the ones it uses.
// Pins that Windows does not explain stay without a place.
inline void place_connectors(std::vector<Jack>& pins, const std::vector<Jack>& windows)
{
    // In Realtek chips, MIC2 (0x19) and LINE2 (0x1B) are the ones wired to the front panel.
    const auto usually_front = [](const Jack& p) { return p.widget == 0x19 || p.widget == 0x1B; };
    const auto count = [](const std::vector<Jack>& all, unsigned role) {
        return std::count_if(all.begin(), all.end(), [role](const Jack& c) { return c.role == role; });
    };
    std::vector<Jack> placed = pins;
    for (Jack& pin : placed) {
        if (pin.located)
            continue;
        const auto pins_like = count(pins, pin.role), jacks_like = count(windows, pin.role);
        if (!jacks_like)
            continue;
        for (const Jack& jack : windows) {
            if (jack.role != pin.role || !jack.located)
                continue;
            if ((pins_like == 1 && jacks_like == 1) || jack.front == usually_front(pin)) {
                pin.located = true;
                pin.front = jack.front;
                pin.color = jack.color;
                break;
            }
        }
        // Two connectors for the same use, and Windows shows only one: the other is on the other side.
        if (!pin.located && pins_like == 2 && jacks_like == 1 && windows.end() !=
            std::find_if(windows.begin(), windows.end(), [&](const Jack& j) { return j.role == pin.role && j.located; })) {
            pin.located = true;
            pin.front = usually_front(pin);
        }
    }
    pins = placed;
}
