#pragma once

#include "Common.h"

class StampManager {
public:
    static HardwareProfile CollectMachineHardwareProfile(const DiskInfo& targetDisk);
    static DiskStampData BuildStampFromReport(const EraseResultReport& report);

    static bool WriteStampToDisk(
        HANDLE hDisk,
        DWORD sectorSize,
        const DiskStampData& stamp,
        std::function<void(const std::wstring&)> onLog
    );

    static bool ApplyStampToDisk(
        const DiskInfo& disk,
        const DiskStampData& stamp,
        std::function<void(const std::wstring&)> onLog
    );

    static bool ClearStampFromDisk(
        const DiskInfo& disk,
        std::function<void(const std::wstring&)> onLog
    );

    static DiskStampData ReadStampFromDisk(const DiskInfo& disk);

    static void ShowStampDialog(
        HWND hwndParent,
        const DiskStampData& stamp,
        const std::wstring& htmlCertPath,
        const EraseResultReport* optFullReport = nullptr,
        const DiskInfo* optTargetDisk = nullptr
    );

    static std::wstring SelectWritableFolderDialog(
        HWND hwndOwner,
        const std::wstring& currentPath
    );

    static bool IsPathOnVolatileOrReadOnlyMedia(const std::wstring& path, std::wstring& outReason);

private:
    static LRESULT CALLBACK StampDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK FolderPickerDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static void RenderStampCard(HDC hdc, const RECT& rcClient, const DiskStampData& stamp);
    static std::string WideToUtf8(const std::wstring& wstr);
    static std::string WideToAsciiSafe(const std::wstring& wstr);
    static std::wstring Utf8ToWide(const std::string& str);
    static std::string SanitizePipe(const std::string& s);
};
