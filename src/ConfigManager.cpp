#include "ConfigManager.h"

std::wstring ConfigManager::GetIniFilePath()
{
    wchar_t appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData))) {
        std::wstring dir = std::wstring(appData) + L"\\KanoAyu\\DiskEraser";
        CreateDirectoryW((std::wstring(appData) + L"\\KanoAyu").c_str(), nullptr);
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\KanoAyuDiskEraser.ini";
    }

    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring pathStr(exePath);
    size_t pos = pathStr.find_last_of(L"\\/");
    return ((pos != std::wstring::npos) ? pathStr.substr(0, pos) : L".") + L"\\KanoAyuDiskEraser.ini";
}

std::wstring ConfigManager::GetDefaultCertFolder()
{
    // In WinPE, if a removable USB drive is connected and writable, prefer a folder on that USB drive
    HKEY hMinNt = nullptr;
    bool isWinPe = (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT", 0, KEY_READ, &hMinNt) == ERROR_SUCCESS);
    if (hMinNt) {
        RegCloseKey(hMinNt);
    }

    if (isWinPe) {
        wchar_t drivesBuf[512] = {};
        DWORD len = GetLogicalDriveStringsW(510, drivesBuf);
        for (DWORD i = 0; i < len; ) {
            std::wstring root = &drivesBuf[i];
            i += static_cast<DWORD>(root.size()) + 1;
            if (root.size() < 2) {
                continue;
            }
            wchar_t letter = towupper(root[0]);
            if (letter == L'X' || letter == L'A' || letter == L'B') {
                continue;
            }
            UINT dtype = GetDriveTypeW(root.c_str());
            if (dtype == DRIVE_REMOVABLE) {
                std::wstring usbCertDir = root + L"KanoAyu_Erasure_Logs";
                if (CreateDirectoryW(usbCertDir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS) {
                    return usbCertDir;
                }
            }
        }
    }

    wchar_t docsPath[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docsPath)) && wcslen(docsPath) > 0) {
        std::wstring dir = std::wstring(docsPath) + L"\\KanoAyu Disk Eraser Certificates";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }

    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring pathStr(exePath);
    size_t pos = pathStr.find_last_of(L"\\/");
    std::wstring dir = ((pos != std::wstring::npos) ? pathStr.substr(0, pos) : L".") + L"\\Certificates";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

AppSettings ConfigManager::LoadSettings()
{
    AppSettings s;
    s.defaultCertDir = GetDefaultCertFolder();

    std::wstring iniPath = GetIniFilePath();
    wchar_t buf[MAX_PATH] = {};

    GetPrivateProfileStringW(L"General", L"OperatorName", L"KanoAyu", buf, MAX_PATH, iniPath.c_str());
    s.operatorName = buf;

    GetPrivateProfileStringW(L"General", L"OrganizationName", L"KanoAyu Tools Lab", buf, MAX_PATH, iniPath.c_str());
    s.organizationName = buf;

    GetPrivateProfileStringW(L"General", L"CertOutputDir", s.defaultCertDir.c_str(), buf, MAX_PATH, iniPath.c_str());
    s.defaultCertDir = buf;

    int stdVal = GetPrivateProfileIntW(L"Sanitization", L"DefaultStandard", static_cast<int>(EraseStandard::NistSp800_88_Rev1_Purge), iniPath.c_str());
    if (stdVal >= 0 && stdVal <= 7) {
        s.defaultStandard = static_cast<EraseStandard>(stdVal);
    }

    int verVal = GetPrivateProfileIntW(L"Sanitization", L"DefaultVerify", static_cast<int>(VerifyPolicy::QuickSampleVerify), iniPath.c_str());
    if (verVal >= 0 && verVal <= 2) {
        s.defaultVerify = static_cast<VerifyPolicy>(verVal);
    }

    int stampVal = GetPrivateProfileIntW(L"Sanitization", L"WriteDiskStamp", 0, iniPath.c_str());
    s.defaultStampPolicy = (stampVal == 1) ? DiskStampPolicy::SkipErasureStamp : DiskStampPolicy::WriteErasureStamp;

    int logVal = GetPrivateProfileIntW(L"Sanitization", L"EnableLogOutput", 0, iniPath.c_str());
    s.defaultLogPolicy = (logVal == 1) ? LogOutputPolicy::DisableFileLogs : LogOutputPolicy::EnableFileLogs;

    int modeVal = GetPrivateProfileIntW(L"Safety", L"DefaultExecMode", static_cast<int>(ExecutionMode::SimulationDryRun), iniPath.c_str());
    s.defaultExecMode = (modeVal == 1) ? ExecutionMode::RealHardwareWrite : ExecutionMode::SimulationDryRun;

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_SUBKEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD cbData = sizeof(buf);
        if (RegQueryValueExW(hKey, L"OperatorName", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &cbData) == ERROR_SUCCESS) {
            s.operatorName = buf;
        }
        RegCloseKey(hKey);
    }

    return s;
}

void ConfigManager::SaveSettings(const AppSettings& settings)
{
    std::wstring iniPath = GetIniFilePath();

    WritePrivateProfileStringW(L"General", L"OperatorName", settings.operatorName.c_str(), iniPath.c_str());
    WritePrivateProfileStringW(L"General", L"OrganizationName", settings.organizationName.c_str(), iniPath.c_str());
    WritePrivateProfileStringW(L"General", L"CertOutputDir", settings.defaultCertDir.c_str(), iniPath.c_str());

    wchar_t numBuf[16] = {};
    swprintf_s(numBuf, L"%d", static_cast<int>(settings.defaultStandard));
    WritePrivateProfileStringW(L"Sanitization", L"DefaultStandard", numBuf, iniPath.c_str());

    swprintf_s(numBuf, L"%d", static_cast<int>(settings.defaultVerify));
    WritePrivateProfileStringW(L"Sanitization", L"DefaultVerify", numBuf, iniPath.c_str());

    swprintf_s(numBuf, L"%d", static_cast<int>(settings.defaultStampPolicy));
    WritePrivateProfileStringW(L"Sanitization", L"WriteDiskStamp", numBuf, iniPath.c_str());

    swprintf_s(numBuf, L"%d", static_cast<int>(settings.defaultLogPolicy));
    WritePrivateProfileStringW(L"Sanitization", L"EnableLogOutput", numBuf, iniPath.c_str());

    swprintf_s(numBuf, L"%d", static_cast<int>(settings.defaultExecMode));
    WritePrivateProfileStringW(L"Safety", L"DefaultExecMode", numBuf, iniPath.c_str());

    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REG_SUBKEY, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(
            hKey,
            L"OperatorName",
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(settings.operatorName.c_str()),
            static_cast<DWORD>((settings.operatorName.size() + 1) * sizeof(wchar_t))
        );
        RegSetValueExW(
            hKey,
            L"OrganizationName",
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(settings.organizationName.c_str()),
            static_cast<DWORD>((settings.organizationName.size() + 1) * sizeof(wchar_t))
        );
        RegSetValueExW(
            hKey,
            L"CertOutputDir",
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(settings.defaultCertDir.c_str()),
            static_cast<DWORD>((settings.defaultCertDir.c_str() ? (settings.defaultCertDir.size() + 1) : 1) * sizeof(wchar_t))
        );
        RegCloseKey(hKey);
    }
}

void ConfigManager::ResetSettingsToDefault()
{
    RegDeleteTreeW(HKEY_CURRENT_USER, REG_SUBKEY);
    std::wstring iniPath = GetIniFilePath();
    DeleteFileW(iniPath.c_str());
}
