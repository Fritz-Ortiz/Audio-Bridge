//Gets list of all currently connected audio devices//

#include <iostream>
#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>

int main()
{
    IMMDeviceEnumerator* pEnumerator = nullptr;
    IMMDeviceCollection* pEndpoints = nullptr;
    UINT Devices = 0;
    IMMDevice* pDevice = nullptr;
    IPropertyStore* pProps = nullptr;
    PROPVARIANT propValue;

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

    hr = pEnumerator->EnumAudioEndpoints(
        eRender, DEVICE_STATE_ACTIVE,
        &pEndpoints);
    if (FAILED(hr)) {
        std::cout << "Endpoint Enumeration Failed!\n";
        return -1;
    }
    std::cout << "Enumeration Succesful!\n";

    hr = pEndpoints->GetCount(&Devices);

    for (UINT i = 0; i < Devices; i++) {
        hr = pEndpoints->Item(i, &pDevice);
        hr = pDevice->OpenPropertyStore(STGM_READ, &pProps);
        PropVariantInit(&propValue);
        hr = pProps->GetValue(PKEY_Device_FriendlyName, &propValue);
        std::wcout << L"Found Device: " << propValue.pwszVal << L"\n";
        PropVariantClear(&propValue);
        pProps->Release();
        pDevice->Release();

    }
    pEndpoints->Release();
    pEnumerator->Release();
    CoUninitialize();
}