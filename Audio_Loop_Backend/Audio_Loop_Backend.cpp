#include "AudioBridge.h"
#include <iostream>
#include <conio.h>

int main() {
    AudioBridge bridge;

    std::cout << "Starting Audio-Bridge...\n";
    //bridge.Start(L"Audio-Bridge", CaptureMode::SingleApp, L"Spotify.exe");
    bridge.Start(L"Audio-Bridge");

    std::cout << "Bridge running in background! Press any key to stop...\n";
    _getch(); // Pauses main() here while the worker thread streams audio

    std::cout << "Stopping Audio-Bridge...\n";
    bridge.Stop();

    std::cout << "Stopped cleanly!\n";
    return 0;
}