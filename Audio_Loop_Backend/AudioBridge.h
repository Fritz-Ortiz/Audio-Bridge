#pragma once
#include <string>
#include <thread>
#include <atomic>
#include <windows.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

enum class CaptureMode {
    SystemWide,
    SingleApp
};
class AudioBridge {
public:
    AudioBridge() = default;   // Use the default empty constructor
    ~AudioBridge();            // Destructor: automatically cleans up when object dies

    // Prevent accidentally copying a live audio engine/thread
    AudioBridge(const AudioBridge&) = delete;
    AudioBridge& operator=(const AudioBridge&) = delete;

    // Public remote-control buttons for main()
    bool Start(
        const std::wstring& targetDeviceName,
        CaptureMode mode = CaptureMode::SystemWide,
        const std::wstring& targetProcessName = L""
    );
    void Stop();
    bool IsRunning() const;

private:
    // Internal functions only AudioBridge itself can call
    void AudioLoop();   // Runs on the background thread; handles COM init/uninit
    void RunSession();  // Holds your actual WASAPI setup + while loop
    Microsoft::WRL::ComPtr<IMMDevice> FindRenderDeviceByName(
        IMMDeviceEnumerator* pEnumerator,
        const std::wstring& targetName
    );
    DWORD FindProcessIdByName(const std::wstring& processName);
    // Member variables owned by this object
    CaptureMode m_captureMode{ CaptureMode::SystemWide };
    std::wstring m_targetProcessName;
    std::wstring m_targetDeviceName;
    std::thread m_workerThread;
    std::atomic<bool> m_isRunning{ false };
    
};