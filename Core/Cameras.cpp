#include "Core.h"

#include <Windows.h>
#include <dshow.h>
#include <wrl/client.h>
#include <SetupAPI.h>
#include <cfgmgr32.h>
#include <algorithm>
#include <cwctype>
#include <set>

namespace DigitalTwin
{
    std::wstring CameraIdentity(std::wstring value)
    {
        std::transform(value.begin(), value.end(), value.begin(), towlower);
        if (value.starts_with(L"dshow:"))
        {
            value.erase(0, 6);
        }
        if (value.starts_with(L"pnp:"))
        {
            value.erase(0, 4);
        }
        if (value.starts_with(L"@device:pnp:"))
        {
            value.erase(0, 12);
        }
        if (value.starts_with(L"\\\\?\\"))
        {
            value.erase(0, 4);
        }
        std::replace(value.begin(), value.end(), L'#', L'\\');
        const auto suffix = value.find(L"\\{");
        if (suffix != std::wstring::npos)
        {
            value.erase(suffix);
        }
        return value;
    }

    bool IsCameraCandidate(std::wstring description, std::wstring category)
    {
        std::transform(description.begin(), description.end(), description.begin(), towlower);
        std::transform(category.begin(), category.end(), category.begin(), towlower);
        if (category == L"camera" || category == L"image")
        {
            return true;
        }
        for (const auto* keyword :
             {L"camera",
              L"webcam",
              L"相机",
              L"摄像",
              L"海康机器人",
              L"hikrobot",
              L"basler",
              L"大恒",
              L"daheng",
              L"mindvision",
              L"迈德威视",
              L"allied vision",
              L"the imaging source",
              L"ids imaging",
              L"gige vision",
              L"genicam",
              L"flir",
              L"teledyne",
              L"point grey",
              L"baumer",
              L"ueye",
              L"dalsa",
              L"euresys",
              L"图像采集",
              L"工业视觉"})
        {
            if (description.find(keyword) != std::wstring::npos)
            {
                return true;
            }
        }
        return false;
    }

    std::vector<CameraInfo> DiscoverCameras()
    {
        using Microsoft::WRL::ComPtr;
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool uninitialize = SUCCEEDED(initialized);
        std::vector<CameraInfo> cameras;
        {
            ComPtr<ICreateDevEnum> devices;
            if (SUCCEEDED(CoCreateInstance(
                    CLSID_SystemDeviceEnum,
                    nullptr,
                    CLSCTX_INPROC_SERVER,
                    IID_PPV_ARGS(devices.GetAddressOf())
                )))
            {
                ComPtr<IEnumMoniker> enumerator;
                if (devices->CreateClassEnumerator(
                        CLSID_VideoInputDeviceCategory, enumerator.GetAddressOf(), 0
                    )
                    == S_OK)
                {
                    ComPtr<IMoniker> moniker;
                    int index = 0;
                    while (enumerator->Next(1, moniker.ReleaseAndGetAddressOf(), nullptr) == S_OK)
                    {
                        CameraInfo camera;
                        camera.index = index++;
                        LPOLESTR displayName = nullptr;
                        if (SUCCEEDED(moniker->GetDisplayName(nullptr, nullptr, &displayName)))
                        {
                            camera.deviceId = displayName;
                            CoTaskMemFree(displayName);
                        }
                        ComPtr<IPropertyBag> properties;
                        if (SUCCEEDED(moniker->BindToStorage(
                                nullptr, nullptr, IID_PPV_ARGS(properties.GetAddressOf())
                            )))
                        {
                            VARIANT name;
                            VariantInit(&name);
                            if (SUCCEEDED(properties->Read(L"FriendlyName", &name, nullptr))
                                && name.vt == VT_BSTR)
                            {
                                camera.name = name.bstrVal;
                            }
                            VariantClear(&name);
                            VariantInit(&name);
                            if (SUCCEEDED(properties->Read(L"DevicePath", &name, nullptr))
                                && name.vt == VT_BSTR && SysStringLen(name.bstrVal) > 0)
                            {
                                camera.deviceId = name.bstrVal;
                            }
                            VariantClear(&name);
                        }
                        if (camera.name.empty())
                        {
                            camera.name = L"Camera " + std::to_wstring(camera.index);
                        }
                        if (camera.deviceId.empty())
                        {
                            camera.index = -1;
                            camera.name += L"（设备标识不可读）";
                        }
                        else
                        {
                            camera.deviceId = L"dshow:" + camera.deviceId;
                        }
                        cameras.push_back(std::move(camera));
                    }
                }
            }
        }
        if (uninitialize)
        {
            CoUninitialize();
        }
        // 通过原生 SetupAPI 补充工业相机候选清单，不把专用设备误标为可直接采集。
        const auto devices =
            SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
        if (devices != INVALID_HANDLE_VALUE)
        {
            std::set<std::wstring> known;
            for (const auto& camera : cameras)
            {
                known.insert(CameraIdentity(camera.deviceId));
            }
            const auto property = [&](SP_DEVINFO_DATA& device, DWORD key)
            {
                wchar_t buffer[4096] = {};
                if (SetupDiGetDeviceRegistryPropertyW(
                        devices,
                        &device,
                        key,
                        nullptr,
                        reinterpret_cast<PBYTE>(buffer),
                        sizeof(buffer),
                        nullptr
                    ))
                {
                    return std::wstring(buffer);
                }
                return std::wstring();
            };
            SP_DEVINFO_DATA device = {};
            device.cbSize = sizeof(device);
            for (DWORD index = 0; SetupDiEnumDeviceInfo(devices, index, &device); ++index)
            {
                auto name = property(device, SPDRP_FRIENDLYNAME);
                if (name.empty())
                {
                    name = property(device, SPDRP_DEVICEDESC);
                }
                if (!IsCameraCandidate(
                        name + L" " + property(device, SPDRP_MFG), property(device, SPDRP_CLASS)
                    ))
                {
                    continue;
                }
                wchar_t identifier[MAX_DEVICE_ID_LEN] = {};
                if (!SetupDiGetDeviceInstanceIdW(
                        devices, &device, identifier, MAX_DEVICE_ID_LEN, nullptr
                    ))
                {
                    continue;
                }
                if (known.insert(CameraIdentity(identifier)).second)
                {
                    cameras.push_back(
                        {-1, name + L"（需厂商 SDK / 驱动）", L"pnp:" + std::wstring(identifier)}
                    );
                }
            }
            SetupDiDestroyDeviceInfoList(devices);
        }
        return cameras;
    }
}
