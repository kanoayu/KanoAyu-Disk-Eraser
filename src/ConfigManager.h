#pragma once

#include "Common.h"

struct AppSettings {
    std::wstring operatorName = L"KanoAyu";
    std::wstring organizationName = L"KanoAyu Tools Lab";
    std::wstring defaultCertDir;
    EraseStandard defaultStandard = EraseStandard::NistSp800_88_Rev1_Purge;
    VerifyPolicy defaultVerify = VerifyPolicy::QuickSampleVerify;
    ExecutionMode defaultExecMode = ExecutionMode::SimulationDryRun;
    DiskStampPolicy defaultStampPolicy = DiskStampPolicy::WriteErasureStamp;
    LogOutputPolicy defaultLogPolicy = LogOutputPolicy::EnableFileLogs;
    InternalDiskLockOverride internalLock = InternalDiskLockOverride::StrictLockInternal;
};

class ConfigManager {
public:
    static std::wstring GetIniFilePath();
    static std::wstring GetDefaultCertFolder();
    static AppSettings LoadSettings();
    static void SaveSettings(const AppSettings& settings);
    static void ResetSettingsToDefault();
};
