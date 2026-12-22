#pragma once

#include <string>
#include <vector>

// The app paints its own controls, so Windows cannot see them. Each page describes them
// once in this form, and the keyboard, screen readers and UI tests all use that list.
enum class AccRole { Button, Toggle, Slider, Text };

struct AccControl {
    int id = 0;          // unique across pages
    std::string key;     // stable name for UI tests
    std::string name;    // what a screen reader says
    AccRole role = AccRole::Button;
    int l = 0, t = 0, r = 0, b = 0; // logical pixels in the client area
    bool enabled = true;
    bool on = false;     // Toggle
    double value = 0.0, min = 0.0, max = 0.0, step = 0.0; // Slider
    int group = 0;       // controls of one group share a Tab stop; Left/Right move inside it
};

inline const AccControl* acc_find(const std::vector<AccControl>& controls, int id)
{
    for (const AccControl& c : controls)
        if (c.id == id)
            return &c;
    return nullptr;
}

inline bool acc_focusable(const AccControl& c)
{
    return c.enabled && c.role != AccRole::Text;
}

// Next Tab stop after current (dir 1) or before it (dir -1), wrapping around. 0 if none.
inline int acc_next_stop(const std::vector<AccControl>& controls, int current, int dir)
{
    std::vector<const AccControl*> stops;
    int at = -1;
    for (const AccControl& c : controls) {
        if (!acc_focusable(c))
            continue;
        bool same_group = c.group != 0 && !stops.empty() && stops.back()->group == c.group;
        if (!same_group)
            stops.push_back(&c);
        if (c.id == current)
            at = (int)stops.size() - 1;
    }
    if (stops.empty())
        return 0;
    int count = (int)stops.size();
    if (at < 0)
        return stops[dir > 0 ? 0 : count - 1]->id;
    return stops[(at + dir + count) % count]->id;
}

// Neighbor inside the same group; stays in place at the ends.
inline int acc_next_in_group(const std::vector<AccControl>& controls, int current, int dir)
{
    const AccControl* from = acc_find(controls, current);
    if (!from || from->group == 0)
        return current;
    int previous = current;
    bool passed = false;
    for (const AccControl& c : controls) {
        if (c.group != from->group || !acc_focusable(c))
            continue;
        if (passed)
            return c.id;
        if (c.id == current) {
            if (dir < 0)
                return previous;
            passed = true;
        }
        previous = c.id;
    }
    return current;
}
