#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <winioctl.h>
#include <ntddscsi.h>
#include <setupapi.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <mutex>
#include <functional>

// ============================================================================
// Application Constants
// ============================================================================
constexpr const wchar_t* APP_NAME = L"KanoAyu Disk Eraser";
constexpr const wchar_t* APP_VERSION = L"1.3.0";
constexpr const wchar_t* APP_VENDOR = L"KanoAyu Tools";
constexpr const wchar_t* REG_SUBKEY = L"Software\\KanoAyu\\DiskEraser";

// ============================================================================
// Enums (Replacing boolean flags per coding guidelines)
// ============================================================================
enum class RuntimeEnv {
    NormalWindows,
    WinPE
};

enum class MediaKind {
    Unknown,
    HDD,
    SSD,
    NVMeSSD,
    RemovableFlash
};

enum class BusKind {
    Unknown,
    USB,
    SATA,
    NVMe,
    SCSI,
    SD,
    MMC,
    RAID,
    Virtual
};

enum class SafetyState {
    SafeToErase,
    LockedSystemBootDisk,
    LockedWinpeBootDisk,
    LockedInternalDiskInWindows,
    UnlockedInternalSecondary
};

enum class EraseStandard {
    NistSp800_88_Rev1_Purge = 0,
    NistSp800_88_Rev1_Clear = 1,
    ZeroFill1Pass = 2,
    RandomFill1Pass = 3,
    DoD5220_22M_3Pass = 4,
    HmgIs5_Enhanced_3Pass = 5,
    DoD5220_22M_ECE_7Pass = 6,
    Gutmann_35Pass = 7
};

enum class VerifyPolicy {
    NoVerify,
    QuickSampleVerify,
    FullSurfaceVerify
};

enum class ExecutionMode {
    SimulationDryRun,
    RealHardwareWrite
};

enum class DiskStampPolicy {
    WriteErasureStamp = 0,
    SkipErasureStamp = 1
};

enum class LogOutputPolicy {
    EnableFileLogs = 0,
    DisableFileLogs = 1
};

enum class InternalDiskLockOverride {
    StrictLockInternal,
    AllowNonBootInternal
};

enum class EraseStatus {
    Idle,
    Running,
    Verifying,
    CompletedSuccess,
    CompletedCancelled,
    CompletedError
};

enum class WinpeTargetKind {
    BootableUsbDrive,
    IsoImageFile,
    MediaFolderOnly
};

enum class WinpeArchKind {
    Amd64_64Bit = 0,
    X86_32Bit_Win10PE = 1
};

enum class WinpeBootStyle {
    HybridUefiAndCsmBios,
    UefiStandardOnly
};

enum class AdkPackageChoice {
    Win10AdkAndPe_X86AndX64 = 0,
    Win11AdkAndPe_Latest = 1,
    DownloadInstallersToFolder = 2
};

enum class AdkInstallState {
    BothInstalled,
    AdkOnlyInstalled,
    NotInstalled
};

enum class StampPresence {
    ValidStampFound,
    NoStampPresent
};

// ============================================================================
// Data Structures
// ============================================================================
struct DiskInfo {
    int diskIndex = -1;
    std::wstring devicePath;
    std::wstring modelName;
    std::wstring serialNumber;
    std::wstring firmwareRev;
    std::wstring mountedVolumes;
    ULONGLONG totalBytes = 0;
    DWORD bytesPerSector = 512;
    MediaKind mediaKind = MediaKind::Unknown;
    BusKind busKind = MediaKind::Unknown == MediaKind::Unknown ? BusKind::Unknown : BusKind::Unknown;
    SafetyState safetyState = SafetyState::LockedSystemBootDisk;
    std::wstring safetyReason;
};

struct HardwareProfile {
    std::wstring manufacturer;      // e.g. "VMware, Inc." / "Dell Inc." / "LENOVO"
    std::wstring chassisType;       // e.g. "Desktop" / "Notebook" / "Space-saving"
    std::wstring systemModel;       // e.g. "VMware20,1" / "ThinkPad X1"
    std::wstring systemSerial;      // e.g. "888DM700018"
    std::wstring systemUuid;        // e.g. "09051822-0719-07DD-FE9A-008064B5F6D9"
    std::wstring assetTag;          // e.g. "None"
    std::wstring processorInfo;     // e.g. "AMD Ryzen / Intel Core ... Current speed: 3600MHz, Cores: 8"
    std::wstring memoryInfo;        // e.g. "16384 MB, Populated banks: 2, Free banks: 0"
    std::wstring diskSummary;       // e.g. "500.1 GB NVMe SSD, Model: ..., S/N: ..."
    std::wstring diskGeometry;      // e.g. "NVMe 500.1 GB / 976773168 Sector(s), Sector size: 512 B"
    std::wstring graphicsCards;     // e.g. "NVIDIA GeForce ... / VMware SVGA 3D"
    std::wstring soundCards;        // e.g. "High Definition Audio Device"
    std::wstring networkAdapters;   // e.g. "Adapter 1: Realtek PCIe GbE, MAC: 00:80:64:B5:F6:D9"
    std::wstring motherboard;       // e.g. "ASUSTeK / PRIME B650M-A"
    std::wstring biosInfo;          // e.g. "American Megatrends Inc., Version: 1402, Date: 08/15/2025"
    std::wstring storageController; // e.g. "Standard NVM Express Controller / SATA AHCI Controller"
};

struct DiskStampData {
    StampPresence presence = StampPresence::NoStampPresent;
    std::wstring certificateId;
    std::wstring timestampIso;
    std::wstring softwareVersion;
    std::wstring eraseStandardName;
    std::wstring verifyStatus;
    std::wstring diskModel;
    std::wstring diskSerial;
    std::wstring capacityText;
    std::wstring operatorName;
    std::wstring organizationName;
    std::wstring sha256Digest;
    std::wstring executionModeText;
    int passesCompleted = 0;
    HardwareProfile hwProfile;
};

struct EraseConfig {
    DiskInfo targetDisk;
    EraseStandard standard = EraseStandard::NistSp800_88_Rev1_Purge;
    VerifyPolicy verifyPolicy = VerifyPolicy::QuickSampleVerify;
    ExecutionMode execMode = ExecutionMode::SimulationDryRun;
    DiskStampPolicy stampPolicy = DiskStampPolicy::WriteErasureStamp;
    LogOutputPolicy logPolicy = LogOutputPolicy::EnableFileLogs;
    std::wstring operatorName;
    std::wstring organizationName;
    std::wstring notes;
    std::wstring outputDirectory;
};

struct EraseResultReport {
    std::wstring certificateId;
    std::wstring startTimeIso;
    std::wstring endTimeIso;
    double elapsedSeconds = 0.0;
    RuntimeEnv runtimeEnv = RuntimeEnv::NormalWindows;
    EraseConfig config;
    EraseStatus finalStatus = EraseStatus::Idle;
    int totalPassesCompleted = 0;
    int totalPassesPlanned = 0;
    ULONGLONG bytesProcessed = 0;
    std::wstring verifyResultText;
    std::wstring stampStatusText;
    std::wstring errorMessage;
    std::wstring sha256Fingerprint;
    std::wstring savedHtmlPath;
    std::wstring savedLogPath;
    std::wstring savedJsonPath;
    DiskStampData stampData;
};

// Helper Formatting & Font Functions
void EnsureJapaneseFontsLoaded();
const wchar_t* SelectBestJapaneseUiFontName();
std::wstring FormatBytes(ULONGLONG bytes);
std::wstring GetMediaKindText(MediaKind kind);
std::wstring GetBusKindText(BusKind kind);
std::wstring GetSafetyStateText(SafetyState state);
std::wstring GetEraseStandardName(EraseStandard stdType);
std::wstring GetEraseStandardDesc(EraseStandard stdType);
int GetEraseStandardPassCount(EraseStandard stdType);
