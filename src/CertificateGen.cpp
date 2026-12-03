#include "CertificateGen.h"
#include "StampManager.h"
#include <sstream>
#include <iomanip>

std::wstring CertificateGen::GenerateCertificateId()
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);

    BYTE randBytes[4] = {};
    BCryptGenRandom(nullptr, randBytes, sizeof(randBytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG);

    wchar_t buf[128] = {};
    swprintf_s(
        buf,
        L"KADE-%04d%02d%02d-%02d%02d%02d-%02X%02X%02X%02X",
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond,
        randBytes[0], randBytes[1], randBytes[2], randBytes[3]
    );
    return buf;
}

std::wstring CertificateGen::GetCurrentIsoTimestamp()
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);

    wchar_t buf[64] = {};
    swprintf_s(
        buf,
        L"%04d-%02d-%02d %02d:%02d:%02d",
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond
    );
    return buf;
}

std::string CertificateGen::WideToUtf8(const std::wstring& wstr)
{
    if (wstr.empty()) {
        return "";
    }

    int len = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return "";
    }

    std::string utf8(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &utf8[0], len, nullptr, nullptr);
    return utf8;
}

std::wstring CertificateGen::ComputeSha256Hex(const std::string& data)
{
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    if (status < 0 || !hAlg) {
        return L"SHA256-UNAVAILABLE";
    }

    BCRYPT_HASH_HANDLE hHash = nullptr;
    status = BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0);
    if (status < 0 || !hHash) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return L"SHA256-ERROR";
    }

    BCryptHashData(
        hHash,
        reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
        static_cast<ULONG>(data.size()),
        0
    );

    BYTE hashVal[32] = {};
    BCryptFinishHash(hHash, hashVal, sizeof(hashVal), 0);

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    std::wstringstream wss;
    wss << std::uppercase << std::hex << std::setfill(L'0');
    for (int i = 0; i < 32; ++i) {
        wss << std::setw(2) << static_cast<int>(hashVal[i]);
    }
    return wss.str();
}

std::wstring CertificateGen::ComputeReportSha256(const EraseResultReport& report)
{
    std::wstringstream canonical;
    canonical << report.certificateId << L"|"
              << report.startTimeIso << L"|"
              << report.endTimeIso << L"|"
              << report.config.targetDisk.modelName << L"|"
              << report.config.targetDisk.serialNumber << L"|"
              << report.config.targetDisk.totalBytes << L"|"
              << GetEraseStandardName(report.config.standard) << L"|"
              << report.totalPassesCompleted << L"/" << report.totalPassesPlanned << L"|"
              << report.verifyResultText << L"|"
              << static_cast<int>(report.finalStatus);

    return ComputeSha256Hex(WideToUtf8(canonical.str()));
}

bool CertificateGen::WriteUtf8File(const std::wstring& path, const std::wstring& content)
{
    HANDLE hFile = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    std::string utf8 = WideToUtf8(content);
    DWORD written = 0;
    BOOL ok = WriteFile(hFile, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    CloseHandle(hFile);
    return (ok && written == static_cast<DWORD>(utf8.size()));
}

std::wstring CertificateGen::BuildHtmlCertificate(const EraseResultReport& report)
{
    std::wstring statusLabel = L"COMPLETED & VERIFIED (完全消去済)";
    std::wstring statusColor = L"#10b981";
    if (report.finalStatus == EraseStatus::CompletedCancelled) {
        statusLabel = L"CANCELLED (中断)";
        statusColor = L"#f59e0b";
    } else if (report.finalStatus != EraseStatus::CompletedSuccess) {
        statusLabel = L"FAILED (エラー終了)";
        statusColor = L"#ef4444";
    }

    std::wstring modeTag = (report.config.execMode == ExecutionMode::SimulationDryRun)
        ? L"Simulation / Dry-Run Verification Mode (安全テストモード)"
        : L"Hardware Physical Sector Sanitization (実機物理セクタ完全消去)";

    std::wstring envTag = (report.runtimeEnv == RuntimeEnv::WinPE)
        ? L"Windows Preinstallation Environment (WinPE Standalone)"
        : L"Microsoft Windows Workstation OS";

    wchar_t elapsedBuf[64] = {};
    swprintf_s(elapsedBuf, L"%.2f 秒", report.elapsedSeconds);

    const auto& hw = report.stampData.hwProfile;

    std::wstringstream html;
    html << L"<!DOCTYPE html>\n<html lang=\"ja\">\n<head>\n<meta charset=\"UTF-8\">\n"
         << L"<title>Certificate of Data Erasure - " << report.certificateId << L"</title>\n"
         << L"<style>\n"
         << L"body { font-family: 'Segoe UI', 'Yu Gothic UI', Meiryo, sans-serif; background: #f1f5f9; color: #0f172a; margin: 0; padding: 32px; }\n"
         << L".cert-container { max-width: 960px; margin: 0 auto; background: #ffffff; border: 2px solid #0f172a; border-radius: 8px; box-shadow: 0 10px 25px rgba(0,0,0,0.08); overflow: hidden; position: relative; }\n"
         << L".header { background: #0f172a; border-bottom: 4px solid #0ea5e9; color: #ffffff; padding: 26px 36px; display: flex; justify-content: space-between; align-items: center; }\n"
         << L".header h1 { margin: 0; font-size: 23px; letter-spacing: 1px; }\n"
         << L".header p { margin: 6px 0 0; font-size: 13px; color: #bae6fd; }\n"
         << L".badge { background: " << statusColor << L"; color: #0f172a; padding: 10px 18px; border-radius: 4px; font-weight: 800; font-size: 14px; }\n"
         << L".content { padding: 28px 36px; position: relative; }\n"
         << L".section-title { font-size: 15px; font-weight: 700; color: #0f172a; border-left: 5px solid #0ea5e9; padding-left: 10px; margin: 22px 0 10px; }\n"
         << L"table { width: 100%; border-collapse: collapse; margin-bottom: 14px; font-size: 13.5px; }\n"
         << L"th, td { padding: 8px 12px; border: 1px solid #cbd5e1; text-align: left; }\n"
         << L"th { width: 28%; background: #f8fafc; color: #334155; font-weight: 600; }\n"
         << L".hash-box { background: #0f172a; color: #38bdf8; font-family: Consolas, monospace; padding: 14px; border-radius: 6px; font-size: 13px; word-break: break-all; }\n"
         << L".sign-row { display: flex; justify-content: space-between; margin-top: 32px; gap: 24px; }\n"
         << L".sign-box { flex: 1; border-top: 1px solid #64748b; padding-top: 8px; font-size: 12px; color: #475569; }\n"
         << L"@media print { body { background: #fff; padding: 0; } .cert-container { box-shadow: none; border: 2px solid #000; } }\n"
         << L"</style>\n</head>\n<body>\n"
         << L"<div class=\"cert-container\">\n"
         << L"  <div class=\"header\">\n"
         << L"    <div>\n"
         << L"      <h1>KANOAYU DISK ERASER - データ完全消去＆実機ハードウェア証明書</h1>\n"
         << L"      <p>Machine Sanitization &amp; Hardware Verification Report | Issued by KanoAyu Disk Eraser Suite v" << APP_VERSION << L"</p>\n"
         << L"    </div>\n"
         << L"    <div class=\"badge\">" << statusLabel << L"</div>\n"
         << L"  </div>\n"
         << L"  <div class=\"content\">\n"
         << L"    <div class=\"section-title\">1. Report details (消去証明・レポート詳細)</div>\n"
         << L"    <table>\n"
         << L"      <tr><th>Report UUID / 証明書ID</th><td><strong>" << report.certificateId << L"</strong></td></tr>\n"
         << L"      <tr><th>Report date (発行日時)</th><td>" << report.startTimeIso << L" ～ " << report.endTimeIso << L" (所要時間: " << elapsedBuf << L")</td></tr>\n"
         << L"      <tr><th>Software version</th><td>" << APP_NAME << L" Suite v" << APP_VERSION << L" (" << envTag << L")</td></tr>\n"
         << L"      <tr><th>Erasure standard (消去規格)</th><td><strong>" << GetEraseStandardName(report.config.standard) << L" (" << report.totalPassesCompleted << L"/" << report.totalPassesPlanned << L" Passes)</strong></td></tr>\n"
         << L"      <tr><th>Verification (ベリファイ検証)</th><td><strong>" << report.verifyResultText << L"</strong></td></tr>\n"
         << L"      <tr><th>Disk stamp state (実機スタンプ状態)</th><td><strong>" << report.stampStatusText << L"</strong> (" << modeTag << L")</td></tr>\n"
         << L"      <tr><th>Operator / Organization</th><td>" << report.config.operatorName << L" / " << report.config.organizationName << L"</td></tr>\n"
         << L"      <tr><th>Notes (備考)</th><td>" << (report.config.notes.empty() ? L"-" : report.config.notes) << L"</td></tr>\n"
         << L"    </table>\n"
         << L"    <div class=\"section-title\">2. Hardware details (対象実機ハードウェア詳細仕様)</div>\n"
         << L"    <table>\n"
         << L"      <tr><th>Manufacturer (メーカー)</th><td>" << hw.manufacturer << L"</td></tr>\n"
         << L"      <tr><th>Chassis type (筐体タイプ)</th><td>" << hw.chassisType << L"</td></tr>\n"
         << L"      <tr><th>Model (システムモデル)</th><td><strong>" << hw.systemModel << L"</strong></td></tr>\n"
         << L"      <tr><th>Serial (システムS/N)</th><td>" << hw.systemSerial << L"</td></tr>\n"
         << L"      <tr><th>UUID (システムUUID)</th><td>" << hw.systemUuid << L"</td></tr>\n"
         << L"      <tr><th>Asset tag (資産タグ)</th><td>" << hw.assetTag << L"</td></tr>\n"
         << L"      <tr><th>Processor (CPU)</th><td>" << hw.processorInfo << L"</td></tr>\n"
         << L"      <tr><th>Total memory (搭載RAM)</th><td>" << hw.memoryInfo << L"</td></tr>\n"
         << L"      <tr><th>Disk (消去対象ディスク)</th><td><strong>" << hw.diskSummary << L"</strong></td></tr>\n"
         << L"      <tr><th>Disk geometry (セクタ構成)</th><td>" << hw.diskGeometry << L"</td></tr>\n"
         << L"      <tr><th>Graphics card (GPU)</th><td>" << hw.graphicsCards << L"</td></tr>\n"
         << L"      <tr><th>Sound cards (オーディオ)</th><td>" << hw.soundCards << L"</td></tr>\n"
         << L"      <tr><th>Network adapters (NIC/MAC)</th><td>" << hw.networkAdapters << L"</td></tr>\n"
         << L"      <tr><th>Motherboard (マザーボード)</th><td>" << hw.motherboard << L"</td></tr>\n"
         << L"      <tr><th>BIOS information</th><td>" << hw.biosInfo << L"</td></tr>\n"
         << L"      <tr><th>Storage controller</th><td>" << hw.storageController << L"</td></tr>\n"
         << L"    </table>\n"
         << L"    <div class=\"section-title\">3. Cryptographic SHA-256 Fingerprint (改ざん防止デジタル署名)</div>\n"
         << L"    <div class=\"hash-box\">SHA-256: " << report.sha256Fingerprint << L"</div>\n"
         << L"    <div class=\"sign-row\">\n"
         << L"      <div class=\"sign-box\">作業実施者署名 (Operator Signature): ________________________</div>\n"
         << L"      <div class=\"sign-box\">管理者・監査責任者承認 (Supervisor Approval): ________________________</div>\n"
         << L"      <div class=\"sign-box\">確認日 (Date): ____年____月____日</div>\n"
         << L"    </div>\n"
         << L"  </div>\n"
         << L"</div>\n</body>\n</html>\n";

    return html.str();
}

std::wstring CertificateGen::BuildTextLog(const EraseResultReport& report)
{
    const auto& hw = report.stampData.hwProfile;
    std::wstringstream log;
    log << L"========================================================================\r\n"
        << L"  KANOAYU DISK ERASER - SANITIZATION & HARDWARE VERIFICATION REPORT\r\n"
        << L"========================================================================\r\n"
        << L"[Report details]\r\n"
        << L"  Report UUID / ID   : " << report.certificateId << L"\r\n"
        << L"  Start Timestamp    : " << report.startTimeIso << L"\r\n"
        << L"  End Timestamp      : " << report.endTimeIso << L"\r\n"
        << L"  Software Version   : " << APP_NAME << L" Suite v" << APP_VERSION << L"\r\n"
        << L"  Operator / Org     : " << report.config.operatorName << L" / " << report.config.organizationName << L"\r\n"
        << L"  Execution Mode     : " << ((report.config.execMode == ExecutionMode::SimulationDryRun) ? L"Simulation (Dry-Run)" : L"Physical Hardware Erase") << L"\r\n"
        << L"  Sanitization Method: " << GetEraseStandardName(report.config.standard) << L"\r\n"
        << L"  Passes Completed   : " << report.totalPassesCompleted << L" / " << report.totalPassesPlanned << L"\r\n"
        << L"  Verification Result: " << report.verifyResultText << L"\r\n"
        << L"  Disk Stamp Status  : " << report.stampStatusText << L"\r\n"
        << L"  SHA-256 Digest     : " << report.sha256Fingerprint << L"\r\n"
        << L"------------------------------------------------------------------------\r\n"
        << L"[Hardware details]\r\n"
        << L"  Manufacturer       : " << hw.manufacturer << L"\r\n"
        << L"  Chassis type       : " << hw.chassisType << L"\r\n"
        << L"  Model              : " << hw.systemModel << L"\r\n"
        << L"  Serial             : " << hw.systemSerial << L"\r\n"
        << L"  UUID               : " << hw.systemUuid << L"\r\n"
        << L"  Asset tag          : " << hw.assetTag << L"\r\n"
        << L"  Processor          : " << hw.processorInfo << L"\r\n"
        << L"  Total memory       : " << hw.memoryInfo << L"\r\n"
        << L"  Disk               : " << hw.diskSummary << L"\r\n"
        << L"  Disk geometry      : " << hw.diskGeometry << L"\r\n"
        << L"  Graphics card      : " << hw.graphicsCards << L"\r\n"
        << L"  Sound cards        : " << hw.soundCards << L"\r\n"
        << L"  Network adapters   : " << hw.networkAdapters << L"\r\n"
        << L"  Motherboard        : " << hw.motherboard << L"\r\n"
        << L"  BIOS information   : " << hw.biosInfo << L"\r\n"
        << L"  Storage controller : " << hw.storageController << L"\r\n"
        << L"========================================================================\r\n";

    return log.str();
}

std::wstring CertificateGen::BuildJsonReport(const EraseResultReport& report)
{
    const auto& hw = report.stampData.hwProfile;
    std::wstringstream js;
    js << L"{\n"
       << L"  \"certificateId\": \"" << report.certificateId << L"\",\n"
       << L"  \"application\": \"" << APP_NAME << L" v" << APP_VERSION << L"\",\n"
       << L"  \"startTime\": \"" << report.startTimeIso << L"\",\n"
       << L"  \"endTime\": \"" << report.endTimeIso << L"\",\n"
       << L"  \"elapsedSeconds\": " << report.elapsedSeconds << L",\n"
       << L"  \"executionMode\": \"" << ((report.config.execMode == ExecutionMode::SimulationDryRun) ? L"SimulationDryRun" : L"RealHardwareWrite") << L"\",\n"
       << L"  \"operatorName\": \"" << report.config.operatorName << L"\",\n"
       << L"  \"organizationName\": \"" << report.config.organizationName << L"\",\n"
       << L"  \"hardwareDetails\": {\n"
       << L"    \"manufacturer\": \"" << hw.manufacturer << L"\",\n"
       << L"    \"chassisType\": \"" << hw.chassisType << L"\",\n"
       << L"    \"model\": \"" << hw.systemModel << L"\",\n"
       << L"    \"serial\": \"" << hw.systemSerial << L"\",\n"
       << L"    \"uuid\": \"" << hw.systemUuid << L"\",\n"
       << L"    \"assetTag\": \"" << hw.assetTag << L"\",\n"
       << L"    \"processor\": \"" << hw.processorInfo << L"\",\n"
       << L"    \"totalMemory\": \"" << hw.memoryInfo << L"\",\n"
       << L"    \"disk\": \"" << hw.diskSummary << L"\",\n"
       << L"    \"diskGeometry\": \"" << hw.diskGeometry << L"\",\n"
       << L"    \"graphicsCard\": \"" << hw.graphicsCards << L"\",\n"
       << L"    \"soundCards\": \"" << hw.soundCards << L"\",\n"
       << L"    \"networkAdapters\": \"" << hw.networkAdapters << L"\",\n"
       << L"    \"motherboard\": \"" << hw.motherboard << L"\",\n"
       << L"    \"biosInformation\": \"" << hw.biosInfo << L"\",\n"
       << L"    \"storageController\": \"" << hw.storageController << L"\"\n"
       << L"  },\n"
       << L"  \"sanitization\": {\n"
       << L"    \"standard\": \"" << GetEraseStandardName(report.config.standard) << L"\",\n"
       << L"    \"passesCompleted\": " << report.totalPassesCompleted << L",\n"
       << L"    \"passesPlanned\": " << report.totalPassesPlanned << L",\n"
       << L"    \"verificationResult\": \"" << report.verifyResultText << L"\",\n"
       << L"    \"diskStampStatus\": \"" << report.stampStatusText << L"\"\n"
       << L"  },\n"
       << L"  \"sha256Fingerprint\": \"" << report.sha256Fingerprint << L"\"\n"
       << L"}\n";

    return js.str();
}

bool CertificateGen::SaveAllReports(EraseResultReport& report)
{
    if (report.certificateId.empty()) {
        report.certificateId = GenerateCertificateId();
    }

    report.sha256Fingerprint = ComputeReportSha256(report);
    report.stampData = StampManager::BuildStampFromReport(report);

    if (report.config.logPolicy == LogOutputPolicy::DisableFileLogs) {
        report.savedHtmlPath.clear();
        report.savedLogPath.clear();
        report.savedJsonPath.clear();
        return true;
    }

    std::wstring outDir = report.config.outputDirectory;
    if (outDir.empty()) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring pathStr(exePath);
        size_t pos = pathStr.find_last_of(L"\\/");
        outDir = (pos != std::wstring::npos) ? pathStr.substr(0, pos) + L"\\Certificates" : L"Certificates";
    }

    SHCreateDirectoryExW(nullptr, outDir.c_str(), nullptr);
    CreateDirectoryW(outDir.c_str(), nullptr);

    std::wstring htmlPath = outDir + L"\\" + report.certificateId + L"_Certificate.html";
    std::wstring logPath  = outDir + L"\\" + report.certificateId + L"_AuditLog.txt";
    std::wstring jsonPath = outDir + L"\\" + report.certificateId + L"_Report.json";

    bool okHtml = WriteUtf8File(htmlPath, BuildHtmlCertificate(report));
    bool okLog  = WriteUtf8File(logPath, BuildTextLog(report));
    bool okJson = WriteUtf8File(jsonPath, BuildJsonReport(report));

    if (okHtml && okLog && okJson) {
        report.savedHtmlPath = htmlPath;
        report.savedLogPath  = logPath;
        report.savedJsonPath = jsonPath;
        return true;
    }

    report.savedHtmlPath.clear();
    report.savedLogPath.clear();
    report.savedJsonPath.clear();
    return false;
}
