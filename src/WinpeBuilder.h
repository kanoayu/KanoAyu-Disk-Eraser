#pragma once

#include "Common.h"

struct WinpeBuildRequest {
    WinpeTargetKind targetKind = WinpeTargetKind::IsoImageFile;
    WinpeArchKind archKind = WinpeArchKind::Amd64_64Bit;
    WinpeBootStyle bootStyle = WinpeBootStyle::HybridUefiAndCsmBios;
    std::wstring usbDriveLetter;
    std::wstring outputIsoPath;
    std::wstring workingDirectory;
};

enum class WinpeOpResult {
    Success,
    Failed
};

class WinpeBuilder {
public:
    static AdkInstallState DetectAdkState();
    static std::wstring GetAdkRootPath();
    static bool HasCsmBiosBootFiles();
    static bool HasX86WinpeSupport();
    static WinpeOpResult DownloadOrInstallAdk(
        AdkPackageChoice choice,
        const std::wstring& saveDir,
        std::function<void(const std::wstring&)> onLog
    );
    static WinpeOpResult BuildBootableWinpeMedia(
        const WinpeBuildRequest& req,
        std::function<void(const std::wstring&)> onLog
    );

private:
    static WinpeOpResult RunCommandCapture(
        const std::wstring& cmdLine,
        std::function<void(const std::wstring&)> onLog
    );
    static void CopyRuntimeDllsToWinpeAppDir(
        const std::wstring& destAppDir,
        WinpeArchKind archKind,
        std::function<void(const std::wstring&)> onLog
    );
    static void InjectJapaneseLanguageAndFonts(
        const std::wstring& adkRoot,
        const std::wstring& mountDir,
        const std::wstring& peAppDir,
        WinpeArchKind archKind,
        std::function<void(const std::wstring&)> onLog
    );
    static void EnsureCsmAndUefiBootFilesInMedia(
        const std::wstring& adkRoot,
        const std::wstring& workDir,
        WinpeArchKind archKind,
        std::function<void(const std::wstring&)> onLog
    );
};
