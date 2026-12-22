#include <windows.h>
#include <Unknwn.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <ks.h>
#include <ksmedia.h>
#include <audiomediatype.h>
#include <audioenginebaseapo.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static const GUID kClsid = {
    0x71D47AA9, 0xD7AF, 0x41F5, { 0xAE, 0x25, 0x1C, 0x07, 0x9D, 0xF0, 0xE3, 0x3A }
};

int main(int argc, char** argv)
{
    (void)argc; (void)argv;
    HMODULE dll = LoadLibraryA("LightAPO.dll");
    if (!dll) { printf("LoadLibrary failed %lu\n", GetLastError()); return 1; }
    typedef HRESULT (STDAPICALLTYPE *PFN_GetClassObject)(const CLSID&, const IID&, void**);
    PFN_GetClassObject get_class = (PFN_GetClassObject)(void*)GetProcAddress(dll, "DllGetClassObject");
    if (!get_class) { printf("no DllGetClassObject\n"); return 1; }

    IClassFactory* factory = nullptr;
    HRESULT hr = get_class(kClsid, IID_IClassFactory, (void**)&factory);
    printf("GetClassObject: 0x%08lX\n", hr);
    if (FAILED(hr)) return 1;

    IAudioProcessingObject* apo = nullptr;
    hr = factory->CreateInstance(nullptr, __uuidof(IAudioProcessingObject), (void**)&apo);
    printf("CreateInstance: 0x%08lX apo=%p\n", hr, apo);
    if (FAILED(hr)) return 1;

    IAudioProcessingObjectConfiguration* cfg = nullptr;
    hr = apo->QueryInterface(__uuidof(IAudioProcessingObjectConfiguration), (void**)&cfg);
    printf("QI config: 0x%08lX\n", hr);
    IAudioProcessingObjectRT* rt = nullptr;
    hr = apo->QueryInterface(__uuidof(IAudioProcessingObjectRT), (void**)&rt);
    printf("QI rt: 0x%08lX\n", hr);
    if (FAILED(hr) || !cfg || !rt) return 1;

    APOInitSystemEffects init = {};
    init.APOInit.cbSize = sizeof(init);
    init.APOInit.clsid = kClsid;
    hr = apo->Initialize(sizeof(init), (BYTE*)&init);
    printf("Initialize: 0x%08lX\n", hr);

    UNCOMPRESSEDAUDIOFORMAT fmt = {};
    fmt.guidFormatType = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    fmt.dwSamplesPerFrame = 2;
    fmt.dwBytesPerSampleContainer = 4;
    fmt.dwValidBitsPerSample = 32;
    fmt.fFramesPerSecond = 48000.0f;
    fmt.dwChannelMask = 3;

    IAudioMediaType* mt = nullptr;
    hr = CreateAudioMediaTypeFromUncompressedAudioFormat(&fmt, &mt);
    printf("CreateAudioMediaType: 0x%08lX mt=%p\n", hr, mt);
    if (FAILED(hr)) return 1;

    const unsigned frames = 96000;
    const unsigned chunk = 480;
    std::vector<float> buf(frames * 2);
    unsigned state = 123456789u;
    for (unsigned i = 0; i < frames * 2; i++) {
        state = state * 1664525u + 1013904223u;
        double noise = ((state >> 8) & 0xFFFF) / 65536.0 * 2.0 - 1.0;
        double t = (double)(i / 2) / 48000.0;
        double tone = 0.15 * std::sin(2.0 * 3.14159265358979323846 * (40.0 + 4000.0 * t) * t);
        buf[i] = (float)(0.05 * noise + tone * 0.25);
    }

    APO_CONNECTION_DESCRIPTOR descIn = {};
    descIn.Type = APO_CONNECTION_BUFFER_TYPE_EXTERNAL;
    descIn.pBuffer = (UINT_PTR)buf.data();
    descIn.u32MaxFrameCount = chunk;
    descIn.pFormat = mt;
    descIn.u32Signature = APO_CONNECTION_DESCRIPTOR_SIGNATURE;
    APO_CONNECTION_DESCRIPTOR descOut = descIn;

    APO_CONNECTION_DESCRIPTOR* descsIn[1] = { &descIn };
    APO_CONNECTION_DESCRIPTOR* descsOut[1] = { &descOut };
    hr = cfg->LockForProcess(1, descsIn, 1, descsOut);
    printf("LockForProcess: 0x%08lX\n", hr);
    if (FAILED(hr)) return 1;
    if (argc > 1 && strcmp(argv[1], "reload") == 0) {
        printf("waiting for watcher pending...\n");
        Sleep(1000);
    }

    APO_CONNECTION_PROPERTY propIn = {};
    propIn.pBuffer = (UINT_PTR)buf.data();
    propIn.u32ValidFrameCount = chunk;
    propIn.u32BufferFlags = BUFFER_VALID;
    propIn.u32Signature = APO_CONNECTION_PROPERTY_SIGNATURE;
    APO_CONNECTION_PROPERTY propOut = propIn;
    APO_CONNECTION_PROPERTY* propsIn[1] = { &propIn };
    APO_CONNECTION_PROPERTY* propsOut[1] = { &propOut };

    for (unsigned pos = 0; pos + chunk <= frames; pos += chunk) {
        propIn.pBuffer = (UINT_PTR)(buf.data() + pos * 2);
        propOut.pBuffer = (UINT_PTR)(buf.data() + pos * 2);
        rt->APOProcess(1, propsIn, 1, propsOut);
    }

    FILE* f = fopen("test_com_out.raw", "wb");
    if (f) { fwrite(buf.data(), sizeof(float), buf.size(), f); fclose(f); }

    hr = cfg->UnlockForProcess();
    printf("UnlockForProcess: 0x%08lX\n", hr);
    if (FAILED(hr)) return 1;

    double energy = 0.0;
    for (float v : buf) {
        if (!std::isfinite(v)) { printf("output has NaN/Inf\n"); return 1; }
        energy += (double)v * v;
    }
    printf("output energy: %.6g\n", energy);
    if (energy <= 0.0) { printf("output is silent\n"); return 1; }

    rt->Release();
    cfg->Release();
    apo->Release();
    factory->Release();
    mt->Release();
    FreeLibrary(dll);
    return 0;
}
