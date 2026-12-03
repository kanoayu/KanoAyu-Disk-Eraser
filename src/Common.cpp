#include "Common.h"
#include <cwchar>

namespace {
    int CALLBACK CheckFontFamProc(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lParam)
    {
        int* found = reinterpret_cast<int*>(lParam);
        if (found) {
            *found = 1;
        }
        return 0;
    }

    bool IsFontFamilyAvailable(const wchar_t* faceName)
    {
        HDC hdc = GetDC(nullptr);
        if (!hdc) {
            return false;
        }

        LOGFONTW lf = {};
        lf.lfCharSet = SHIFTJIS_CHARSET;
        wcscpy_s(lf.lfFaceName, faceName);

        int found = 0;
        EnumFontFamiliesExW(hdc, &lf, CheckFontFamProc, reinterpret_cast<LPARAM>(&found), 0);
        ReleaseDC(nullptr, hdc);
        return (found != 0);
    }
}

void EnsureJapaneseFontsLoaded()
{
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring appDir(exePath);
    size_t pos = appDir.find_last_of(L"\\/");
    appDir = (pos != std::wstring::npos) ? appDir.substr(0, pos) : L".";

    const std::wstring fontCandidates[] = {
        appDir + L"\\Fonts\\msgothic.ttc",
        appDir + L"\\Fonts\\YuGothM.ttc",
        appDir + L"\\Fonts\\YuGothB.ttc",
        appDir + L"\\Fonts\\meiryo.ttc",
        appDir + L"\\msgothic.ttc",
        appDir + L"\\YuGothM.ttc",
        L"X:\\Windows\\Fonts\\msgothic.ttc",
        L"X:\\Windows\\Fonts\\YuGothM.ttc",
        L"X:\\Windows\\Fonts\\meiryo.ttc",
        L"C:\\Windows\\Fonts\\msgothic.ttc",
        L"C:\\Windows\\Fonts\\YuGothM.ttc"
    };

    for (const auto& fpath : fontCandidates) {
        if (GetFileAttributesW(fpath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            AddFontResourceW(fpath.c_str());
        }
    }
}

const wchar_t* SelectBestJapaneseUiFontName()
{
    EnsureJapaneseFontsLoaded();

    if (IsFontFamilyAvailable(L"Yu Gothic UI")) {
        return L"Yu Gothic UI";
    }
    if (IsFontFamilyAvailable(L"Meiryo UI")) {
        return L"Meiryo UI";
    }
    if (IsFontFamilyAvailable(L"MS UI Gothic")) {
        return L"MS UI Gothic";
    }
    if (IsFontFamilyAvailable(L"MS Gothic")) {
        return L"MS Gothic";
    }

    return L"MS UI Gothic";
}

std::wstring FormatBytes(ULONGLONG bytes)
{
    if (bytes == 0) {
        return L"0 B";
    }

    const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1000.0) {
        const double tb = gb / 1024.0;
        wchar_t buf[64] = {};
        swprintf_s(buf, L"%.2f TB", tb);
        return buf;
    }

    if (gb >= 1.0) {
        wchar_t buf[64] = {};
        swprintf_s(buf, L"%.2f GB", gb);
        return buf;
    }

    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    wchar_t buf[64] = {};
    swprintf_s(buf, L"%.1f MB", mb);
    return buf;
}

std::wstring GetMediaKindText(MediaKind kind)
{
    switch (kind) {
    case MediaKind::HDD:
        return L"HDD (磁気ディスク)";
    case MediaKind::SSD:
        return L"SSD (SATA/SAS)";
    case MediaKind::NVMeSSD:
        return L"NVMe SSD";
    case MediaKind::RemovableFlash:
        return L"リムーバブル (USB/フラッシュ)";
    default:
        return L"標準ストレージ";
    }
}

std::wstring GetBusKindText(BusKind kind)
{
    switch (kind) {
    case BusKind::USB:
        return L"USB";
    case BusKind::SATA:
        return L"SATA";
    case BusKind::NVMe:
        return L"NVMe";
    case BusKind::SCSI:
        return L"SCSI/SAS";
    case BusKind::SD:
        return L"SD Card";
    case BusKind::MMC:
        return L"MMC";
    case BusKind::RAID:
        return L"RAID";
    case BusKind::Virtual:
        return L"Virtual";
    default:
        return L"Unknown";
    }
}

std::wstring GetSafetyStateText(SafetyState state)
{
    switch (state) {
    case SafetyState::SafeToErase:
        return L"[消去可能] 安全チェックOK";
    case SafetyState::LockedSystemBootDisk:
        return L"[絶対保護] OS起動システムディスク (消去不可)";
    case SafetyState::LockedWinpeBootDisk:
        return L"[絶対保護] WinPE起動メディア (消去不可)";
    case SafetyState::LockedInternalDiskInWindows:
        return L"[保護ロック] 内蔵ディスク (WinPE起動から消去推奨)";
    case SafetyState::UnlockedInternalSecondary:
        return L"[消去可能(注意)] 非ブート内蔵セカンダリディスク";
    default:
        return L"[保護ロック] 不明な状態";
    }
}

std::wstring GetEraseStandardName(EraseStandard stdType)
{
    switch (stdType) {
    case EraseStandard::NistSp800_88_Rev1_Purge:
        return L"NIST SP 800-88 Rev.1 Purge (NVMe/SSD最推奨・TRIM解放+暗号乱数+Zero)";
    case EraseStandard::NistSp800_88_Rev1_Clear:
        return L"NIST SP 800-88 Rev.1 Clear (国際標準・TRIM+1Passゼロ上書き+Verify)";
    case EraseStandard::ZeroFill1Pass:
        return L"Zero Fill (1 Pass - 高速ゼロ上書き)";
    case EraseStandard::RandomFill1Pass:
        return L"Cryptographic Random (1 Pass - 暗号論的乱数)";
    case EraseStandard::DoD5220_22M_3Pass:
        return L"DoD 5220.22-M (3 Passes - 米国国防総省標準)";
    case EraseStandard::HmgIs5_Enhanced_3Pass:
        return L"UK HMG IS5 Enhanced (3 Passes - 英国政府機密規格)";
    case EraseStandard::DoD5220_22M_ECE_7Pass:
        return L"DoD 5220.22-M ECE (7 Passes - 米国国防総省拡張規格)";
    case EraseStandard::Gutmann_35Pass:
        return L"Peter Gutmann Method (35 Passes - 最高機密HDD完全消去)";
    default:
        return L"Unknown Standard";
    }
}

std::wstring GetEraseStandardDesc(EraseStandard stdType)
{
    switch (stdType) {
    case EraseStandard::NistSp800_88_Rev1_Purge:
        return L"【NVMe/SATA SSD最推奨】NIST SP 800-88 Rev.1 Purge準拠。全LBA TRIM/Deallocateブロック解放＋CSPRNG暗号乱数＋ゼロパージ＋構造完全破棄を行います。";
    case EraseStandard::NistSp800_88_Rev1_Clear:
        return L"NIST SP 800-88 Rev.1 Clear準拠。全ユーザアドレス領域へ0x00を上書きし、リードバック検証によって論理的データ復旧を完全に阻止します。";
    case EraseStandard::ZeroFill1Pass:
        return L"全セクタを 0x00 で1回上書きし、MBR/GPTパーティション情報を完全消去します。";
    case EraseStandard::RandomFill1Pass:
        return L"Windows CNG 暗号論的乱数生成器(BCrypt)を用いて全セクタをランダムデータで1回上書きします。";
    case EraseStandard::DoD5220_22M_3Pass:
        return L"Pass1: 0x00、Pass2: 0xFF、Pass3: 暗号論的乱数の3段階上書きとベリファイ検証を行う米国国防総省方式です。";
    case EraseStandard::HmgIs5_Enhanced_3Pass:
        return L"英国政府通信本部(CESG)規格。0x00上書き、0xFF上書き、暗号論的乱数上書きの3パスを実行します。";
    case EraseStandard::DoD5220_22M_ECE_7Pass:
        return L"米国国防総省の7パス拡張版。固定値・補数・暗号乱数を7回反復書き込みし、磁気残留を徹底排除します。";
    case EraseStandard::Gutmann_35Pass:
        return L"Peter Gutmann博士提唱の35パス方式。多様なビットパターンと乱数を35回書き込みます(HDD専用・長時間)。";
    default:
        return L"";
    }
}

int GetEraseStandardPassCount(EraseStandard stdType)
{
    switch (stdType) {
    case EraseStandard::NistSp800_88_Rev1_Purge:
        return 2;
    case EraseStandard::NistSp800_88_Rev1_Clear:
        return 1;
    case EraseStandard::ZeroFill1Pass:
        return 1;
    case EraseStandard::RandomFill1Pass:
        return 1;
    case EraseStandard::DoD5220_22M_3Pass:
        return 3;
    case EraseStandard::HmgIs5_Enhanced_3Pass:
        return 3;
    case EraseStandard::DoD5220_22M_ECE_7Pass:
        return 7;
    case EraseStandard::Gutmann_35Pass:
        return 35;
    default:
        return 1;
    }
}
