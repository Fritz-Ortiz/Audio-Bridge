// Sprint2-Capture.cpp : This file contains the 'main' function. Program execution begins and ends there.
//
#include <iostream>
#include <windows.h>
#include <mmdeviceapi.h>
#include <Audioclient.h>
#include <vector>
#include <fstream>

int main()
{
    IMMDeviceEnumerator* pEnumerator = nullptr;
    IMMDevice* pDevice = nullptr;
    IAudioClient* pAudioClient = nullptr;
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

    // *** PASTE THE NEW Task 2 CODE RIGHT HERE ***
    hr = pEnumerator->GetDefaultAudioEndpoint(
        eRender, eConsole, &pDevice);
    if (FAILED(hr)) {
        std::cout << "Failed to get default device!\n";
        return -1;
    }
    hr = pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void**)&pAudioClient);
    if (FAILED(hr)) {
        std::cout << "Failed to activate audio client!\n";
        return -1;
    }
    hr = pAudioClient->GetMixFormat(&Audio_Format);
    if (FAILED(hr)) {
        std::cout << "Failed to obtain audio format!\n";
        return -1;
    }
    hr = pAudioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 0, 0, Audio_Format, NULL);
    if (FAILED(hr)) {
        std::cout << "Audio Loopback Initialization Failed!\n";
        return -1;
    }
    hr = pAudioClient->GetService(__uuidof(IAudioCaptureClient), (void**)&pCaptureClient);
    if (FAILED(hr)) {
        std::cout << "Audio Capture Service Aquisition Failed!\n";
        return -1;
    }
    hr = pAudioClient->Start();
    if (FAILED(hr)) {
        std::cout << "Audio Capture Start Failed!\n";
        return -1;
    }

    //Capture Process Begins Here//
    std::vector<BYTE> audioData;
    UINT32 packetLength = 0;
    UINT32 numFramesAvailable = 0;
    BYTE* pData = nullptr;
    DWORD flags = 0;

    for (int i = 0; i < 500; i++) {

        Sleep(10);

        hr = pCaptureClient->GetNextPacketSize(&packetLength);

        while (packetLength != 0) {

            // Grabs buffer
            hr = pCaptureClient->GetBuffer(&pData, &numFramesAvailable, &flags, NULL, NULL);


            // 1. The Math: Translate frames into total bytes
            UINT32 bytesToCopy = numFramesAvailable * Audio_Format->nBlockAlign;

            // 2. The Copy: Scoop the data into your vector
            audioData.insert(audioData.end(), pData, pData + bytesToCopy);

            // Release the buffer back to Windows
            hr = pCaptureClient->ReleaseBuffer(numFramesAvailable);

            // Check if there is MORE audio waiting in the queue before we go back to Sleep
            hr = pCaptureClient->GetNextPacketSize(&packetLength);
        }

    }
        
    
    // Stops the engine
    hr = pAudioClient->Stop();


    // Creates a new binary file named "captured_audio.raw"
    std::ofstream outFile("captured_audio.raw", std::ios::binary);

    // Writes the entire vector into the file
    outFile.write(reinterpret_cast<const char*>(audioData.data()), audioData.size());

    // Closes the file to save it safely
    outFile.close();

    std::cout << "Audio successfully saved to captured_audio.raw!\n";

    pCaptureClient->Release();
    pAudioClient->Release();
    pDevice->Release();
    pEnumerator->Release();
    CoTaskMemFree(Audio_Format);
    CoUninitialize();
}