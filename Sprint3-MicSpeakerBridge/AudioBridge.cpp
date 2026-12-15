#include "AudioBridge.h"
#include <iostream>
#include <Audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <algorithm>
#include <avrt.h>
#pragma comment(lib, "avrt.lib")

using Microsoft::WRL::ComPtr;

class DeviceChangeListener : public IMMNotificationClient {// Listens for default audio device changes and sets a flag when it happens
public:
    std::atomic<bool> defaultDeviceChanged{ false };

    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, VOID** ppvInterface) override {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IMMNotificationClient)) {
            *ppvInterface = static_cast<IMMNotificationClient*>(this);
            return S_OK;
        }
        *ppvInterface = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole) {
            defaultDeviceChanged = true;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
AudioBridge::~AudioBridge() {
	Stop();
}
bool AudioBridge::IsRunning() const {
	return m_isRunning;
}
bool AudioBridge::Start(const std::wstring& targetDeviceName) {
	if (m_isRunning) {
		std::cout << "AudioBridge is already running!\n";
		return false;
	}
	if (m_workerThread.joinable()) {
		m_workerThread.join();
	}
	m_targetDeviceName = targetDeviceName;
	m_isRunning = true;
	// Start the background thread
	m_workerThread = std::thread(&AudioBridge::AudioLoop, this);
	return true;
}
void AudioBridge::Stop() {
    m_isRunning = false;
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}
ComPtr <IMMDevice> AudioBridge::FindRenderDeviceByName(IMMDeviceEnumerator* pEnumerator, const std::wstring& targetName) {


    ComPtr <IMMDeviceCollection> pEndpoints;
    UINT Devices = 0;
    ComPtr <IMMDevice> CandidateDevice;
    ComPtr <IPropertyStore> pProps;
    PROPVARIANT propValue;

    HRESULT hr = pEnumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &pEndpoints);

    if (FAILED(hr)) {
        std::cout << "Endpoint Enumeration Failed!\n";
        return nullptr;
    }
    std::cout << "Enumeration Succesful!\n";

    hr = pEndpoints->GetCount(&Devices);
    if (FAILED(hr)) {
        std::cout << "Endpoint Count retrieval Failed!\n";
        return nullptr;
    }
    std::cout << "Endpoint Count retrieved\n";



    for (UINT i = 0; i < Devices; i++) {
        hr = pEndpoints->Item(i, &CandidateDevice);
        if (FAILED(hr)) { continue; }

        hr = CandidateDevice->OpenPropertyStore(STGM_READ, &pProps);
        if (FAILED(hr)) { continue; }

        PropVariantInit(&propValue);

        hr = pProps->GetValue(PKEY_Device_FriendlyName, &propValue);

        if (SUCCEEDED(hr) && propValue.pwszVal != nullptr) {
            std::wstring deviceName(propValue.pwszVal);

            if (deviceName.find(targetName) != std::wstring::npos) {
                // MATCH FOUND: Clean up everything EXCEPT the correct device, then return it
                PropVariantClear(&propValue);
                return CandidateDevice;
            }
        }

        // NO MATCH: Clean up everything including this device, then move to the next loop cycle
        PropVariantClear(&propValue);
    }
    return nullptr;
}
void AudioBridge::AudioLoop() { //Guarantees CoUninitialize() and m_isRunning = false always run even if an error happens halfway through://
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        std::cout << "COM Initialization failed!\n";
        m_isRunning = false;
        return;
    }
    std::cout << "COM Initialized!\n";

    DWORD taskIndex = 0;
    HANDLE hTask = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
    if (hTask == nullptr) {
        std::cout << "Warning: Could not set Pro Audio priority.\n";
    }

    // All ComPtrs are created and destroyed cleanly inside here!
    while (m_isRunning) {
        RunSession();

        // If RunSession() returned while m_isRunning is still true,
        // a device disconnected or setup failed—pause briefly and retry.
        if (m_isRunning) {
            std::cout << "Stream interrupted. Reconnecting in 1 second...\n";
            for (int i = 0; i < 10 && m_isRunning; ++i) {
                Sleep(100);
            }
        }
    }
    if (hTask != nullptr) {
        AvRevertMmThreadCharacteristics(hTask);
    }
    CoUninitialize();
    m_isRunning = false;
}

void AudioBridge::RunSession() {

    ComPtr <IMMDeviceEnumerator> pEnumerator;
    ComPtr <IMMDevice> DeviceA_Capture;
    ComPtr <IAudioClient> DeviceA_AudioClient;
    WAVEFORMATEX* Audio_Format = nullptr;
    ComPtr <IAudioCaptureClient> pCaptureClient;

    const CLSID CLSID_MMDeviceEnumerator = __uuidof(MMDeviceEnumerator);

    HRESULT hr = CoCreateInstance(
        CLSID_MMDeviceEnumerator, NULL,
        CLSCTX_ALL,
        IID_PPV_ARGS(&pEnumerator));
    if (FAILED(hr)) {
        std::cout << "Failed to Create Instance!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }

    hr = pEnumerator->GetDefaultAudioEndpoint(
        eRender, eConsole, &DeviceA_Capture);
    if (FAILED(hr)) {
        std::cout << "Failed to get default device!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    hr = DeviceA_Capture->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, &DeviceA_AudioClient);
    if (FAILED(hr)) {
        std::cout << "Failed to activate audio client!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    hr = DeviceA_AudioClient->GetMixFormat(&Audio_Format);
    if (FAILED(hr)) {
        std::cout << "Failed to obtain audio format!\n";
		CoTaskMemFree(Audio_Format);
        return;
    }
    hr = DeviceA_AudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 1000000, 0, Audio_Format, NULL);
    if (FAILED(hr)) {
        std::cout << "Audio Loopback Initialization Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    hr = DeviceA_AudioClient->GetService(IID_PPV_ARGS(&pCaptureClient));
    if (FAILED(hr)) {
        std::cout << "Audio Capture Service Aquisition Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }


    //Virtual Mic Aquision

    ComPtr<IMMDevice> pRenderDevice = FindRenderDeviceByName(pEnumerator.Get(), m_targetDeviceName);
    if (pRenderDevice == nullptr) {
        std::cout << "Could not find virtual cable device!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    std::cout << "Locked onto Audio-Bridge Virtual Microphone!\n";

    //Mic Audio Client Startup

    ComPtr <IAudioClient> DeviceB_AudioClient;
    ComPtr <IAudioRenderClient> DeviceB_RenderClient;
    UINT32 renderBufferFrameCount = 0;

    HRESULT DVB = pRenderDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, &DeviceB_AudioClient);
    if (FAILED(DVB)) {
        std::cout << "Failed to activate audio client!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    DVB = DeviceB_AudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, Audio_Format, NULL);
    if (FAILED(DVB)) {
        std::cout << "Audio Render Initialization Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    DVB = DeviceB_AudioClient->GetService(IID_PPV_ARGS(&DeviceB_RenderClient));
    if (FAILED(DVB)) {
        std::cout << "Audio Render Service Aquisition Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    DVB = DeviceB_AudioClient->GetBufferSize(&renderBufferFrameCount);
    if (FAILED(DVB)) {
        std::cout << "Audio Buffer Size Request Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }


    // Pre-fill Device B with ~50ms of silence BEFORE Start()
    UINT32 preFillFrames = renderBufferFrameCount / 2;
    BYTE* pPreFillData = nullptr;
    DVB = DeviceB_RenderClient->GetBuffer(preFillFrames, &pPreFillData);
    if (SUCCEEDED(DVB)) {
        DeviceB_RenderClient->ReleaseBuffer(preFillFrames, AUDCLNT_BUFFERFLAGS_SILENT);
    }




    //Start Device A Audio Client
    hr = DeviceA_AudioClient->Start();
    if (FAILED(hr)) {
        std::cout << "Audio Capture Start Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }
    //Start Device B Audio Client
    DVB = DeviceB_AudioClient->Start();
    if (FAILED(DVB)) {
        std::cout << "Audio Render Start Failed!\n";
        CoTaskMemFree(Audio_Format);
        return;
    }

    DeviceChangeListener deviceListener;
    pEnumerator->RegisterEndpointNotificationCallback(&deviceListener);

    HANDLE hTimer = CreateWaitableTimerExW(
        nullptr,                               // Default security
        nullptr,                               // Unnamed timer
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, // Accurate sub-ms / 1-2ms wakeups
        TIMER_ALL_ACCESS                       // Permission to set & wait on it
    );
    if (hTimer == nullptr) {
        std::cout << "Failed to create high-res timer! Falling back to Sleep(1).\n";
    }

    LARGE_INTEGER waitTime;
    waitTime.QuadPart = -20000LL; // 2ms relative wait (10,000 ticks per ms)



    // Active Capture Process Begins Here//
    UINT32 packetLength = 0;
    UINT32 numFramesAvailable = 0;
    BYTE* pData = nullptr;
    DWORD flags = 0;
    UINT32 numFramesPadding = 0;
    BYTE* pRenderData = nullptr;
    UINT32 numFramesFree = 0;
    bool streamLost = false;

    while (m_isRunning && !deviceListener.defaultDeviceChanged) {


        if (hTimer != nullptr) {
            SetWaitableTimer(hTimer, &waitTime, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(hTimer, INFINITE);
        }
        else {
            Sleep(1); // Safe fallback if timer creation failed
        }


        hr = pCaptureClient->GetNextPacketSize(&packetLength);

        if (FAILED(hr)) {
            streamLost = true;
            break; // Exits the outer while (m_isRunning) loop cleanly
        }

        while (packetLength != 0) {
            // Grabs incoming capture buffer
            hr = pCaptureClient->GetBuffer(&pData, &numFramesAvailable, &flags, NULL, NULL);

            if (FAILED(hr)) {
                streamLost = true;
                break;
            }
            // Gets Outgoing Buffer
            DVB = DeviceB_AudioClient->GetCurrentPadding(&numFramesPadding);

            if (FAILED(DVB)) {
                pCaptureClient->ReleaseBuffer(numFramesAvailable);
                streamLost = true;
                break;
            }

            numFramesFree = renderBufferFrameCount - numFramesPadding;

            // If Device B ran completely dry during a silence gap, re-prime a ~33ms cushion first
            if (SUCCEEDED(DVB) && numFramesPadding == 0) {
                UINT32 cushionFrames = renderBufferFrameCount / 3;
                if (numFramesFree >= cushionFrames + numFramesAvailable) {
                    BYTE* pCushionData = nullptr;
                    if (SUCCEEDED(DeviceB_RenderClient->GetBuffer(cushionFrames, &pCushionData))) {
                        DeviceB_RenderClient->ReleaseBuffer(cushionFrames, AUDCLNT_BUFFERFLAGS_SILENT);
                        numFramesFree -= cushionFrames;
                    }
                }
            }


            if (SUCCEEDED(DVB) && numFramesAvailable > 0 && numFramesAvailable <= numFramesFree) {
                DVB = DeviceB_RenderClient->GetBuffer(numFramesAvailable, &pRenderData);
                if (SUCCEEDED(DVB)) {
                    if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                        DeviceB_RenderClient->ReleaseBuffer(numFramesAvailable, AUDCLNT_BUFFERFLAGS_SILENT);
                    }
                    else {
                        UINT32 bytesToCopy = numFramesAvailable * Audio_Format->nBlockAlign;
                        std::copy(pData, pData + bytesToCopy, pRenderData);
                        DVB = DeviceB_RenderClient->ReleaseBuffer(numFramesAvailable, 0);
                    }
                }
            }



            // Release the buffer back to Windows
            hr = pCaptureClient->ReleaseBuffer(numFramesAvailable);

            // Check if there is MORE audio waiting in the queue before we go back to Sleep
            hr = pCaptureClient->GetNextPacketSize(&packetLength);

            if (FAILED(hr)) {
                streamLost = true;
                break;
            }
        }
        if (streamLost) {
            break;
        }
    }

    if (hTimer != nullptr) {
        CloseHandle(hTimer);
    }
    pEnumerator->UnregisterEndpointNotificationCallback(&deviceListener);

    // Stops the engine
    hr = DeviceA_AudioClient->Stop();
    DVB = DeviceB_AudioClient->Stop();


    CoTaskMemFree(Audio_Format);
}