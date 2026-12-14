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
#include <wrl/client.h>
using Microsoft::WRL::ComPtr; //clears memory in case of crash



ComPtr <IMMDevice> FindRenderDeviceByName(IMMDeviceEnumerator* pEnumerator, const std::wstring& targetName) {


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
        hr = CandidateDevice->OpenPropertyStore(STGM_READ, &pProps);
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








int main()
{

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        std::cout << "COM Initialization failed!\n";
        return -1;
    }
    std::cout << "COM Initialized!\n";
    {
    ComPtr <IMMDeviceEnumerator> pEnumerator;
    ComPtr <IMMDevice> DeviceA_Capture;
    ComPtr <IAudioClient> DeviceA_AudioClient;
    WAVEFORMATEX* Audio_Format = nullptr;
    ComPtr <IAudioCaptureClient> pCaptureClient;

    const CLSID CLSID_MMDeviceEnumerator = __uuidof(MMDeviceEnumerator);

    hr = CoCreateInstance(
        CLSID_MMDeviceEnumerator, NULL,
        CLSCTX_ALL,
        IID_PPV_ARGS(&pEnumerator));
    if (FAILED(hr)) {
        std::cout << "Failed to Create Instance!\n";
        return -1;
    }

    hr = pEnumerator->GetDefaultAudioEndpoint(
        eRender, eConsole, &DeviceA_Capture);
    if (FAILED(hr)) {
        std::cout << "Failed to get default device!\n";
        return -1;
    }
    hr = DeviceA_Capture->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, &DeviceA_AudioClient);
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
    hr = DeviceA_AudioClient->GetService(IID_PPV_ARGS(&pCaptureClient));
    if (FAILED(hr)) {
        std::cout << "Audio Capture Service Aquisition Failed!\n";
        return -1;
    }
    

    //Virtual Mic Aquision

    ComPtr<IMMDevice> pRenderDevice = FindRenderDeviceByName(pEnumerator.Get(), L"Audio-Bridge");
    if (pRenderDevice == nullptr) {
        std::cout << "Could not find virtual cable device!\n";
        return -1;
    }
    std::cout << "Locked onto Audio-Bridge Virtual Microphone!\n";

    //Mic Audio Client Startup

    ComPtr <IAudioClient> DeviceB_AudioClient;
    ComPtr <IAudioRenderClient> DeviceB_RenderClient;
    UINT32 renderBufferFrameCount = 0;

    HRESULT DVB = pRenderDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, &DeviceB_AudioClient);
    if (FAILED(DVB)) {
        std::cout << "Failed to activate audio client!\n";
        return -1;
    }
    DVB = DeviceB_AudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, Audio_Format, NULL);
    if (FAILED(DVB)) {
        std::cout << "Audio Render Initialization Failed!\n";
        return -1;
    }
    DVB = DeviceB_AudioClient->GetService(IID_PPV_ARGS(&DeviceB_RenderClient));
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

    std::cout << "Bridge running. Press any key to stop...\n";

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



            // Release the buffer back to Windows
            hr = pCaptureClient->ReleaseBuffer(numFramesAvailable);

            // Check if there is MORE audio waiting in the queue before we go back to Sleep
            hr = pCaptureClient->GetNextPacketSize(&packetLength);
        }
    }
    

    
    // Stops the engine
    hr = DeviceA_AudioClient->Stop();
    DVB= DeviceB_AudioClient->Stop();


    CoTaskMemFree(Audio_Format);
    }
    CoUninitialize();
}