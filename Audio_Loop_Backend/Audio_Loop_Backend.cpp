#include "AudioBridge.h"
#include <iostream>
#include <string>
#include <conio.h>

int main() {
    AudioBridge bridge;

    std::wcout << L"=== Audio-Bridge ===\n";
    std::wcout << L"1. Full System Audio\n";
    std::wcout << L"2. Single App (Process Loopback)\n";
    std::wcout << L"Select mode (1 or 2): ";

    std::wstring choice;
    std::getline(std::wcin, choice);

    if (choice == L"2") {
        std::wcout << L"Enter app executable name (e.g., rekordbox.exe or Spotify.exe): ";
        std::wstring appName;
        std::getline(std::wcin, appName);

        std::wcout << L"Starting Single-App Bridge for " << appName << L"...\n";
        bridge.Start(L"Audio-Bridge", CaptureMode::SingleApp, appName);
    }
    else {
        std::wcout << L"Starting Full System Audio-Bridge...\n";
        bridge.Start(L"Audio-Bridge", CaptureMode::SystemWide);
    }

    std::wcout << L"Bridge running in background! Press any key to stop...\n";
    _getch();

    std::wcout << L"Stopping Audio-Bridge...\n";
    bridge.Stop();

    std::wcout << L"Stopped cleanly!\n";
    return 0;
}