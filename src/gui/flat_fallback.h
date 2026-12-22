#pragma once

// Decides when a stereo recording may use the post-EQ loopback instead of the flat
// pre-EQ tap. No Windows calls, so test_engine can cover it.
//
// The tap stops advancing both when nothing is playing and when it is broken. The
// loopback tells them apart: only a broken tap stays still while the output is audible.

static const unsigned long long kFlatStallMs = 1500;
static const unsigned long long kFlatConfirmMs = 500;
static const unsigned long long kFlatAudibleGapMs = 150;
static const float kFlatAudiblePeak = 0.00001f; // -100 dBFS

struct FlatFallback {
    unsigned long long last_try = 0;
    unsigned long long audible_since = 0;
    unsigned long long last_audible = 0;
    bool audible = false;
    bool use_loopback = false;

    void start(unsigned long long now)
    {
        last_try = now;
        audible_since = 0;
        last_audible = 0;
        audible = false;
        use_loopback = false;
    }

    // The tap delivered audio: it is healthy, so it is the source again.
    void flat_advanced(unsigned long long now) { start(now); }

    // Time to open the loopback and listen to it, without recording it yet.
    bool should_open(unsigned long long now) const { return now - last_try > kFlatStallMs; }
    void open_failed(unsigned long long now) { start(now); }

    // The tap did not advance and the open loopback returned audio with this peak.
    void loopback_heard(unsigned long long now, float peak)
    {
        if (use_loopback)
            return;
        if (peak >= kFlatAudiblePeak) {
            // A new audible stretch starts after a real silence gap; brief empty
            // polls between packets do not restart the confirmation window.
            if (!audible || now - last_audible > kFlatAudibleGapMs) {
                audible = true;
                audible_since = now;
            }
            last_audible = now;
            if (now - audible_since >= kFlatConfirmMs)
                use_loopback = true;
        } else if (audible && now - last_audible > kFlatAudibleGapMs) {
            audible = false;
        }
    }
};
