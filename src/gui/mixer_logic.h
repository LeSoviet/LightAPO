#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

// Mixer rules without Windows calls, so they can be tested.

// Fader travel (0..1) maps 1:1 to the Windows volume scalar, matching the
// 0..100% value shown by the Windows volume mixer.
inline float fader_to_volume(float pos)
{
    return std::max(0.0f, std::min(1.0f, pos));
}

inline float volume_to_fader(float volume)
{
    return std::max(0.0f, std::min(1.0f, volume));
}

// Stereo balance: -1 = left, 0 = center, 1 = right. The favored side stays at full level.
inline void pan_to_gains(float pan, float* left, float* right)
{
    pan = std::max(-1.0f, std::min(1.0f, pan));
    *left = pan > 0.0f ? 1.0f - pan : 1.0f;
    *right = pan < 0.0f ? 1.0f + pan : 1.0f;
}

inline float gains_to_pan(float left, float right)
{
    const float top = std::max(left, right);
    if (top <= 0.0f || std::fabs(left - right) < 0.0005f)
        return 0.0f;
    return right > left ? 1.0f - left / top : right / top - 1.0f;
}

// Preset files store apps by lower-case executable file name (or "system") so
// presets stay portable and do not embed local paths.
inline std::wstring preset_app_name(const std::wstring& key)
{
    if (key == L"system")
        return key;
    size_t slash = key.find_last_of(L"\\/");
    std::wstring base = slash == std::wstring::npos ? key : key.substr(slash + 1);
    for (wchar_t& c : base) {
        if (c >= L'A' && c <= L'Z')
            c = (wchar_t)(c - L'A' + L'a');
    }
    return base;
}

// Windows has no solo, so soloing mutes the other apps. Windows also remembers each
// app's mute after it closes. "held" lists the apps muted by solo and not by the user:
// it is saved to disk so they can always be unmuted later, even after a crash.
class SoloState {
public:
    typedef std::set<std::wstring> Keys;

    void set_held(const Keys& keys) { held_ = keys; }
    const Keys& held() const { return held_; }
    bool any_solo() const { return !solo_.empty(); }
    bool soloed(const std::wstring& key) const { return solo_.count(key) != 0; }

    bool user_muted(const std::wstring& key) const
    {
        std::map<std::wstring, bool>::const_iterator it = user_.find(key);
        return it != user_.end() && it->second;
    }

    // Reports the mute state Windows has for an app.
    void observe(const std::wstring& key, bool muted)
    {
        if (solo_.empty() || !user_.count(key))
            user_[key] = muted && !held_.count(key);
    }

    void set_user_mute(const std::wstring& key, bool muted) { user_[key] = muted; }

    // Plain click: solo only this app, or clear it if it was the only one.
    // Additive (Ctrl+click): add or remove this app.
    void click(const std::wstring& key, bool additive)
    {
        const bool was = soloed(key);
        if (additive) {
            if (was) solo_.erase(key); else solo_.insert(key);
            return;
        }
        const bool only = was && solo_.size() == 1;
        solo_.clear();
        if (!only)
            solo_.insert(key);
    }

    void clear() { solo_.clear(); }

    // Closed apps leave the solo group, so they cannot keep everything else silent.
    void keep_only(const Keys& present)
    {
        for (Keys::iterator it = solo_.begin(); it != solo_.end();)
            it = present.count(*it) ? std::next(it) : solo_.erase(it);
        for (std::map<std::wstring, bool>::iterator it = user_.begin(); it != user_.end();)
            it = present.count(it->first) ? std::next(it) : user_.erase(it);
    }

    bool should_mute(const std::wstring& key) const
    {
        return user_muted(key) || (!solo_.empty() && !soloed(key));
    }

    // Updates held for the apps that are present; closed apps stay listed.
    void update_held(const Keys& present)
    {
        for (const std::wstring& key : present) {
            if (should_mute(key) && !user_muted(key))
                held_.insert(key);
            else
                held_.erase(key);
        }
    }

private:
    Keys solo_;
    Keys held_;
    std::map<std::wstring, bool> user_;
};
