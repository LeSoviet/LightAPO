#define NOMINMAX
#include "mixer_sessions.h"

#include <algorithm>

#pragma comment(lib, "version.lib")

using Microsoft::WRL::ComPtr;

static const wchar_t* kRegKey = L"Software\\LightAPO";
static const wchar_t* kHeldValue = L"MixerSoloMuted";

static SoloState::Keys load_held()
{
    SoloState::Keys keys;
    DWORD bytes = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kHeldValue, RRF_RT_REG_MULTI_SZ,
                     nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes == 0)
        return keys;
    std::vector<wchar_t> data(bytes / sizeof(wchar_t) + 2, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kHeldValue, RRF_RT_REG_MULTI_SZ,
                     nullptr, data.data(), &bytes) != ERROR_SUCCESS)
        return keys;
    for (const wchar_t* p = data.data(); *p; p += wcslen(p) + 1)
        keys.insert(p);
    return keys;
}

static bool save_held(const SoloState::Keys& keys)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return false;
    std::wstring data;
    for (const std::wstring& k : keys) {
        data += k;
        data.push_back(L'\0');
    }
    data.push_back(L'\0');
    LONG rc = keys.empty()
        ? RegDeleteValueW(key, kHeldValue)
        : RegSetValueExW(key, kHeldValue, 0, REG_MULTI_SZ, (const BYTE*)data.data(),
                         (DWORD)(data.size() * sizeof(wchar_t)));
    RegCloseKey(key);
    return rc == ERROR_SUCCESS || (keys.empty() && rc == ERROR_FILE_NOT_FOUND);
}

static std::wstring process_path(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return std::wstring();
    std::vector<wchar_t> buf(32768);
    DWORD size = (DWORD)buf.size();
    const bool ok = QueryFullProcessImageNameW(process, 0, buf.data(), &size) != 0;
    CloseHandle(process);
    return ok ? std::wstring(buf.data(), size) : std::wstring();
}

static std::wstring app_name(const std::wstring& exe)
{
    DWORD unused = 0;
    DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &unused);
    if (size) {
        std::vector<BYTE> info(size);
        struct Lang { WORD language, codepage; }* lang = nullptr;
        UINT len = 0;
        if (GetFileVersionInfoW(exe.c_str(), 0, size, info.data()) &&
            VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation", (void**)&lang, &len) &&
            len >= sizeof(Lang)) {
            wchar_t query[80];
            swprintf_s(query, L"\\StringFileInfo\\%04x%04x\\FileDescription",
                       lang->language, lang->codepage);
            wchar_t* text = nullptr;
            if (VerQueryValueW(info.data(), query, (void**)&text, &len) && text && *text)
                return text;
        }
    }
    size_t slash = exe.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? exe : exe.substr(slash + 1);
    size_t dot = name.find_last_of(L'.');
    return dot == std::wstring::npos ? name : name.substr(0, dot);
}

static std::wstring lower(std::wstring s)
{
    if (!s.empty())
        CharLowerBuffW(&s[0], (DWORD)s.size());
    return s;
}

static std::string utf8_from_wide(const std::wstring& s)
{
    if (s.empty())
        return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr, nullptr);
    return out;
}

static std::wstring preset_key_from_utf8(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return preset_app_name(out);
}

MixerSessions::MixerSessions()
{
    state_.set_held(load_held());
}

bool MixerSessions::open_device()
{
    if (!enumerator_ &&
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator_))))
        return false;
    ComPtr<IMMDevice> device;
    LPWSTR raw = nullptr;
    std::wstring id;
    if (SUCCEEDED(enumerator_->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
        SUCCEEDED(device->GetId(&raw)) && raw) {
        id = raw;
        CoTaskMemFree(raw);
    }
    if (id == device_id_ && manager_)
        return true;

    // Give back the sound of the apps on the previous device before leaving it.
    if (!sessions_.empty() && state_.any_solo()) {
        state_.clear();
        apply_mutes();
    }
    sessions_.clear();
    manager_.Reset();
    endpoint_.Reset();
    device_id_ = id;
    if (!device)
        return false;
    device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                     (void**)endpoint_.GetAddressOf());
    return SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                      (void**)manager_.GetAddressOf()));
}

SoloState::Keys MixerSessions::present() const
{
    SoloState::Keys keys;
    for (const Session& s : sessions_)
        keys.insert(s.key);
    return keys;
}

void MixerSessions::refresh()
{
    if (!open_device()) {
        sessions_.clear();
        tracks_.clear();
        return;
    }
    if (pending_master_ && endpoint_) {
        endpoint_->SetMasterVolumeLevelScalar(pending_master_volume_, nullptr);
        pending_master_ = false;
    }
    ComPtr<IAudioSessionEnumerator> list;
    int count = 0;
    if (FAILED(manager_->GetSessionEnumerator(&list)) || FAILED(list->GetCount(&count)))
        return;

    std::vector<Session> found;
    std::vector<MixerTrack> tracks;
    SoloState::Keys muted, keys;
    for (int i = 0; i < count; i++) {
        ComPtr<IAudioSessionControl> control;
        ComPtr<IAudioSessionControl2> control2;
        AudioSessionState session_state = AudioSessionStateExpired;
        if (FAILED(list->GetSession(i, &control)) || FAILED(control.As(&control2)) ||
            FAILED(control->GetState(&session_state)) ||
            session_state == AudioSessionStateExpired)
            continue;
        Session s;
        if (FAILED(control.As(&s.volume)))
            continue;
        control.As(&s.channels);
        control.As(&s.meter);

        std::wstring exe;
        if (control2->IsSystemSoundsSession() == S_OK) {
            s.key = L"system";
        } else {
            DWORD pid = 0;
            control2->GetProcessId(&pid);
            exe = process_path(pid);
            if (exe.empty())
                continue;
            s.key = lower(exe);
        }
        BOOL mute = FALSE;
        s.volume->GetMute(&mute);
        if (mute)
            muted.insert(s.key);
        if (keys.insert(s.key).second) {
            MixerTrack t;
            t.key = s.key;
            t.exe = exe;
            tracks.push_back(t);
        }
        found.push_back(s);
    }
    sessions_.swap(found);

    // Keep the order on screen: known apps first, new ones at the end.
    std::vector<MixerTrack> ordered;
    for (MixerTrack& old : tracks_)
        if (keys.count(old.key))
            ordered.push_back(old);
    for (MixerTrack& t : tracks) {
        bool known = false;
        for (const MixerTrack& o : ordered)
            known = known || o.key == t.key;
        if (!known) {
            t.name = t.key == L"system" ? L"System sounds" : app_name(t.exe);
            ordered.push_back(t);
        }
    }
    tracks_.swap(ordered);

    state_.keep_only(keys);
    for (const std::wstring& key : keys)
        state_.observe(key, muted.count(key) != 0);
    apply_pending();
    apply_mutes();
}

void MixerSessions::apply_pending()
{
    if (pending_apps_.empty())
        return;
    for (auto it = pending_apps_.begin(); it != pending_apps_.end();) {
        const PresetMixerApp& want = it->second;
        bool matched = false;
        for (const Session& s : sessions_) {
            if (preset_app_name(s.key) != it->first)
                continue;
            matched = true;
            const float volume = std::max(0.0f, std::min(1.0f, want.volume));
            s.volume->SetMasterVolume(volume, nullptr);
            if (s.channels) {
                UINT32 n = 0;
                if (SUCCEEDED(s.channels->GetChannelCount(&n)) && n >= 2) {
                    float l = 1.0f, r = 1.0f;
                    pan_to_gains(std::max(-1.0f, std::min(1.0f, want.pan)), &l, &r);
                    s.channels->SetChannelVolume(0, l, nullptr);
                    s.channels->SetChannelVolume(1, r, nullptr);
                }
            }
            state_.set_user_mute(s.key, want.muted);
        }
        if (matched)
            it = pending_apps_.erase(it);
        else
            ++it;
    }
}

void MixerSessions::apply_mutes()
{
    const SoloState::Keys before = state_.held();
    state_.update_held(present());
    // Save first: if the app dies between both steps, the next start can still unmute.
    SoloState::Keys both = before;
    both.insert(state_.held().begin(), state_.held().end());
    if (both != before && !save_held(both)) {
        state_.clear(); // cannot guarantee recovery, so do not solo
        state_.set_held(before);
        state_.update_held(present());
        both = before;
    }
    for (const Session& s : sessions_) {
        BOOL now = FALSE;
        const BOOL want = state_.should_mute(s.key) ? TRUE : FALSE;
        if (SUCCEEDED(s.volume->GetMute(&now)) && now != want)
            s.volume->SetMute(want, nullptr);
    }
    if (both != state_.held())
        save_held(state_.held());
    rebuild_tracks();
}

void MixerSessions::rebuild_tracks()
{
    for (MixerTrack& t : tracks_) {
        t.muted = state_.user_muted(t.key);
        t.soloed = state_.soloed(t.key);
        t.audible = !state_.should_mute(t.key);
        for (const Session& s : sessions_) {
            if (s.key != t.key)
                continue;
            s.volume->GetMasterVolume(&t.volume);
            UINT32 n = 0;
            t.can_pan = s.channels && SUCCEEDED(s.channels->GetChannelCount(&n)) && n >= 2;
            if (t.can_pan) {
                float l = 1.0f, r = 1.0f;
                s.channels->GetChannelVolume(0, &l);
                s.channels->GetChannelVolume(1, &r);
                t.pan = gains_to_pan(l, r);
            }
            break;
        }
    }
}

void MixerSessions::update_levels()
{
    for (MixerTrack& t : tracks_) {
        float l = 0.0f, r = 0.0f;
        if (t.audible) {
            for (const Session& s : sessions_) {
                if (s.key != t.key || !s.meter)
                    continue;
                UINT n = 0;
                float peaks[16] = {};
                if (FAILED(s.meter->GetMeteringChannelCount(&n)) || n == 0 || n > 16 ||
                    FAILED(s.meter->GetChannelsPeakValues(n, peaks)))
                    continue;
                l = std::max(l, peaks[0]);
                r = std::max(r, peaks[n > 1 ? 1 : 0]);
            }
        }
        // Windows meters the app before its volume and pan.
        float gl = 1.0f, gr = 1.0f;
        pan_to_gains(t.pan, &gl, &gr);
        t.level_l = std::max(l * t.volume * gl, t.level_l * 0.86f);
        t.level_r = std::max(r * t.volume * gr, t.level_r * 0.86f);
    }
}

void MixerSessions::set_volume(size_t index, float volume)
{
    if (index >= tracks_.size())
        return;
    volume = std::max(0.0f, std::min(1.0f, volume));
    for (const Session& s : sessions_)
        if (s.key == tracks_[index].key)
            s.volume->SetMasterVolume(volume, nullptr);
    tracks_[index].volume = volume;
}

void MixerSessions::set_pan(size_t index, float pan)
{
    if (index >= tracks_.size() || !tracks_[index].can_pan)
        return;
    float l = 1.0f, r = 1.0f;
    pan_to_gains(pan, &l, &r);
    for (const Session& s : sessions_) {
        UINT32 n = 0;
        if (s.key != tracks_[index].key || !s.channels ||
            FAILED(s.channels->GetChannelCount(&n)) || n < 2)
            continue;
        s.channels->SetChannelVolume(0, l, nullptr);
        s.channels->SetChannelVolume(1, r, nullptr);
    }
    tracks_[index].pan = std::max(-1.0f, std::min(1.0f, pan));
}

void MixerSessions::toggle_mute(size_t index)
{
    if (index >= tracks_.size())
        return;
    const std::wstring key = tracks_[index].key;
    state_.set_user_mute(key, !state_.user_muted(key));
    apply_mutes();
}

void MixerSessions::click_solo(size_t index, bool additive)
{
    if (index >= tracks_.size())
        return;
    state_.click(tracks_[index].key, additive);
    apply_mutes();
}

void MixerSessions::clear_solo()
{
    if (!state_.any_solo())
        return;
    state_.clear();
    apply_mutes();
}

bool MixerSessions::master_volume(float* volume) const
{
    return endpoint_ && SUCCEEDED(endpoint_->GetMasterVolumeLevelScalar(volume));
}

void MixerSessions::set_master_volume(float volume)
{
    if (endpoint_)
        endpoint_->SetMasterVolumeLevelScalar(std::max(0.0f, std::min(1.0f, volume)), nullptr);
}

void MixerSessions::capture_preset(PresetMixerState* out) const
{
    if (!out)
        return;
    *out = PresetMixerState();
    out->present = true;
    float master = 0.0f;
    if (master_volume(&master)) {
        out->has_master = true;
        out->master_volume = std::max(0.0f, std::min(1.0f, master));
    }
    for (const MixerTrack& t : tracks_) {
        const std::wstring key = preset_app_name(t.key);
        if (key.empty())
            continue;
        PresetMixerApp app;
        app.app = utf8_from_wide(key);
        app.volume = std::max(0.0f, std::min(1.0f, t.volume));
        app.pan = t.can_pan ? std::max(-1.0f, std::min(1.0f, t.pan)) : 0.0f;
        app.muted = t.muted;
        out->apps.push_back(app);
    }
}

bool MixerSessions::matches_preset(const PresetMixerState& state) const
{
    if (!state.present)
        return true;
    if (state.has_master) {
        float master = 0.0f;
        if (master_volume(&master) && std::fabs(master - state.master_volume) > 0.0005f)
            return false;
    }
    for (const MixerTrack& t : tracks_) {
        const std::wstring id = preset_app_name(t.key);
        const PresetMixerApp* base = nullptr;
        for (const PresetMixerApp& app : state.apps) {
            if (preset_key_from_utf8(app.app) == id) {
                base = &app;
                break;
            }
        }
        if (!base) {
            // A new app at default values does not dirty the preset.
            if (std::fabs(t.volume - 1.0f) > 0.0005f ||
                (t.can_pan && std::fabs(t.pan) > 0.0005f) || t.muted)
                return false;
            continue;
        }
        if (std::fabs(t.volume - base->volume) > 0.0005f)
            return false;
        if (t.can_pan && std::fabs(t.pan - base->pan) > 0.0005f)
            return false;
        if (t.muted != base->muted)
            return false;
    }
    return true;
}

void MixerSessions::apply_preset_mixer(const PresetMixerState& state)
{
    pending_apps_.clear();
    pending_master_ = false;
    if (!state.present)
        return;
    if (state.has_master) {
        pending_master_ = true;
        pending_master_volume_ = std::max(0.0f, std::min(1.0f, state.master_volume));
    }
    for (const PresetMixerApp& app : state.apps) {
        const std::wstring key = preset_key_from_utf8(app.app);
        if (!key.empty())
            pending_apps_[key] = app;
    }
    refresh();
}
