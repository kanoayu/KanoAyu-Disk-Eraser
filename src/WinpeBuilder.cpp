#include "WinpeBuilder.h"

std::wstring WinpeBuilder::GetAdkRootPath()
{
    const wchar_t* candidates[] = {
        L"C:\\Program Files (x86)\\Windows Kits\\10\\Assessment and Deployment Kit",
        L"C:\\Program Files\\Windows Kits\\10\\Assessment and Deployment Kit"
    };

    for (const wchar_t* path : candidates) {
        DWORD attr = GetFileAttributesW(path);
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            return path;
        }
    }

    return candidates[0];
}

AdkInstallState WinpeBuilder::DetectAdkState()
{
    std::wstring adkRoot = GetAdkRootPath();
    std::wstring deployEnv = adkRoot + L"\\Deployment Tools\\DandISetEnv.bat";
    std::wstring copypeCmd = adkRoot + L"\\Windows Preinstallation Environment\\copype.cmd";

    bool hasAdk = (GetFileAttributesW(deployEnv.c_str()) != INVALID_FILE_ATTRIBUTES);
    bool hasWinpe = (GetFileAttributesW(copypeCmd.c_str()) != INVALID_FILE_ATTRIBUTES);

    if (hasAdk && hasWinpe) {
        return AdkInstallState::BothInstalled;
    }

    if (hasAdk) {
        return AdkInstallState::AdkOnlyInstalled;
    }

    return AdkInstallState::NotInstalled;
}

bool WinpeBuilder::HasCsmBiosBootFiles()
{
    std::wstring adkRoot = GetAdkRootPath();
    std::wstring etfsBoot = adkRoot + L"\\Deployment Tools\\amd64\\Oscdimg\\etfsboot.com";
    std::wstring bootMgr = adkRoot + L"\\Windows Preinstallation Environment\\amd64\\Media\\bootmgr";

    return (GetFileAttributesW(etfsBoot.c_str()) != INVALID_FILE_ATTRIBUTES) &&
           (GetFileAttributesW(bootMgr.c_str()) != INVALID_FILE_ATTRIBUTES);
}

bool WinpeBuilder::HasX86WinpeSupport()
{
    std::wstring adkRoot = GetAdkRootPath();
    std::wstring x86Wim = adkRoot + L"\\Windows Preinstallation Environment\\x86\\en-us\\winpe.wim";
    return (GetFileAttributesW(x86Wim.c_str()) != INVALID_FILE_ATTRIBUTES);
}

WinpeOpResult WinpeBuilder::RunCommandCapture(
    const std::wstring& cmdLine,
    std::function<void(const std::wstring&)> onLog)
{
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE hRead = nullptr;
    HANDLE hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        return WinpeOpResult::Failed;
    }

    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi = {};
    std::wstring mutableCmd = L"cmd.exe /c \"" + cmdLine + L"\"";

    BOOL started = CreateProcessW(
        nullptr,
        &mutableCmd[0],
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi
    );
    CloseHandle(hWrite);

    if (!started) {
        CloseHandle(hRead);
        return WinpeOpResult::Failed;
    }

    char buf[512] = {};
    DWORD bytesRead = 0;
    std::string lineBuffer;

    while (ReadFile(hRead, buf, sizeof(buf) - 1, &bytesRead, nullptr) && bytesRead > 0) {
        buf[bytesRead] = '\0';
        lineBuffer += buf;

        size_t pos = 0;
        while ((pos = lineBuffer.find('\n')) != std::string::npos) {
            std::string singleLine = lineBuffer.substr(0, pos);
            if (!singleLine.empty() && singleLine.back() == '\r') {
                singleLine.pop_back();
            }
            lineBuffer.erase(0, pos + 1);

            if (!singleLine.empty() && onLog) {
                int wlen = MultiByteToWideChar(CP_ACP, 0, singleLine.c_str(), -1, nullptr, 0);
                if (wlen > 0) {
                    std::wstring wline(wlen - 1, L'\0');
                    MultiByteToWideChar(CP_ACP, 0, singleLine.c_str(), -1, &wline[0], wlen);
                    onLog(L"  " + wline);
                }
            }
        }
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hRead);

    return (exitCode == 0) ? WinpeOpResult::Success : WinpeOpResult::Failed;
}

WinpeOpResult WinpeBuilder::DownloadOrInstallAdk(
    AdkPackageChoice choice,
    const std::wstring& saveDir,
    std::function<void(const std::wstring&)> onLog)
{
    std::wstring dlDir = saveDir;
    if (dlDir.empty()) {
        wchar_t tempPath[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tempPath);
        dlDir = std::wstring(tempPath) + L"KanoAyu_ADK_Downloads";
    }
    CreateDirectoryW(dlDir.c_str(), nullptr);

    if (choice == AdkPackageChoice::DownloadInstallersToFolder) {
        if (onLog) {
            onLog(L"[ADK DOWNLOADER] Windows 10 ADK (x86/x64対応) & Windows 11 ADK 公式インストーラーを保存しています: " + dlDir);
        }

        RunCommandCapture(
            L"curl.exe -L \"https://go.microsoft.com/fwlink/?linkid=2120254\" -o \"" + dlDir + L"\\adksetup_win10_x86_x64.exe\"",
            onLog
        );
        RunCommandCapture(
            L"curl.exe -L \"https://go.microsoft.com/fwlink/?linkid=2120253\" -o \"" + dlDir + L"\\adkwinpesetup_win10_x86_x64.exe\"",
            onLog
        );
        RunCommandCapture(
            L"curl.exe -L \"https://go.microsoft.com/fwlink/?linkid=2271337\" -o \"" + dlDir + L"\\adksetup_win11.exe\"",
            onLog
        );
        RunCommandCapture(
            L"curl.exe -L \"https://go.microsoft.com/fwlink/?linkid=2271338\" -o \"" + dlDir + L"\\adkwinpesetup_win11.exe\"",
            onLog
        );

        if (onLog) {
            onLog(L"[ADK DOWNLOADER] 公式インストーラー一式のダウンロードが完了しました！");
        }
        ShellExecuteW(nullptr, L"open", dlDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return WinpeOpResult::Success;
    }

    if (choice == AdkPackageChoice::Win10AdkAndPe_X86AndX64) {
        if (onLog) {
            onLog(L"[ADK INSTALLER] Windows 10 ADK + WinPE Add-on (x86 32bit & x64 64bit / CSM & UEFI両対応) を導入しています...");
        }

        std::wstring adkExe = dlDir + L"\\adksetup_win10.exe";
        std::wstring peExe  = dlDir + L"\\adkwinpesetup_win10.exe";

        if (DetectAdkState() == AdkInstallState::NotInstalled) {
            RunCommandCapture(
                L"curl.exe -L \"https://go.microsoft.com/fwlink/?linkid=2120254\" -o \"" + adkExe + L"\"",
                onLog
            );
            RunCommandCapture(
                L"\"" + adkExe + L"\" /quiet /norestart /features OptionId.DeploymentTools",
                onLog
            );
        }

        RunCommandCapture(
            L"curl.exe -L \"https://go.microsoft.com/fwlink/?linkid=2120253\" -o \"" + peExe + L"\"",
            onLog
        );
        RunCommandCapture(
            L"\"" + peExe + L"\" /quiet /norestart /features OptionId.WindowsPreinstallationEnvironment",
            onLog
        );

        // If Windows 11 ADK is already installed, Win10 setup skips due to higher version.
        // In that case, extract the x86 32-bit Win10 PE MSI packages side-by-side!
        if (!HasX86WinpeSupport()) {
            if (onLog) {
                onLog(L"[WIN10 x86 PE] 既存ADK環境へ Windows 10 x86 (32-bit) WinPE コンポーネントをサイドバイサイド展開しています...");
            }
            std::wstring layoutDir = dlDir + L"\\layout_win10pe";
            std::wstring extractDir = dlDir + L"\\extracted_win10pe";
            RunCommandCapture(L"\"" + peExe + L"\" /layout \"" + layoutDir + L"\" /quiet", onLog);

            std::wstring msiBase = layoutDir + L"\\Installers\\Windows PE x86 x64-x86_en-us.msi";
            std::wstring msiWims = layoutDir + L"\\Installers\\Windows PE x86 x64 wims-x86_en-us.msi";

            RunCommandCapture(L"msiexec.exe /a \"" + msiBase + L"\" /qn TARGETDIR=\"" + extractDir + L"\"", onLog);
            RunCommandCapture(L"msiexec.exe /a \"" + msiWims + L"\" /qn TARGETDIR=\"" + extractDir + L"\"", onLog);

            std::wstring srcX86 = extractDir + L"\\Windows Kits\\10\\Assessment and Deployment Kit\\Windows Preinstallation Environment\\x86";
            std::wstring dstX86 = GetAdkRootPath() + L"\\Windows Preinstallation Environment\\x86";
            RunCommandCapture(L"xcopy /E /I /Y \"" + srcX86 + L"\" \"" + dstX86 + L"\"", onLog);

            std::wstring srcOscdX86 = extractDir + L"\\Windows Kits\\10\\Assessment and Deployment Kit\\Deployment Tools\\x86";
            std::wstring dstOscdX86 = GetAdkRootPath() + L"\\Deployment Tools\\x86";
            if (GetFileAttributesW(srcOscdX86.c_str()) != INVALID_FILE_ATTRIBUTES) {
                RunCommandCapture(L"xcopy /E /I /Y \"" + srcOscdX86 + L"\" \"" + dstOscdX86 + L"\"", onLog);
            }
        }

        if (DetectAdkState() == AdkInstallState::BothInstalled) {
            if (onLog) {
                onLog(L"[ADK INSTALLER] Windows 10 PE (x86 32bit / x64) 環境の準備が完了しました！");
            }
            return WinpeOpResult::Success;
        }
    }

    if (onLog) {
        onLog(L"[ADK INSTALLER] Windows 11 ADK + WinPE Add-on の自動導入を開始します...");
    }

    RunCommandCapture(
        L"winget install --id Microsoft.WindowsADK -e --accept-package-agreements --accept-source-agreements",
        onLog
    );
    RunCommandCapture(
        L"winget install --id Microsoft.WindowsADK.WinPEAddon -e --accept-package-agreements --accept-source-agreements",
        onLog
    );

    if (DetectAdkState() == AdkInstallState::BothInstalled) {
        if (onLog) {
            onLog(L"[ADK INSTALLER] Windows ADK および WinPE Add-on の導入が確認されました！");
        }
        return WinpeOpResult::Success;
    }

    return WinpeOpResult::Failed;
}

void WinpeBuilder::CopyRuntimeDllsToWinpeAppDir(
    const std::wstring& destAppDir,
    WinpeArchKind archKind,
    std::function<void(const std::wstring&)> onLog)
{
    const wchar_t* runtimeDlls[] = {
        L"vcruntime140.dll",
        L"vcruntime140_1.dll",
        L"msvcp140.dll",
        L"msvcp140_1.dll",
        L"msvcp140_2.dll",
        L"concrt140.dll",
        L"ucrtbase.dll"
    };

    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring appDir(exePath);
    size_t lastSlash = appDir.find_last_of(L"\\/");
    appDir = (lastSlash != std::wstring::npos) ? appDir.substr(0, lastSlash) : L".";

    if (archKind == WinpeArchKind::X86_32Bit_Win10PE) {
        std::wstring localX86Dir = appDir + L"\\x86";
        std::wstring sysWow64Dir = L"C:\\Windows\\SysWOW64";

        for (const wchar_t* dllName : runtimeDlls) {
            std::wstring localSrc = localX86Dir + L"\\" + dllName;
            std::wstring sysSrc   = sysWow64Dir + L"\\" + dllName;
            std::wstring destFile = destAppDir + L"\\" + dllName;

            if (GetFileAttributesW(localSrc.c_str()) != INVALID_FILE_ATTRIBUTES) {
                CopyFileW(localSrc.c_str(), destFile.c_str(), FALSE);
                if (onLog) {
                    onLog(L"[WINPE x86 DLL] 32-bit 動的ライブラリ同梱: " + std::wstring(dllName));
                }
            } else if (GetFileAttributesW(sysSrc.c_str()) != INVALID_FILE_ATTRIBUTES) {
                CopyFileW(sysSrc.c_str(), destFile.c_str(), FALSE);
                if (onLog) {
                    onLog(L"[WINPE x86 DLL] SysWOW64 32-bit 動的ライブラリ同梱: " + std::wstring(dllName));
                }
            }
        }
        return;
    }

    wchar_t sysDir[MAX_PATH] = {};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    std::wstring sysPath(sysDir);

    for (const wchar_t* dllName : runtimeDlls) {
        std::wstring localSrc = appDir + L"\\" + dllName;
        std::wstring sysSrc = sysPath + L"\\" + dllName;
        std::wstring destFile = destAppDir + L"\\" + dllName;

        if (GetFileAttributesW(localSrc.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW(localSrc.c_str(), destFile.c_str(), FALSE);
            if (onLog) {
                onLog(L"[WINPE x64 DLL] 64-bit 動的ライブラリ同梱: " + std::wstring(dllName));
            }
        } else if (GetFileAttributesW(sysSrc.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW(sysSrc.c_str(), destFile.c_str(), FALSE);
            if (onLog) {
                onLog(L"[WINPE x64 DLL] システム動的ライブラリ同梱: " + std::wstring(dllName));
            }
        }
    }
}

void WinpeBuilder::InjectJapaneseLanguageAndFonts(
    const std::wstring& adkRoot,
    const std::wstring& mountDir,
    const std::wstring& peAppDir,
    WinpeArchKind archKind,
    std::function<void(const std::wstring&)> onLog)
{
    std::wstring archFolder = (archKind == WinpeArchKind::X86_32Bit_Win10PE) ? L"x86" : L"amd64";
    std::wstring ocsDir = adkRoot + L"\\Windows Preinstallation Environment\\" + archFolder + L"\\WinPE_OCs";

    std::wstring fontCab = ocsDir + L"\\WinPE-FontSupport-JA-JP.cab";
    std::wstring lpCab   = ocsDir + L"\\ja-jp\\lp.cab";

    // 1. Apply Official ADK Japanese Font Support & Language Pack CABs if present
    if (GetFileAttributesW(fontCab.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (onLog) {
            onLog(L"[JA-JP LOCALE] WinPE-FontSupport-JA-JP.cab (日本語フォントサポート) を適用中...");
        }
        RunCommandCapture(
            L"dism.exe /Image:\"" + mountDir + L"\" /Add-Package /PackagePath:\"" + fontCab + L"\"",
            onLog
        );
    }

    if (GetFileAttributesW(lpCab.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (onLog) {
            onLog(L"[JA-JP LOCALE] ja-jp\\lp.cab (日本語言語パック) を適用中...");
        }
        RunCommandCapture(
            L"dism.exe /Image:\"" + mountDir + L"\" /Add-Package /PackagePath:\"" + lpCab + L"\"",
            onLog
        );
        RunCommandCapture(
            L"dism.exe /Image:\"" + mountDir + L"\" /Set-AllIntl:ja-JP",
            onLog
        );
        RunCommandCapture(
            L"dism.exe /Image:\"" + mountDir + L"\" /Set-LayeredDriver:6",
            onLog
        );
    }

    // 2. Directly copy Japanese TTC fonts from Host Windows into WinPE Windows\Fonts and App\Fonts
    std::wstring peWinFonts = mountDir + L"\\Windows\\Fonts";
    std::wstring peAppFonts = peAppDir + L"\\Fonts";
    CreateDirectoryW(peWinFonts.c_str(), nullptr);
    CreateDirectoryW(peAppFonts.c_str(), nullptr);

    const wchar_t* jpFontFiles[] = {
        L"msgothic.ttc",
        L"YuGothM.ttc",
        L"YuGothB.ttc",
        L"meiryo.ttc"
    };

    for (const wchar_t* fName : jpFontFiles) {
        std::wstring hostFont = std::wstring(L"C:\\Windows\\Fonts\\") + fName;
        if (GetFileAttributesW(hostFont.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW(hostFont.c_str(), (peWinFonts + L"\\" + fName).c_str(), FALSE);
            CopyFileW(hostFont.c_str(), (peAppFonts + L"\\" + fName).c_str(), FALSE);
        }
    }

    // 3. Register Fonts and SystemLink Font Fallback in WinPE offline SOFTWARE registry hive
    std::wstring softHive = mountDir + L"\\Windows\\System32\\config\\SOFTWARE";
    if (GetFileAttributesW(softHive.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (onLog) {
            onLog(L"[JA-JP FONTS] WinPE レジストリへ日本語フォント (MS UI Gothic / Yu Gothic UI) と FontLink を登録中...");
        }
        RunCommandCapture(L"reg.exe load HKLM\\KADE_PESOFT \"" + softHive + L"\"", nullptr);
        RunCommandCapture(L"reg.exe add \"HKLM\\KADE_PESOFT\\Microsoft\\Windows NT\\CurrentVersion\\Fonts\" /v \"MS Gothic & MS PGothic & MS UI Gothic (TrueType)\" /t REG_SZ /d \"msgothic.ttc\" /f", nullptr);
        RunCommandCapture(L"reg.exe add \"HKLM\\KADE_PESOFT\\Microsoft\\Windows NT\\CurrentVersion\\Fonts\" /v \"Yu Gothic Medium & Yu Gothic UI Regular (TrueType)\" /t REG_SZ /d \"YuGothM.ttc\" /f", nullptr);
        RunCommandCapture(L"reg.exe add \"HKLM\\KADE_PESOFT\\Microsoft\\Windows NT\\CurrentVersion\\FontLink\\SystemLink\" /v \"Segoe UI\" /t REG_MULTI_SZ /d \"msgothic.ttc,MS UI Gothic\" /f", nullptr);
        RunCommandCapture(L"reg.exe add \"HKLM\\KADE_PESOFT\\Microsoft\\Windows NT\\CurrentVersion\\FontLink\\SystemLink\" /v \"Tahoma\" /t REG_MULTI_SZ /d \"msgothic.ttc,MS UI Gothic\" /f", nullptr);
        RunCommandCapture(L"reg.exe add \"HKLM\\KADE_PESOFT\\Microsoft\\Windows NT\\CurrentVersion\\FontLink\\SystemLink\" /v \"Microsoft Sans Serif\" /t REG_MULTI_SZ /d \"msgothic.ttc,MS UI Gothic\" /f", nullptr);
        RunCommandCapture(L"reg.exe add \"HKLM\\KADE_PESOFT\\Microsoft\\Windows NT\\CurrentVersion\\FontLink\\SystemLink\" /v \"Consolas\" /t REG_MULTI_SZ /d \"msgothic.ttc,MS Gothic\" /f", nullptr);
        RunCommandCapture(L"reg.exe unload HKLM\\KADE_PESOFT", nullptr);
    }
}

void WinpeBuilder::EnsureCsmAndUefiBootFilesInMedia(
    const std::wstring& adkRoot,
    const std::wstring& workDir,
    WinpeArchKind archKind,
    std::function<void(const std::wstring&)> onLog)
{
    std::wstring archFolder = (archKind == WinpeArchKind::X86_32Bit_Win10PE) ? L"x86" : L"amd64";
    std::wstring oscdimgDir = adkRoot + L"\\Deployment Tools\\amd64\\Oscdimg";
    std::wstring peMediaSrc = adkRoot + L"\\Windows Preinstallation Environment\\" + archFolder + L"\\Media";
    std::wstring fwFilesDir = workDir + L"\\fwfiles";
    std::wstring bootBinsDir = workDir + L"\\bootbins";
    std::wstring mediaDir   = workDir + L"\\media";

    CreateDirectoryW(fwFilesDir.c_str(), nullptr);
    CreateDirectoryW(bootBinsDir.c_str(), nullptr);

    const wchar_t* secFiles[] = {
        L"etfsboot.com",
        L"efisys.bin",
        L"efisys_noprompt.bin",
        L"efisys_EX.bin",
        L"efisys_noprompt_EX.bin"
    };

    for (const wchar_t* f : secFiles) {
        std::wstring src = oscdimgDir + L"\\" + f;
        if (GetFileAttributesW(src.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW(src.c_str(), (fwFilesDir + L"\\" + f).c_str(), FALSE);
            CopyFileW(src.c_str(), (bootBinsDir + L"\\" + f).c_str(), FALSE);
        }
    }

    if (GetFileAttributesW((mediaDir + L"\\bootmgr").c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (GetFileAttributesW((peMediaSrc + L"\\bootmgr").c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW((peMediaSrc + L"\\bootmgr").c_str(), (mediaDir + L"\\bootmgr").c_str(), FALSE);
        } else {
            std::wstring amd64BootMgr = adkRoot + L"\\Windows Preinstallation Environment\\amd64\\Media\\bootmgr";
            CopyFileW(amd64BootMgr.c_str(), (mediaDir + L"\\bootmgr").c_str(), FALSE);
        }
    }

    if (onLog) {
        onLog(L"[HYBRID BOOT] CSM (Legacy BIOS: etfsboot.com / bootmgr) および UEFI ブートローダを配置しました。");
    }
}

WinpeOpResult WinpeBuilder::BuildBootableWinpeMedia(
    const WinpeBuildRequest& req,
    std::function<void(const std::wstring&)> onLog)
{
    if (DetectAdkState() != AdkInstallState::BothInstalled) {
        if (onLog) {
            onLog(L"[ERROR] Windows ADK および WinPE Add-on が見つかりません。先に導入を実行してください。");
        }
        return WinpeOpResult::Failed;
    }

    if (req.archKind == WinpeArchKind::X86_32Bit_Win10PE && !HasX86WinpeSupport()) {
        if (onLog) {
            onLog(L"[AUTO SETUP] x86 (32-bit) Win10 PE コンポーネントが未展開のため、自動展開を実行します...");
        }
        DownloadOrInstallAdk(AdkPackageChoice::Win10AdkAndPe_X86AndX64, L"", onLog);
        if (!HasX86WinpeSupport()) {
            if (onLog) {
                onLog(L"[ERROR] x86 (32-bit) Win10 PE イメージが見つかりません。「Win10 ADK + PE Add-on 導入」を実行してください。");
            }
            return WinpeOpResult::Failed;
        }
    }

    std::wstring adkRoot = GetAdkRootPath();
    std::wstring dandISetEnv = adkRoot + L"\\Deployment Tools\\DandISetEnv.bat";
    std::wstring oscdimgExe = adkRoot + L"\\Deployment Tools\\amd64\\Oscdimg\\oscdimg.exe";
    std::wstring bootsectExe = adkRoot + L"\\Deployment Tools\\amd64\\BCDBoot\\bootsect.exe";
    std::wstring archArg = (req.archKind == WinpeArchKind::X86_32Bit_Win10PE) ? L"x86" : L"amd64";

    std::wstring workDir = req.workingDirectory;
    if (workDir.empty()) {
        wchar_t tempPath[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tempPath);
        workDir = std::wstring(tempPath) + L"KanoAyu_WinPE_" + archArg;
    }

    if (onLog) {
        onLog(L"[WINPE BUILD] 作業ディレクトリを初期化しています (" + archArg + L"): " + workDir);
    }
    RunCommandCapture(L"dism.exe /Cleanup-Wim >nul 2>&1", nullptr);
    RunCommandCapture(L"rmdir /s /q \"" + workDir + L"\" 2>nul", nullptr);

    if (onLog) {
        onLog(L"[WINPE BUILD] Step 1/5: " + archArg + L" WinPE ベース環境とブートファイル群をステージング中...");
    }

    std::wstring peArchRoot = adkRoot + L"\\Windows Preinstallation Environment\\" + archArg;
    std::wstring srcMedia   = peArchRoot + L"\\Media";
    std::wstring srcWim     = peArchRoot + L"\\en-us\\winpe.wim";

    CreateDirectoryW(workDir.c_str(), nullptr);
    CreateDirectoryW((workDir + L"\\media").c_str(), nullptr);
    CreateDirectoryW((workDir + L"\\media\\sources").c_str(), nullptr);
    CreateDirectoryW((workDir + L"\\mount").c_str(), nullptr);
    CreateDirectoryW((workDir + L"\\bootbins").c_str(), nullptr);
    CreateDirectoryW((workDir + L"\\fwfiles").c_str(), nullptr);

    if (RunCommandCapture(L"xcopy /herky \"" + srcMedia + L"\" \"" + workDir + L"\\media\\\"", onLog) != WinpeOpResult::Success) {
        if (onLog) {
            onLog(L"[ERROR] WinPE Media フォルダのステージングに失敗しました。");
        }
        return WinpeOpResult::Failed;
    }

    if (!CopyFileW(srcWim.c_str(), (workDir + L"\\media\\sources\\boot.wim").c_str(), FALSE)) {
        if (onLog) {
            onLog(L"[ERROR] winpe.wim のコピーに失敗しました: " + srcWim);
        }
        return WinpeOpResult::Failed;
    }

    EnsureCsmAndUefiBootFilesInMedia(adkRoot, workDir, req.archKind, onLog);

    std::wstring bootWim = workDir + L"\\media\\sources\\boot.wim";
    std::wstring mountDir = workDir + L"\\mount";

    if (onLog) {
        onLog(L"[WINPE BUILD] Step 2/5: DISM で boot.wim (" + archArg + L") をマウントしています...");
    }
    std::wstring mountCmd = L"dism.exe /Mount-Image /ImageFile:\"" + bootWim + L"\" /Index:1 /MountDir:\"" + mountDir + L"\"";
    if (RunCommandCapture(mountCmd, onLog) != WinpeOpResult::Success) {
        if (onLog) {
            onLog(L"[ERROR] boot.wim のマウントに失敗しました。管理者権限で実行しているか確認してください。");
        }
        return WinpeOpResult::Failed;
    }

    if (onLog) {
        onLog(L"[WINPE BUILD] Step 3/5: 日本語ロケール・日本語フォントの組み込みとアプリ自動起動設定を実行中...");
    }
    std::wstring peAppDir = mountDir + L"\\Program Files\\KanoAyu Disk Eraser";
    CreateDirectoryW((mountDir + L"\\Program Files").c_str(), nullptr);
    CreateDirectoryW(peAppDir.c_str(), nullptr);

    wchar_t currentExe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, currentExe, MAX_PATH);
    std::wstring appDir(currentExe);
    size_t lastSlash = appDir.find_last_of(L"\\/");
    appDir = (lastSlash != std::wstring::npos) ? appDir.substr(0, lastSlash) : L".";

    std::wstring srcExeToCopy = currentExe;
    if (req.archKind == WinpeArchKind::X86_32Bit_Win10PE) {
        std::wstring x86Cand1 = appDir + L"\\KanoAyuDiskEraser_x86.exe";
        std::wstring x86Cand2 = appDir + L"\\x86\\KanoAyuDiskEraser.exe";
        if (GetFileAttributesW(x86Cand1.c_str()) != INVALID_FILE_ATTRIBUTES) {
            srcExeToCopy = x86Cand1;
            if (onLog) {
                onLog(L"[WINPE x86] 32-bit ネイティブ実行ファイル (KanoAyuDiskEraser_x86.exe) を組み込みます。");
            }
        } else if (GetFileAttributesW(x86Cand2.c_str()) != INVALID_FILE_ATTRIBUTES) {
            srcExeToCopy = x86Cand2;
        }
    }

    std::wstring destExe = peAppDir + L"\\KanoAyuDiskEraser.exe";
    CopyFileW(srcExeToCopy.c_str(), destExe.c_str(), FALSE);

    CopyRuntimeDllsToWinpeAppDir(peAppDir, req.archKind, onLog);
    InjectJapaneseLanguageAndFonts(adkRoot, mountDir, peAppDir, req.archKind, onLog);

    // 1) winpeshl.ini: Immediate direct launch of KanoAyuDiskEraser.exe
    std::wstring winpeshlPath = mountDir + L"\\Windows\\System32\\winpeshl.ini";
    std::string winpeshlContent =
        "[LaunchApps]\r\n"
        "%SYSTEMDRIVE%\\Windows\\System32\\wpeinit.exe\r\n"
        "\"X:\\Program Files\\KanoAyu Disk Eraser\\KanoAyuDiskEraser.exe\"\r\n";

    HANDLE hWinpeshl = CreateFileW(
        winpeshlPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (hWinpeshl != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hWinpeshl, winpeshlContent.data(), static_cast<DWORD>(winpeshlContent.size()), &written, nullptr);
        CloseHandle(hWinpeshl);
    }

    // 2) startnet.cmd: Fallback auto-launcher
    std::wstring startnetPath = mountDir + L"\\Windows\\System32\\startnet.cmd";
    std::string startnetScript =
        "@echo off\r\n"
        "wpeinit\r\n"
        "start \"\" \"X:\\Program Files\\KanoAyu Disk Eraser\\KanoAyuDiskEraser.exe\"\r\n";

    HANDLE hStartnet = CreateFileW(
        startnetPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (hStartnet != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hStartnet, startnetScript.data(), static_cast<DWORD>(startnetScript.size()), &written, nullptr);
        CloseHandle(hStartnet);
    }

    if (onLog) {
        onLog(L"[WINPE BUILD] Step 4/5: DISM で変更をコミットしイメージをアンマウント中...");
    }
    std::wstring unmountCmd = L"dism.exe /Unmount-Image /MountDir:\"" + mountDir + L"\" /Commit";
    if (RunCommandCapture(unmountCmd, onLog) != WinpeOpResult::Success) {
        RunCommandCapture(L"dism.exe /Unmount-Image /MountDir:\"" + mountDir + L"\" /Discard", nullptr);
        if (onLog) {
            onLog(L"[ERROR] DISM アンマウント・コミットに失敗しました。");
        }
        return WinpeOpResult::Failed;
    }

    // Step 5: Generate Hybrid Bootable USB or ISO
    if (req.targetKind == WinpeTargetKind::BootableUsbDrive) {
        std::wstring driveLetter = req.usbDriveLetter.substr(0, 2);
        if (onLog) {
            onLog(L"[WINPE BUILD] Step 5/5: UEFI + CSM (Legacy BIOS) 両対応ブータブルUSB (" + driveLetter + L") を作成中...");
        }

        std::wstring usbCmd = L"call \"" + dandISetEnv + L"\" && MakeWinPEMedia.cmd /UFD /F \"" + workDir + L"\" " + driveLetter;
        if (RunCommandCapture(usbCmd, onLog) != WinpeOpResult::Success) {
            if (onLog) {
                onLog(L"[ERROR] MakeWinPEMedia (/UFD) の実行に失敗しました。");
            }
            return WinpeOpResult::Failed;
        }

        if (req.bootStyle == WinpeBootStyle::HybridUefiAndCsmBios &&
            GetFileAttributesW(bootsectExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (onLog) {
                onLog(L"[CSM/BIOS BOOT] bootsect.exe /nt60 /mbr で CSM (Legacy BIOS) ブートレコードをUSBへ書き込んでいます...");
            }
            RunCommandCapture(L"\"" + bootsectExe + L"\" /nt60 " + driveLetter + L" /force /mbr", onLog);
        }

        if (onLog) {
            onLog(L"[SUCCESS] 日本語対応 KanoAyu Disk Eraser 自動起動WinPE USBメモリ (" + archArg + L") の作成が完了しました！");
        }
        return WinpeOpResult::Success;
    }

    if (req.targetKind == WinpeTargetKind::IsoImageFile) {
        if (onLog) {
            onLog(L"[WINPE BUILD] Step 5/5: 日本語対応・UEFI + CSM (Legacy BIOS) ハイブリッドISO (" + req.outputIsoPath + L") を作成中...");
        }

        std::wstring etfsBoot = workDir + L"\\fwfiles\\etfsboot.com";
        std::wstring efiSysNoPrompt = workDir + L"\\fwfiles\\efisys_noprompt.bin";
        std::wstring efiSysStd = workDir + L"\\fwfiles\\efisys.bin";
        std::wstring efiBootFile = (GetFileAttributesW(efiSysNoPrompt.c_str()) != INVALID_FILE_ATTRIBUTES)
            ? efiSysNoPrompt
            : efiSysStd;

        if (req.bootStyle == WinpeBootStyle::HybridUefiAndCsmBios &&
            GetFileAttributesW(oscdimgExe.c_str()) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(etfsBoot.c_str()) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(efiBootFile.c_str()) != INVALID_FILE_ATTRIBUTES) {
            std::wstring oscdCmd = L"\"" + oscdimgExe + L"\" -m -o -u2 -udfver102 -bootdata:2#p0,e,b\"" +
                etfsBoot + L"\"#pEF,e,b\"" + efiBootFile + L"\" \"" + workDir + L"\\media\" \"" + req.outputIsoPath + L"\"";
            if (RunCommandCapture(oscdCmd, onLog) == WinpeOpResult::Success) {
                if (onLog) {
                    onLog(L"[SUCCESS] 日本語ロケール組込済・UEFI + CSM (Legacy BIOS) 両対応 WinPE ISO (" + archArg + L") の作成が完了しました！");
                }
                return WinpeOpResult::Success;
            }
        }

        std::wstring isoCmd = L"call \"" + dandISetEnv + L"\" && MakeWinPEMedia.cmd /ISO \"" + workDir + L"\" \"" + req.outputIsoPath + L"\"";
        if (RunCommandCapture(isoCmd, onLog) != WinpeOpResult::Success) {
            if (onLog) {
                onLog(L"[ERROR] ISOイメージの作成に失敗しました。");
            }
            return WinpeOpResult::Failed;
        }

        if (onLog) {
            onLog(L"[SUCCESS] 日本語対応 KanoAyu Disk Eraser 自動起動WinPE ISO (" + archArg + L") の作成が完了しました！");
        }
        return WinpeOpResult::Success;
    }

    if (onLog) {
        onLog(L"[SUCCESS] 日本語対応 WinPEメディアフォルダ (" + archArg + L") の作成が完了しました: " + workDir + L"\\media");
    }
    ShellExecuteW(nullptr, L"open", (workDir + L"\\media").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return WinpeOpResult::Success;
}
