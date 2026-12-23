#include <windows.h>
#include <Unknwn.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioenginebaseapo.h>
#include <baseaudioprocessingobject.h>
#if defined(__has_include)
#  if __has_include(<audioengineextensionapo.h>)
#    include <audioengineextensionapo.h>
#    define LIGHTAPO_HAVE_APO_INIT_SYSTEM_EFFECTS_3 1
#  endif
#endif

#include <algorithm>
#include <cstddef>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "apo_engine.h"
#include "config_format.h"
#include "loudness.h"
#include "meter_shared.h"

// {71D47AA9-D7AF-41F5-AE25-1C079DF0E33A}
static const GUID kLightEqApoClsid = {
    0x71D47AA9, 0xD7AF, 0x41F5, { 0xAE, 0x25, 0x1C, 0x07, 0x9D, 0xF0, 0xE3, 0x3A }
};

// PKEY_AudioEndpoint_GUID
static const PROPERTYKEY kPkeyAudioEndpointGuid = {
    { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 4
};

class INonDelegatingUnknown {
public:
    virtual HRESULT __stdcall NonDelegatingQueryInterface(const IID& iid, void** ppv) = 0;
    virtual ULONG __stdcall NonDelegatingAddRef() = 0;
    virtual ULONG __stdcall NonDelegatingRelease() = 0;
};

class LightEqAPO : public CBaseAudioProcessingObject,
                   public IAudioSystemEffects,
                   public INonDelegatingUnknown {
public:
    explicit LightEqAPO(IUnknown* pUnkOuter);
    virtual ~LightEqAPO();

    // IUnknown
    virtual HRESULT __stdcall QueryInterface(const IID& iid, void** ppv) override;
    virtual ULONG __stdcall AddRef() override;
    virtual ULONG __stdcall Release() override;

    // IAudioProcessingObject
    virtual HRESULT __stdcall GetLatency(HNSTIME* pTime) override;
    virtual HRESULT __stdcall Initialize(UINT32 cbDataSize, BYTE* pbyData) override;
    virtual HRESULT __stdcall IsInputFormatSupported(
        IAudioMediaType* pOutputFormat,
        IAudioMediaType* pRequestedInputFormat,
        IAudioMediaType** ppSupportedInputFormat) override;

    // IAudioProcessingObjectConfiguration
    virtual HRESULT __stdcall LockForProcess(
        UINT32 u32NumInputConnections, APO_CONNECTION_DESCRIPTOR** ppInputConnections,
        UINT32 u32NumOutputConnections, APO_CONNECTION_DESCRIPTOR** ppOutputConnections) override;
    virtual HRESULT __stdcall UnlockForProcess(void) override;
    virtual HRESULT __stdcall Reset(void) override;

    // IAudioProcessingObjectRT
    virtual void __stdcall APOProcess(
        UINT32 u32NumInputConnections, APO_CONNECTION_PROPERTY** ppInputConnections,
        UINT32 u32NumOutputConnections, APO_CONNECTION_PROPERTY** ppOutputConnections) override;

    // INonDelegatingUnknown
    virtual HRESULT __stdcall NonDelegatingQueryInterface(const IID& iid, void** ppv) override;
    virtual ULONG __stdcall NonDelegatingAddRef() override;
    virtual ULONG __stdcall NonDelegatingRelease() override;

    static long instCount;
    static const CRegAPOProperties<1> regProperties;

private:
    static DWORD WINAPI watcher_proc(LPVOID param);
    void start_watcher();
    void stop_watcher();
    void watcher_loop();
    EqEngine* build_engine_from_file();
    void drain_engines();
    void retire_engine(EqEngine* eng);
    void keep_within_full_scale(float* out, UINT32 frames, UINT32 ch);
    void drain_retired();
    void open_meter();
    void close_meter();
    void publish_meter(const float* frames, UINT32 frame_count, UINT32 ch, bool silent);
    void open_flat();
    void close_flat();
    void clear_flat_if_idle();
    void publish_flat(const float* frames, UINT32 frame_count, UINT32 ch, bool silent);

    long refCount_;
    IUnknown* pUnkOuter_;

    EqEngine* active_;
    EqEngine* old_engine_;
    int warmup_left_;
    int fade_pos_;
    int fade_len_;
    std::atomic<EqEngine*> pending_;
    std::atomic<EqEngine*> retired_;
    HANDLE stop_event_;
    HANDLE watcher_thread_;
    double sample_rate_;
    int channels_;
    bool locked_;
    std::vector<float> tmp_in_;
    std::vector<float> tmp_old_;
    std::vector<float> tmp_new_;
    float safety_gain_ = 1.0f;
    std::vector<float> allowed_; // work space of keep_within_full_scale()
    std::vector<UINT32> corners_;

    HANDLE meter_file_;
    HANDLE meter_map_;
    LightEqMeterShared* meter_;
    float meter_peak_l_;
    float meter_peak_r_;
    float meter_max_l_;
    float meter_max_r_;
    ULONGLONG meter_last_tick_;
    double meter_ms_l_ = 0.0; // mean square
    double meter_ms_r_ = 0.0;
    LONG meter_max_reset_ = 0;
    LONG meter_lufs_reset_ = 0;
    LoudnessMeter loudness_;
    std::wstring meter_path_;

    HANDLE flat_file_;
    HANDLE flat_map_;
    LightEqFlatShared* flat_;
    std::wstring flat_path_;
    std::atomic<bool> flat_dirty_;

    FILETIME last_write_;
    ULONGLONG last_size_;
    bool have_file_stamp_;
};

long LightEqAPO::instCount = 0;

const CRegAPOProperties<1> LightEqAPO::regProperties(
    kLightEqApoClsid,
    L"LightAPO",
    L"LightAPO",
    1, 0,
    __uuidof(IAudioProcessingObject),
    (APO_FLAG)(APO_FLAG_FRAMESPERSECOND_MUST_MATCH |
               APO_FLAG_BITSPERSAMPLE_MUST_MATCH |
               APO_FLAG_SAMPLESPERFRAME_MUST_MATCH |
               APO_FLAG_INPLACE));

LightEqAPO::LightEqAPO(IUnknown* pUnkOuter)
    : CBaseAudioProcessingObject(regProperties),
      refCount_(1),
      pUnkOuter_(pUnkOuter ? pUnkOuter : reinterpret_cast<IUnknown*>(static_cast<INonDelegatingUnknown*>(this))),
      active_(nullptr),
      old_engine_(nullptr),
      warmup_left_(0),
      fade_pos_(0),
      fade_len_(1536),
      pending_(nullptr),
      retired_(nullptr),
      stop_event_(nullptr),
      watcher_thread_(nullptr),
      sample_rate_(48000.0),
      channels_(2),
      locked_(false),
      meter_file_(INVALID_HANDLE_VALUE),
      meter_map_(nullptr),
      meter_(nullptr),
      meter_peak_l_(0.0f),
      meter_peak_r_(0.0f),
      meter_max_l_(0.0f),
      meter_max_r_(0.0f),
      meter_last_tick_(0),
      flat_file_(INVALID_HANDLE_VALUE),
      flat_map_(nullptr),
      flat_(nullptr),
      flat_dirty_(false),
      have_file_stamp_(false)
{
    last_write_ = {};
    last_size_ = 0;
    InterlockedIncrement(&instCount);
}

LightEqAPO::~LightEqAPO()
{
    stop_watcher();
    close_flat();
    close_meter();
    drain_engines();
    InterlockedDecrement(&instCount);
}

void LightEqAPO::open_flat()
{
    close_flat();
    const std::wstring path = flat_path_.empty()
        ? std::wstring(lighteq_flat_path()) : flat_path_;
    flat_file_ = CreateFileW(path.c_str(),
                             GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (flat_file_ == INVALID_HANDLE_VALUE)
        return;
    flat_map_ = CreateFileMappingW(flat_file_, nullptr, PAGE_READWRITE, 0,
                                   sizeof(LightEqFlatShared), nullptr);
    if (!flat_map_) {
        CloseHandle(flat_file_);
        flat_file_ = INVALID_HANDLE_VALUE;
        return;
    }
    flat_ = reinterpret_cast<LightEqFlatShared*>(
        MapViewOfFile(flat_map_, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0,
                      sizeof(LightEqFlatShared)));
    if (!flat_) {
        CloseHandle(flat_map_);
        CloseHandle(flat_file_);
        flat_map_ = nullptr;
        flat_file_ = INVALID_HANDLE_VALUE;
        return;
    }
    if (flat_->magic != LIGHTEQ_FLAT_MAGIC) {
        InterlockedExchange(&flat_->active, 0);
        InterlockedExchange(&flat_->sample_rate, (LONG)sample_rate_);
        InterlockedExchange(&flat_->channels, 2);
        InterlockedExchange(&flat_->sequence, 0);
        InterlockedExchange(&flat_->update_tick, 0);
        InterlockedExchange(&flat_->recorder_tick, 0);
        memset(flat_->samples, 0, sizeof(flat_->samples));
        InterlockedExchange(&flat_->magic, LIGHTEQ_FLAT_MAGIC);
    }
    // Audio left behind by a recorder that crashed while nothing was playing.
    flat_dirty_.store(true);
    clear_flat_if_idle();
    InterlockedExchange(&flat_->sample_rate, (LONG)sample_rate_);
    InterlockedExchange(&flat_->channels, 2);
    InterlockedExchange(&flat_->active, 1);
}

void LightEqAPO::close_flat()
{
    if (flat_) {
        clear_flat_if_idle();
        InterlockedExchange(&flat_->active, 0);
        InterlockedExchange(&flat_->update_tick, (LONG)GetTickCount());
        UnmapViewOfFile(flat_);
        flat_ = nullptr;
    }
    if (flat_map_) {
        CloseHandle(flat_map_);
        flat_map_ = nullptr;
    }
    if (flat_file_ != INVALID_HANDLE_VALUE) {
        CloseHandle(flat_file_);
        flat_file_ = INVALID_HANDLE_VALUE;
    }
}

// Never called from the real-time thread.
void LightEqAPO::clear_flat_if_idle()
{
    if (!flat_ || leqf_recording(flat_) || !flat_dirty_.exchange(false))
        return;
    memset(flat_->samples, 0, sizeof(flat_->samples));
}

void LightEqAPO::publish_flat(const float* frames, UINT32 frame_count, UINT32 ch, bool silent)
{
    if (!flat_ || frame_count == 0 || ch == 0 || !leqf_recording(flat_))
        return;
    LONG seq = flat_->sequence;
    UINT32 start = (UINT32)seq % (UINT32)LIGHTEQ_FLAT_RING_FRAMES;
    for (UINT32 i = 0; i < frame_count; i++) {
        float l = 0.0f, r = 0.0f;
        if (!silent) {
            const float* f = frames + (size_t)i * ch;
            l = f[0];
            r = (ch > 1) ? f[1] : l;
        }
        UINT32 idx = (start + i) % (UINT32)LIGHTEQ_FLAT_RING_FRAMES;
        flat_->samples[(size_t)idx * 2] = l;
        flat_->samples[(size_t)idx * 2 + 1] = r;
    }
    flat_dirty_.store(true);
    MemoryBarrier();
    InterlockedExchange(&flat_->sequence, seq + (LONG)frame_count);
    InterlockedExchange(&flat_->update_tick, (LONG)GetTickCount());
}

void LightEqAPO::open_meter()
{
    close_meter();
    const std::wstring path = meter_path_.empty() ? std::wstring(lighteq_meter_path()) : meter_path_;
    meter_file_ = CreateFileW(path.c_str(),
                              GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (meter_file_ == INVALID_HANDLE_VALUE)
        return;
    meter_map_ = CreateFileMappingW(meter_file_, nullptr, PAGE_READWRITE, 0,
                                    sizeof(LightEqMeterShared), nullptr);
    if (!meter_map_) {
        CloseHandle(meter_file_);
        meter_file_ = INVALID_HANDLE_VALUE;
        return;
    }
    meter_ = reinterpret_cast<LightEqMeterShared*>(
        MapViewOfFile(meter_map_, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0,
                      sizeof(LightEqMeterShared)));
    if (!meter_) {
        CloseHandle(meter_map_);
        CloseHandle(meter_file_);
        meter_map_ = nullptr;
        meter_file_ = INVALID_HANDLE_VALUE;
        return;
    }
    meter_->magic = LIGHTEQ_METER_MAGIC;
    meter_->active = 1;
    meter_->peak_l_bits = 0;
    meter_->peak_r_bits = 0;
    meter_->max_l_bits = 0;
    meter_->max_r_bits = 0;
    meter_->clip_tick = 0;
    meter_->update_tick = (LONG)GetTickCount();
    meter_->serial = 0;
    meter_->limiter_gr_bits = leqm_float_to_bits(0.0f);
    meter_->rms_l_bits = 0;
    meter_->rms_r_bits = 0;
    meter_->lufs_short_bits = leqm_float_to_bits(LoudnessMeter::kSilence);
    meter_->lufs_average_bits = leqm_float_to_bits(LoudnessMeter::kSilence);
    meter_max_reset_ = meter_->max_reset;
    meter_lufs_reset_ = meter_->lufs_reset;
    loudness_.init(sample_rate_, channels_);
    meter_ms_l_ = meter_ms_r_ = 0.0;
    meter_peak_l_ = 0.0f;
    meter_peak_r_ = 0.0f;
    meter_max_l_ = 0.0f;
    meter_max_r_ = 0.0f;
    meter_last_tick_ = GetTickCount64();
}

void LightEqAPO::close_meter()
{
    if (meter_) {
        meter_->active = 0;
        meter_->peak_l_bits = 0;
        meter_->peak_r_bits = 0;
        meter_->rms_l_bits = 0;
        meter_->rms_r_bits = 0;
        meter_->update_tick = (LONG)GetTickCount();
        UnmapViewOfFile(meter_);
        meter_ = nullptr;
    }
    if (meter_map_) {
        CloseHandle(meter_map_);
        meter_map_ = nullptr;
    }
    if (meter_file_ != INVALID_HANDLE_VALUE) {
        CloseHandle(meter_file_);
        meter_file_ = INVALID_HANDLE_VALUE;
    }
}

void LightEqAPO::publish_meter(const float* frames, UINT32 frame_count, UINT32 ch, bool silent)
{
    if (!meter_ || ch == 0)
        return;

    if (meter_->max_reset != meter_max_reset_) {
        meter_max_reset_ = meter_->max_reset;
        meter_max_l_ = meter_max_r_ = 0.0f;
    }
    if (meter_->lufs_reset != meter_lufs_reset_) {
        meter_lufs_reset_ = meter_->lufs_reset;
        loudness_.reset();
    }

    float pk_l = 0.0f, pk_r = 0.0f;
    double sum_l = 0.0, sum_r = 0.0;
    if (!silent) {
        for (UINT32 i = 0; i < frame_count; i++) {
            const float* f = frames + (size_t)i * ch;
            float l = f[0] < 0 ? -f[0] : f[0];
            float r = (ch > 1) ? (f[1] < 0 ? -f[1] : f[1]) : l;
            sum_l += (double)l * l;
            sum_r += (double)r * r;
            if (l > pk_l) pk_l = l;
            if (r > pk_r) pk_r = r;
            for (UINT32 c = 2; c < ch; c++) {
                float v = f[c] < 0 ? -f[c] : f[c];
                if (v > pk_l) pk_l = v;
                if (v > pk_r) pk_r = v;
            }
        }
    }

    if (frame_count > 0) {
        const double keep = std::exp(-(double)frame_count / (0.3 * sample_rate_));
        meter_ms_l_ = meter_ms_l_ * keep + sum_l / frame_count * (1.0 - keep);
        meter_ms_r_ = meter_ms_r_ * keep + sum_r / frame_count * (1.0 - keep);
        if (!(meter_ms_l_ < 1e6)) meter_ms_l_ = 0.0;
        if (!(meter_ms_r_ < 1e6)) meter_ms_r_ = 0.0;
        loudness_.add(silent ? nullptr : frames, frame_count);
    }

    ULONGLONG now = GetTickCount64();
    double dt = (double)(now - meter_last_tick_) / 1000.0;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.5) dt = 0.5;
    meter_last_tick_ = now;
    float decay = (float)std::exp(-dt / 0.8);
    meter_peak_l_ = pk_l > meter_peak_l_ * decay ? pk_l : meter_peak_l_ * decay;
    meter_peak_r_ = pk_r > meter_peak_r_ * decay ? pk_r : meter_peak_r_ * decay;

    LONG clip_tick = meter_->clip_tick;
    if (pk_l >= 1.0f || pk_r >= 1.0f)
        clip_tick = (LONG)GetTickCount();

    if (pk_l > meter_max_l_)
        meter_max_l_ = pk_l;
    if (pk_r > meter_max_r_)
        meter_max_r_ = pk_r;

    InterlockedExchange(&meter_->peak_l_bits, leqm_float_to_bits(meter_peak_l_));
    InterlockedExchange(&meter_->peak_r_bits, leqm_float_to_bits(meter_peak_r_));
    InterlockedExchange(&meter_->max_l_bits, leqm_float_to_bits(meter_max_l_));
    InterlockedExchange(&meter_->max_r_bits, leqm_float_to_bits(meter_max_r_));
    if (pk_l >= 1.0f || pk_r >= 1.0f)
        InterlockedExchange(&meter_->clip_tick, clip_tick);
    float gr_db = 0.0f;
    if (active_)
        gr_db = active_->current_limiter_gr_db();
    else if (old_engine_)
        gr_db = old_engine_->current_limiter_gr_db();
    InterlockedExchange(&meter_->limiter_gr_bits, leqm_float_to_bits(gr_db));
    InterlockedExchange(&meter_->rms_l_bits, leqm_float_to_bits((float)std::sqrt(meter_ms_l_)));
    InterlockedExchange(&meter_->rms_r_bits, leqm_float_to_bits((float)std::sqrt(meter_ms_r_)));
    InterlockedExchange(&meter_->lufs_short_bits, leqm_float_to_bits(loudness_.short_term()));
    InterlockedExchange(&meter_->lufs_average_bits, leqm_float_to_bits(loudness_.integrated()));
    InterlockedExchange(&meter_->update_tick, (LONG)GetTickCount());
    InterlockedIncrement(&meter_->serial);
    meter_->magic = LIGHTEQ_METER_MAGIC;
    meter_->active = 1;
}

HRESULT LightEqAPO::QueryInterface(const IID& iid, void** ppv)
{
    return pUnkOuter_->QueryInterface(iid, ppv);
}

ULONG LightEqAPO::AddRef()
{
    return pUnkOuter_->AddRef();
}

ULONG LightEqAPO::Release()
{
    return pUnkOuter_->Release();
}

HRESULT LightEqAPO::NonDelegatingQueryInterface(const IID& iid, void** ppv)
{
    if (!ppv)
        return E_POINTER;
    if (iid == __uuidof(IUnknown))
        *ppv = static_cast<INonDelegatingUnknown*>(this);
    else if (iid == __uuidof(IAudioProcessingObject))
        *ppv = static_cast<IAudioProcessingObject*>(this);
    else if (iid == __uuidof(IAudioProcessingObjectRT))
        *ppv = static_cast<IAudioProcessingObjectRT*>(this);
    else if (iid == __uuidof(IAudioProcessingObjectConfiguration))
        *ppv = static_cast<IAudioProcessingObjectConfiguration*>(this);
    else if (iid == __uuidof(IAudioSystemEffects))
        *ppv = static_cast<IAudioSystemEffects*>(this);
    else {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    reinterpret_cast<IUnknown*>(*ppv)->AddRef();
    return S_OK;
}

ULONG LightEqAPO::NonDelegatingAddRef()
{
    return (ULONG)InterlockedIncrement(&refCount_);
}

ULONG LightEqAPO::NonDelegatingRelease()
{
    LONG v = InterlockedDecrement(&refCount_);
    if (v == 0) {
        delete this;
        return 0;
    }
    return (ULONG)v;
}

HRESULT LightEqAPO::GetLatency(HNSTIME* pTime)
{
    if (!pTime)
        return E_POINTER;
    if (!m_bIsLocked)
        return APOERR_ALREADY_UNLOCKED;
    *pTime = 0;
    return S_OK;
}

// APOInitSystemEffects2 and APOInitSystemEffects3 (Windows 11 CAPX) both keep
// APOInit and pAPOEndpointProperties at the same offsets as APOInitSystemEffects.
static_assert(offsetof(APOInitSystemEffects2, pAPOEndpointProperties) ==
                  offsetof(APOInitSystemEffects, pAPOEndpointProperties),
              "APOInitSystemEffects2 endpoint properties offset changed");
static_assert(sizeof(APOInitSystemEffects2) >= sizeof(APOInitSystemEffects),
              "APOInitSystemEffects2 is smaller than APOInitSystemEffects");
#if defined(LIGHTAPO_HAVE_APO_INIT_SYSTEM_EFFECTS_3)
static_assert(offsetof(APOInitSystemEffects3, pAPOEndpointProperties) ==
                  offsetof(APOInitSystemEffects, pAPOEndpointProperties),
              "APOInitSystemEffects3 endpoint properties offset changed");
static_assert(sizeof(APOInitSystemEffects3) >= sizeof(APOInitSystemEffects),
              "APOInitSystemEffects3 is smaller than APOInitSystemEffects");
#endif

HRESULT LightEqAPO::Initialize(UINT32 cbDataSize, BYTE* pbyData)
{
    if (!pbyData && cbDataSize != 0)
        return E_INVALIDARG;
    if (pbyData && cbDataSize == 0)
        return E_POINTER;
    if (cbDataSize < sizeof(APOInitBaseStruct))
        return E_INVALIDARG;

    stop_watcher();
    drain_engines();
    have_file_stamp_ = false;

    flat_path_.clear();
    meter_path_.clear();
    // Accept APOInitSystemEffects, APOInitSystemEffects2 and (when the SDK
    // defines it) APOInitSystemEffects3. Only the shared prefix is read here;
    // the base class validates the rest. Legacy initialization on Windows 10
    // remains unchanged.
    if (cbDataSize >= sizeof(APOInitSystemEffects)) {
        const APOInitSystemEffects* se =
            reinterpret_cast<const APOInitSystemEffects*>(pbyData);
        if (se->pAPOEndpointProperties) {
            PROPVARIANT pv;
            memset(&pv, 0, sizeof(pv));
            if (SUCCEEDED(se->pAPOEndpointProperties->GetValue(kPkeyAudioEndpointGuid, &pv)) &&
                pv.vt == VT_LPWSTR && pv.pwszVal) {
                flat_path_ = lighteq_flat_path_for_endpoint(pv.pwszVal);
                meter_path_ = lighteq_meter_path_for_endpoint(pv.pwszVal);
            }
            PropVariantClear(&pv);
        }
        HRESULT hr = CBaseAudioProcessingObject::Initialize(cbDataSize, pbyData);
        if (FAILED(hr))
            return hr;
    } else {
        m_bIsInitialized = true;
    }
    if (flat_path_.empty())
        flat_path_ = lighteq_flat_path();
    return S_OK;
}

HRESULT LightEqAPO::IsInputFormatSupported(IAudioMediaType* pOutputFormat,
                                           IAudioMediaType* pRequestedInputFormat,
                                           IAudioMediaType** ppSupportedInputFormat)
{
    return CBaseAudioProcessingObject::IsInputFormatSupported(
        pOutputFormat, pRequestedInputFormat, ppSupportedInputFormat);
}

EqEngine* LightEqAPO::build_engine_from_file()
{
    LightEqConfig cfg;
    if (!load_lighteq_config(lighteq_config_path(), &cfg))
        cfg = default_lighteq_config();

    EqEngine* eng = new EqEngine();
    if (!eng->init(cfg, sample_rate_, channels_)) {
        delete eng;
        return nullptr;
    }
    return eng;
}

void LightEqAPO::drain_engines()
{
    if (old_engine_) {
        delete old_engine_;
        old_engine_ = nullptr;
    }
    if (active_) {
        delete active_;
        active_ = nullptr;
    }
    EqEngine* p = pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (p)
        delete p;
    drain_retired();
    warmup_left_ = 0;
    fade_pos_ = 0;
}

// Called from the real-time audio thread: push the engine onto a lock-free list
// instead of freeing it here.
void LightEqAPO::retire_engine(EqEngine* eng)
{
    if (!eng)
        return;
    EqEngine* head = retired_.load(std::memory_order_relaxed);
    do {
        eng->retire_next = head;
    } while (!retired_.compare_exchange_weak(head, eng, std::memory_order_release,
                                             std::memory_order_relaxed));
}

// Called from the watcher thread (or UnlockForProcess after the watcher stops).
void LightEqAPO::drain_retired()
{
    EqEngine* list = retired_.exchange(nullptr, std::memory_order_acquire);
    while (list) {
        EqEngine* next = list->retire_next;
        delete list;
        list = next;
    }
}

DWORD WINAPI LightEqAPO::watcher_proc(LPVOID param)
{
    static_cast<LightEqAPO*>(param)->watcher_loop();
    return 0;
}

void LightEqAPO::start_watcher()
{
    stop_watcher();
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event_)
        return;
    watcher_thread_ = CreateThread(nullptr, 0, watcher_proc, this, 0, nullptr);
    if (!watcher_thread_) {
        CloseHandle(stop_event_);
        stop_event_ = nullptr;
    }
}

void LightEqAPO::stop_watcher()
{
    if (stop_event_)
        SetEvent(stop_event_);
    if (watcher_thread_) {
        WaitForSingleObject(watcher_thread_, INFINITE);
        CloseHandle(watcher_thread_);
        watcher_thread_ = nullptr;
    }
    if (stop_event_) {
        CloseHandle(stop_event_);
        stop_event_ = nullptr;
    }
}

void LightEqAPO::watcher_loop()
{
    const wchar_t* path = lighteq_config_path();
    for (;;) {
        if (WaitForSingleObject(stop_event_, 250) != WAIT_TIMEOUT)
            break;

        drain_retired();
        clear_flat_if_idle();

        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fad)) {
            have_file_stamp_ = false;
            continue;
        }
        ULONGLONG size = ((ULONGLONG)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        if (!have_file_stamp_ ||
            fad.ftLastWriteTime.dwLowDateTime != last_write_.dwLowDateTime ||
            fad.ftLastWriteTime.dwHighDateTime != last_write_.dwHighDateTime ||
            size != last_size_) {
            LightEqConfig cfg;
            if (load_lighteq_config(path, &cfg)) {
                EqEngine* eng = new EqEngine();
                if (eng->init(cfg, sample_rate_, channels_)) {
                    EqEngine* prev = pending_.exchange(eng, std::memory_order_acq_rel);
                    if (prev)
                        delete prev;
                    last_write_ = fad.ftLastWriteTime;
                    last_size_ = size;
                    have_file_stamp_ = true;
                } else {
                    delete eng;
                }
            }
        }
    }
    drain_retired();
    EqEngine* p = pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (p)
        delete p;
}

HRESULT LightEqAPO::LockForProcess(UINT32 u32NumInputConnections,
                                   APO_CONNECTION_DESCRIPTOR** ppInputConnections,
                                   UINT32 u32NumOutputConnections,
                                   APO_CONNECTION_DESCRIPTOR** ppOutputConnections)
{
    if (u32NumInputConnections == 0 || u32NumOutputConnections == 0)
        return E_INVALIDARG;

    UNCOMPRESSEDAUDIOFORMAT inFormat = {};
    HRESULT hr = ppInputConnections[0]->pFormat->GetUncompressedAudioFormat(&inFormat);
    if (FAILED(hr))
        return hr;
    UNCOMPRESSEDAUDIOFORMAT outFormat = {};
    hr = ppOutputConnections[0]->pFormat->GetUncompressedAudioFormat(&outFormat);
    if (FAILED(hr))
        return hr;

    hr = CBaseAudioProcessingObject::LockForProcess(
        u32NumInputConnections, ppInputConnections,
        u32NumOutputConnections, ppOutputConnections);
    if (FAILED(hr))
        return hr;

    sample_rate_ = outFormat.fFramesPerSecond;
    channels_ = (int)inFormat.dwSamplesPerFrame;
    if (channels_ <= 0)
        channels_ = (int)outFormat.dwSamplesPerFrame;
    locked_ = true;

    stop_watcher();
    drain_engines();
    active_ = build_engine_from_file();
    if (!active_) {
        locked_ = false;
        CBaseAudioProcessingObject::UnlockForProcess();
        return E_FAIL;
    }

    UINT32 max_frames = ppInputConnections[0]->u32MaxFrameCount;
    if (ppOutputConnections[0]->u32MaxFrameCount > max_frames)
        max_frames = ppOutputConnections[0]->u32MaxFrameCount;
    if (max_frames < 16384)
        max_frames = 16384;
    size_t scratch = (size_t)max_frames * (size_t)channels_;
    tmp_in_.assign(scratch, 0.0f);
    tmp_old_.assign(scratch, 0.0f);
    tmp_new_.assign(scratch, 0.0f);
    allowed_.assign((size_t)max_frames + 1, 1.0f);
    corners_.assign((size_t)max_frames + 1, 0);
    safety_gain_ = 1.0f;

    warmup_left_ = 0;
    fade_pos_ = 0;
    have_file_stamp_ = false;
    open_meter();
    open_flat();
    start_watcher();
    return S_OK;
}

HRESULT LightEqAPO::UnlockForProcess()
{
    stop_watcher();
    close_flat();
    close_meter();
    drain_engines();
    locked_ = false;
    return CBaseAudioProcessingObject::UnlockForProcess();
}

HRESULT LightEqAPO::Reset()
{
    if (active_)
        active_->reset();
    if (old_engine_)
        old_engine_->reset();
    return CBaseAudioProcessingObject::Reset();
}

// The whole block is known, so the volume goes down in a straight line that ends at the peak
// and comes back slowly. One volume for each block would jump between blocks, and that crackles.
void LightEqAPO::keep_within_full_scale(float* out, UINT32 frames, UINT32 ch)
{
    float peak = 0.0f;
    for (size_t i = 0; i < (size_t)frames * ch; i++) {
        if (!std::isfinite(out[i]))
            out[i] = 0.0f;
        peak = (std::max)(peak, std::fabs(out[i]));
    }
    if (peak <= 1.0f && safety_gain_ > 0.9999f) {
        safety_gain_ = 1.0f;
        return;
    }

    // allowed_[0] is the volume of the last frame, allowed_[i + 1] the most that frame i can have.
    allowed_[0] = safety_gain_;
    for (UINT32 i = 0; i < frames; i++) {
        float top = 1.0f;
        for (UINT32 c = 0; c < ch; c++)
            top = (std::max)(top, std::fabs(out[(size_t)i * ch + c]));
        allowed_[i + 1] = 1.0f / top;
    }
    // Corners of the line that stays under all of them (lower convex hull).
    UINT32 count = 0;
    for (UINT32 i = 0; i <= frames; i++) {
        while (count >= 2) {
            const UINT32 a = corners_[count - 2], b = corners_[count - 1];
            if ((allowed_[b] - allowed_[a]) * (float)(i - a) < (allowed_[i] - allowed_[a]) * (float)(b - a))
                break;
            count--;
        }
        corners_[count++] = i;
    }
    const float release = 1.0f / (0.1f * (float)sample_rate_);
    float gain = safety_gain_;
    for (UINT32 k = 1; k < count; k++) {
        const UINT32 a = corners_[k - 1], b = corners_[k];
        const float slope = (allowed_[b] - allowed_[a]) / (float)(b - a);
        for (UINT32 i = a + 1; i <= b; i++) {
            gain = (std::min)(gain + (1.0f - gain) * release, allowed_[a] + slope * (float)(i - a));
            float* f = out + (size_t)(i - 1) * ch;
            for (UINT32 c = 0; c < ch; c++)
                f[c] = (std::max)(-1.0f, (std::min)(1.0f, f[c] * gain));
        }
    }
    safety_gain_ = gain;
}

void LightEqAPO::APOProcess(UINT32 u32NumInputConnections,
                            APO_CONNECTION_PROPERTY** ppInputConnections,
                            UINT32 u32NumOutputConnections,
                            APO_CONNECTION_PROPERTY** ppOutputConnections)
{
    if (u32NumInputConnections == 0 || u32NumOutputConnections == 0 ||
        !ppInputConnections || !ppOutputConnections ||
        !ppInputConnections[0] || !ppOutputConnections[0])
        return;

    APO_CONNECTION_PROPERTY* inProp = ppInputConnections[0];
    APO_CONNECTION_PROPERTY* outProp = ppOutputConnections[0];
    float* inFrames = reinterpret_cast<float*>(inProp->pBuffer);
    float* outFrames = reinterpret_cast<float*>(outProp->pBuffer);
    const UINT32 frames = inProp->u32ValidFrameCount;
    const UINT32 ch = (UINT32)channels_;
    if (inProp->u32BufferFlags != BUFFER_VALID && inProp->u32BufferFlags != BUFFER_SILENT) {
        outProp->u32ValidFrameCount = frames;
        return;
    }

    // During a crossfade the next engine waits in pending_, where the watcher can still replace it.
    EqEngine* pending = old_engine_ ? nullptr : pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (pending) {
        if (active_) {
            old_engine_ = active_;
            warmup_left_ = pending->latency_samples();
            fade_pos_ = 0;
        }
        active_ = pending;
    }

    const bool silent = (inProp->u32BufferFlags == BUFFER_SILENT);
    if (silent)
        memset(inFrames, 0, (size_t)frames * ch * sizeof(float));

    publish_flat(inFrames, frames, ch, silent);

    if (!old_engine_) {
        if (active_) {
            active_->process(outFrames, inFrames, frames);
        } else if (!silent && inFrames != outFrames) {
            memcpy(outFrames, inFrames, (size_t)frames * ch * sizeof(float));
        }
    } else {
        UINT32 pos = 0;
        while (pos < frames) {
            if (warmup_left_ > 0) {
                UINT32 n = frames - pos;
                if (n > (UINT32)warmup_left_)
                    n = (UINT32)warmup_left_;
                memcpy(tmp_in_.data(), inFrames + (size_t)pos * ch,
                       (size_t)n * ch * sizeof(float));
                old_engine_->process(outFrames + (size_t)pos * ch, tmp_in_.data(), n);
                if (active_)
                    active_->process(tmp_new_.data(), tmp_in_.data(), n);
                pos += n;
                warmup_left_ -= (int)n;
                continue;
            }
            if (fade_pos_ < fade_len_) {
                UINT32 n = frames - pos;
                UINT32 left = (UINT32)(fade_len_ - fade_pos_);
                if (n > left)
                    n = left;
                memcpy(tmp_in_.data(), inFrames + (size_t)pos * ch,
                       (size_t)n * ch * sizeof(float));
                old_engine_->process(tmp_old_.data(), tmp_in_.data(), n);
                if (active_)
                    active_->process(tmp_new_.data(), tmp_in_.data(), n);
                else
                    memset(tmp_new_.data(), 0, (size_t)n * ch * sizeof(float));
                for (UINT32 i = 0; i < n; i++) {
                    float t = (float)(fade_pos_ + (int)i + 1) / (float)fade_len_;
                    float a = 1.0f - t;
                    for (UINT32 c = 0; c < ch; c++) {
                        size_t idx = (size_t)i * ch + c;
                        outFrames[(size_t)(pos + i) * ch + c] =
                            tmp_old_[idx] * a + tmp_new_[idx] * t;
                    }
                }
                fade_pos_ += (int)n;
                pos += n;
                if (fade_pos_ >= fade_len_) {
                    EqEngine* old = old_engine_;
                    old_engine_ = nullptr;
                    warmup_left_ = 0;
                    retire_engine(old);
                }
                continue;
            }
            if (active_)
                active_->process(outFrames + (size_t)pos * ch,
                                 inFrames + (size_t)pos * ch, frames - pos);
            else if (!silent && inFrames != outFrames)
                memcpy(outFrames + (size_t)pos * ch, inFrames + (size_t)pos * ch,
                       (size_t)(frames - pos) * ch * sizeof(float));
            pos = frames;
        }
    }

    if (silent) {
        memset(outFrames, 0, (size_t)frames * ch * sizeof(float));
        outProp->u32BufferFlags = BUFFER_SILENT;
    } else {
        outProp->u32BufferFlags = BUFFER_VALID;
    }
    // Meter and clip detection see the raw engine output (so Auto clip still reacts),
    // then a final safety limiter keeps the emitted audio within full scale.
    publish_meter(outFrames, frames, ch, silent);
    if (silent)
        safety_gain_ = 1.0f;
    else
        keep_within_full_scale(outFrames, frames, ch);
    outProp->u32ValidFrameCount = frames;
}

// --- COM entry points -------------------------------------------------------

class LightEqClassFactory : public IClassFactory {
public:
    LightEqClassFactory() : ref_(1) {}
    virtual ~LightEqClassFactory() = default;

    HRESULT __stdcall QueryInterface(const IID& iid, void** ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IClassFactory))
            *ppv = static_cast<IClassFactory*>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG __stdcall AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    ULONG __stdcall Release() override
    {
        LONG v = InterlockedDecrement(&ref_);
        if (v == 0) {
            delete this;
            return 0;
        }
        return (ULONG)v;
    }
    HRESULT __stdcall CreateInstance(IUnknown* pUnkOuter, const IID& iid, void** ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (pUnkOuter && iid != __uuidof(IUnknown))
            return E_NOINTERFACE;
        LightEqAPO* apo = new LightEqAPO(pUnkOuter);
        if (!apo)
            return E_OUTOFMEMORY;
        HRESULT hr = apo->NonDelegatingQueryInterface(iid, ppv);
        apo->NonDelegatingRelease();
        return hr;
    }
    HRESULT __stdcall LockServer(BOOL lock) override
    {
        if (lock)
            InterlockedIncrement(&LightEqAPO::instCount);
        else
            InterlockedDecrement(&LightEqAPO::instCount);
        return S_OK;
    }

private:
    long ref_;
};

static HINSTANCE g_module = nullptr;

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow()
{
    return (LightEqAPO::instCount == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(const CLSID& clsid, const IID& iid, void** ppv)
{
    if (clsid != kLightEqApoClsid)
        return CLASS_E_CLASSNOTAVAILABLE;
    LightEqClassFactory* factory = new LightEqClassFactory();
    if (!factory)
        return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(iid, ppv);
    factory->Release();
    return hr;
}

static bool write_class_registration(const wchar_t* filename)
{
    wchar_t clsid[64];
    StringFromGUID2(kLightEqApoClsid, clsid, 64);
    std::wstring base = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + clsid;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, base.c_str(), 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    const wchar_t* name = L"LightAPO";
    RegSetValueExW(key, nullptr, 0, REG_SZ, (const BYTE*)name,
                   (DWORD)((wcslen(name) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);

    std::wstring inproc = base + L"\\InprocServer32";
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, inproc.c_str(), 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    RegSetValueExW(key, nullptr, 0, REG_SZ, (const BYTE*)filename,
                   (DWORD)((wcslen(filename) + 1) * sizeof(wchar_t)));
    const wchar_t* threading = L"Both";
    RegSetValueExW(key, L"ThreadingModel", 0, REG_SZ, (const BYTE*)threading,
                   (DWORD)((wcslen(threading) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return true;
}

STDAPI DllRegisterServer()
{
    wchar_t filename[1024];
    if (!GetModuleFileNameW(g_module, filename, 1024))
        return E_FAIL;

    HRESULT hr = RegisterAPO(LightEqAPO::regProperties);
    if (FAILED(hr))
        return hr;
    if (!write_class_registration(filename)) {
        UnregisterAPO(kLightEqApoClsid);
        return E_FAIL;
    }
    return S_OK;
}

STDAPI DllUnregisterServer()
{
    wchar_t clsid[64];
    StringFromGUID2(kLightEqApoClsid, clsid, 64);
    std::wstring base = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + clsid;
    std::wstring inproc = base + L"\\InprocServer32";
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, inproc.c_str());
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, base.c_str());
    UnregisterAPO(kLightEqApoClsid);
    return S_OK;
}
