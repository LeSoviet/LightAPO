#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>

#include <atomic>
#include <deque>
#include <thread>
#include <vector>

#include "recording_player.h"

namespace {

const UINT32 kPlaybackSampleRate = 44100;
const UINT32 kPlaybackChannels = 2;
const UINT32 kPlaybackBits = 16;
const size_t kMaxBuffersInFlight = 8;

struct WaveChunk {
    WAVEHDR hdr{};
    std::vector<BYTE> bytes;
};

struct PlayerState {
    std::thread thread;
    std::atomic<bool> stop{false};
    std::atomic<bool> playing{false};
    HANDLE init_event = nullptr;
    bool init_ok = false;
};

PlayerState* g_player = nullptr;

void free_chunk(HWAVEOUT hwo, WaveChunk* chunk)
{
    if (chunk->hdr.dwFlags & WHDR_PREPARED)
        waveOutUnprepareHeader(hwo, &chunk->hdr, sizeof(WAVEHDR));
    delete chunk;
}

void reap_done(HWAVEOUT hwo, std::deque<WaveChunk*>& queue)
{
    while (!queue.empty() && (queue.front()->hdr.dwFlags & WHDR_DONE)) {
        WaveChunk* chunk = queue.front();
        queue.pop_front();
        free_chunk(hwo, chunk);
    }
}

void playback_worker(std::wstring path, PlayerState* state)
{
    HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT mf_hr = MFStartup(MF_VERSION);
    IMFSourceReader* reader = nullptr;
    HWAVEOUT hwo = nullptr;
    HANDLE wave_event = nullptr;
    bool ok = false;

    if (SUCCEEDED(mf_hr)) {
        HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader);
        if (SUCCEEDED(hr))
            hr = reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
        if (SUCCEEDED(hr))
            hr = reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
        IMFMediaType* pcm = nullptr;
        if (SUCCEEDED(hr))
            hr = MFCreateMediaType(&pcm);
        if (SUCCEEDED(hr)) {
            pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            pcm->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, kPlaybackBits);
            pcm->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kPlaybackSampleRate);
            pcm->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, kPlaybackChannels);
            hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, pcm);
        }
        if (pcm)
            pcm->Release();

        if (SUCCEEDED(hr)) {
            WAVEFORMATEX wfx{};
            wfx.wFormatTag = WAVE_FORMAT_PCM;
            wfx.nChannels = (WORD)kPlaybackChannels;
            wfx.nSamplesPerSec = kPlaybackSampleRate;
            wfx.wBitsPerSample = (WORD)kPlaybackBits;
            wfx.nBlockAlign = (WORD)(wfx.nChannels * wfx.wBitsPerSample / 8);
            wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
            wave_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (wave_event &&
                waveOutOpen(&hwo, WAVE_MAPPER, &wfx, (DWORD_PTR)wave_event, 0,
                            CALLBACK_EVENT) == MMSYSERR_NOERROR)
                ok = true;
        }
    }

    state->init_ok = ok;
    if (!ok) {
        if (wave_event)
            CloseHandle(wave_event);
        if (reader)
            reader->Release();
        if (SUCCEEDED(mf_hr))
            MFShutdown();
        if (SUCCEEDED(com_hr))
            CoUninitialize();
        SetEvent(state->init_event);
        return;
    }

    state->playing = true;
    SetEvent(state->init_event);

    std::deque<WaveChunk*> inflight;
    bool reached_end = false;
    const DWORD timeout_ms = 20;

    while (!state->stop && !reached_end) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        IMFSample* sample = nullptr;
        HRESULT hr = reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0,
                                        nullptr, &flags, &timestamp, &sample);
        if (FAILED(hr)) {
            if (sample)
                sample->Release();
            break;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
            reached_end = true;
        if (sample) {
            IMFMediaBuffer* buffer = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))) {
                BYTE* data = nullptr;
                DWORD length = 0;
                if (SUCCEEDED(buffer->Lock(&data, nullptr, &length)) && length > 0) {
                    while (inflight.size() >= kMaxBuffersInFlight && !state->stop) {
                        WaitForSingleObject(wave_event, timeout_ms);
                        reap_done(hwo, inflight);
                    }
                    if (!state->stop) {
                        WaveChunk* chunk = new WaveChunk;
                        chunk->bytes.assign(data, data + length);
                        chunk->hdr.lpData = (LPSTR)chunk->bytes.data();
                        chunk->hdr.dwBufferLength = (DWORD)chunk->bytes.size();
                        if (waveOutPrepareHeader(hwo, &chunk->hdr, sizeof(WAVEHDR)) !=
                                MMSYSERR_NOERROR ||
                            waveOutWrite(hwo, &chunk->hdr, sizeof(WAVEHDR)) !=
                                MMSYSERR_NOERROR) {
                            delete chunk;
                            state->stop = true;
                        } else {
                            inflight.push_back(chunk);
                            reap_done(hwo, inflight);
                        }
                    }
                }
                if (data)
                    buffer->Unlock();
                buffer->Release();
            }
            sample->Release();
        }
    }

    if (state->stop)
        waveOutReset(hwo);
    while (!inflight.empty() && !state->stop) {
        WaitForSingleObject(wave_event, timeout_ms);
        reap_done(hwo, inflight);
    }
    waveOutReset(hwo);
    while (!inflight.empty()) {
        WaveChunk* chunk = inflight.front();
        inflight.pop_front();
        free_chunk(hwo, chunk);
    }

    waveOutClose(hwo);
    CloseHandle(wave_event);
    reader->Release();
    MFShutdown();
    if (SUCCEEDED(com_hr))
        CoUninitialize();
    state->playing = false;
}

} // namespace

bool recording_player_start(const std::wstring& path)
{
    recording_player_stop();
    PlayerState* state = new PlayerState;
    state->init_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!state->init_event) {
        delete state;
        return false;
    }
    try {
        state->thread = std::thread(playback_worker, path, state);
    } catch (...) {
        CloseHandle(state->init_event);
        delete state;
        return false;
    }
    WaitForSingleObject(state->init_event, 5000);
    if (!state->init_ok) {
        state->stop = true;
        if (state->thread.joinable())
            state->thread.join();
        CloseHandle(state->init_event);
        delete state;
        return false;
    }
    g_player = state;
    return true;
}

void recording_player_stop()
{
    if (!g_player)
        return;
    PlayerState* state = g_player;
    g_player = nullptr;
    state->stop = true;
    if (state->thread.joinable())
        state->thread.join();
    CloseHandle(state->init_event);
    delete state;
}

bool recording_player_is_playing()
{
    return g_player && g_player->playing.load();
}
