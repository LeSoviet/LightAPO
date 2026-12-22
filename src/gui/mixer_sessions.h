#pragma once

#include "mixer_logic.h"

#include <windows.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <map>
#include <string>
#include <vector>

// One app playing on the default output. An app can own several Windows sessions.
struct MixerTrack {
    std::wstring key;   // lower-case executable path, or "system"
    std::wstring exe;
    std::wstring name;
    float volume = 1.0f;
    float pan = 0.0f;
    bool can_pan = false;
    bool muted = false;   // muted by the user
    bool soloed = false;
    bool audible = true;  // false when muted or silenced by another app's solo
    float level_l = 0.0f; // after volume, pan and mute
    float level_r = 0.0f;
};

// Uses the Windows session APIs on the UI thread. No admin rights needed.
class MixerSessions {
public:
    MixerSessions();

    // Reads the current apps and applies mute/solo to new ones.
    void refresh();
    void update_levels();
    // Applies the latest volume targets to Windows.
    void step_volumes();
    // Applies every pending volume target immediately (window closing).
    void finish_volumes();
    const std::vector<MixerTrack>& tracks() const { return tracks_; }

    void set_volume(size_t index, float volume);
    void set_pan(size_t index, float pan);
    void toggle_mute(size_t index);
    void click_solo(size_t index, bool additive);
    void clear_solo();
    bool any_solo() const { return state_.any_solo(); }

    // True while some app may still be muted by a solo that already ended.
    bool has_held() const { return !state_.held().empty(); }

    bool master_volume(float* volume) const;
    void set_master_volume(float volume);

private:
    struct Session {
        std::wstring key;
        Microsoft::WRL::ComPtr<ISimpleAudioVolume> volume;
        Microsoft::WRL::ComPtr<IChannelAudioVolume> channels;
        Microsoft::WRL::ComPtr<IAudioMeterInformation> meter;
    };

    bool open_device();
    void apply_mutes();
    void apply_volumes();
    void rebuild_tracks();
    SoloState::Keys present() const;

    SoloState state_;
    std::wstring device_id_;
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator_;
    Microsoft::WRL::ComPtr<IAudioSessionManager2> manager_;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> endpoint_;
    std::vector<Session> sessions_;
    std::vector<MixerTrack> tracks_;
    std::map<std::wstring, float> desired_volume_;
    bool master_desired_valid_ = false;
    float desired_master_ = 1.0f;
    ULONGLONG last_volume_touch_ = 0;
    bool volume_dirty_ = false;
};
