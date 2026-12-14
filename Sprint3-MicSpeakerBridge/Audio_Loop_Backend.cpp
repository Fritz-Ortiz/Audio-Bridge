// Sprint3-MicSpeakerBridge.cpp
//
#include <iostream>
#include <windows.h>
#include <mmdeviceapi.h>
#include <Audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <string>
#include <algorithm>
#include <conio.h>



IMMDevice* FindRenderDeviceByName(IMMDeviceEnumerator* pEnumerator, const std::wstring& targetName) {


    IMMDeviceCollection* pEndpoints = nullptr;
    UINT Devices = 0;
    IMMDevice* CandidateDevice = nullptr;
    IPropertyStore* pProps = nullptr;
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
        pEndpoints->Release();
        return nullptr;
    }
    std::cout << "Endpoint Count retrieved\n";



    for (UINT i = 0; i < Devices; i++) {
        hr = pEndpoints->Item(i, &CandidateDevice);
        hr = CandidateDevice->OpenPropertyStore(STGM_READ, &pProps);
        PropVariantInit(&propValue);
        hr = pProps->GetValue(PKEY_Device_FriendlyName, &propValue);
        
        if (SUCCEEDED(hr) && propValue.pwszVal != nullptr) {
            std::wstring deviceName(propValue.pwszVal);

            if (deviceName.find(targetName) != std::wstring::npos) {
                // MATCH FOUND: Clean up everything EXCEPT the correct device, then return it
                PropVariantClear(&propValue);
                pProps->Release();
                pEndpoints->Release();
                return CandidateDevice;
            }
        }

        // NO MATCH: Clean up everything including this device, then move to the next loop cycle
        PropVariantClear(&propValue);
        pProps->Release();
        CandidateDevice->Release();
    }
    pEndpoints->Release();
    return nullptr;
}








int main()
{

    IMMDeviceEnumerator* pEnumerator = nullptr;
    IMMDevice* DeviceA_Capture = nullptr;
    IAudioClient* DeviceA_AudioClient = nullptr;
    WAVEFORMATEX* Audio_Format = nullptr;
    IAudioCaptureClient* pCaptureClient = nullptr;

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        std::cout << "COM Initialization failed!\n";
        return -1;
    }
    std::cout << "COM Initialized!\n";

    const CLSID CLSID_MMDeviceEnumerator = __uuidof(MMDeviceEnumerator);
    const IID IID_IMMDeviceEnumerator = __uuidof(IMMDeviceEnumerator);

    hr = CoCreateInstance(
        CLSID_MMDeviceEnumerator, NULL,
        CLSCTX_ALL, IID_IMMDeviceEnumerator,
        (void**)&pEnumerator);


    hr = pEnumerator->GetDefaultAudioEndpoint(
        eRender, eConsole, &DeviceA_Capture);
    if (FAILED(hr)) {
        std::cout << "Failed to get default device!\n";
        return -1;
    }
    hr = DeviceA_Capture->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void**)&DeviceA_AudioClient);
    if (FAILED(hr)) {
        std::cout << "Failed to activate audio client!\n";
        return -1;
    }
    hr = DeviceA_AudioClient->GetMixFormat(&Audio_Format);
    if (FAILED(hr)) {
        std::cout << "Failed to obtain audio format!\n";
        return -1;
    }
    hr = DeviceA_AudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 1000000, 0, Audio_Format, NULL);
    if (FAILED(hr)) {
        std::cout << "Audio Loopback Initialization Failed!\n";
        return -1;
    }
    hr = DeviceA_AudioClient->GetService(__uuidof(IAudioCaptureClient), (void**)&pCaptureClient);
    if (FAILED(hr)) {
        std::cout << "Audio Capture Service Aquisition Failed!\n";
        return -1;
    }
    

    //Virtual Mic Aquision

    IMMDevice* pRenderDevice = FindRenderDeviceByName(pEnumerator, L"Audio-Bridge");
    if (pRenderDevice == nullptr) {
        std::cout << "Could not find virtual cable device!\n";
        return -1;
    }
    std::cout << "Locked onto Audio-Bridge Virtual Microphone!\n";

    //Mic Audio Client Startup

    IAudioClient* DeviceB_AudioClient = nullptr;
    IAudioRenderClient* DeviceB_RenderClient = nullptr;
    UINT32 renderBufferFrameCount = 0;

    HRESULT DVB = pRenderDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void**)&DeviceB_AudioClient);
    if (FAILED(DVB)) {
        std::cout << "Failed to activate audio client!\n";
        return -1;
    }
    DVB = DeviceB_AudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, Audio_Format, NULL);
    if (FAILED(DVB)) {
        std::cout << "Audio Render Initialization Failed!\n";
        return -1;
    }
    DVB = DeviceB_AudioClient->GetService(__uuidof(IAudioRenderClient), (void**)&DeviceB_RenderClient);
    if (FAILED(DVB)) {
        std::cout << "Audio Render Service Aquisition Failed!\n";
        return -1;
    }
    DVB = DeviceB_AudioClient->GetBufferSize(&renderBufferFrameCount);
    if (FAILED(DVB)) {
        std::cout << "Audio Buffer Size Request Failed!\n";
        return -1;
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
        return -1;
    }
    //Start Device B Audio Client
    DVB = DeviceB_AudioClient->Start();
    if (FAILED(DVB)) {
        std::cout << "Audio Render Start Failed!\n";
        return -1;
    }




    // Active Capture Process Begins Here//
    UINT32 packetLength = 0;
    UINT32 numFramesAvailable = 0;
    BYTE* pData = nullptr;
    DWORD flags = 0;
    UINT32 numFramesPadding = 0;
    BYTE* pRenderData = nullptr;
    UINT32 numFramesFree = 0;

    while (!_kbhit()) {

        Sleep(1);
        

        hr = pCaptureClient->GetNextPacketSize(&packetLength);

        while (packetLength != 0) {
            // 1. Grab incoming capture buffer
            hr = pCaptureClient->GetBuffer(&pData, &numFramesAvailable, &flags, NULL, NULL);
            if (FAILED(hr)) { break; }

            // Gets Outgoing Buffer
            DVB = DeviceB_AudioClient->GetCurrentPadding(&numFramesPadding);
            numFramesFree = renderBufferFrameCount - numFramesPadding;

            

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
        }


            // Release the buffer back to Windows
            hr = pCaptureClient->ReleaseBuffer(numFramesAvailable);

            // Check if there is MORE audio waiting in the queue before we go back to Sleep
            hr = pCaptureClient->GetNextPacketSize(&packetLength);
        }

    

    
    // Stops the engine
    hr = DeviceA_AudioClient->Stop();
    DVB= DeviceB_AudioClient->Stop();


    pCaptureClient->Release();
    DeviceA_AudioClient->Release();
    DeviceA_Capture->Release();
    DeviceB_RenderClient->Release();
    DeviceB_AudioClient->Release();
    pRenderDevice->Release();
    pEnumerator->Release();
    CoTaskMemFree(Audio_Format);
    CoUninitialize();
}