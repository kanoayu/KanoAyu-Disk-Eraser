#pragma once

#include "Common.h"

enum class PrivilegeLevel {
    StandardUser,
    Administrator
};

class DiskManager {
public:
    static RuntimeEnv DetectRuntimeEnv();
    static PrivilegeLevel CheckPrivilegeLevel();
    static std::vector<DiskInfo> EnumerateDisks(
        RuntimeEnv currentEnv,
        InternalDiskLockOverride lockOverride
    );
    static std::vector<std::wstring> EnumerateRemovableUsbDrives();

private:
    static int GetSystemBootDiskIndex();
    static int GetWinpeSourceUsbDiskIndex();
    static BusKind MapStorageBusType(STORAGE_BUS_TYPE busType);
    static MediaKind DetectMediaKind(HANDLE hDisk, BusKind busKind, BYTE removableMedia);
    static void PopulateMountedVolumes(std::vector<DiskInfo>& disks);
    static void EvaluateSafetyState(
        DiskInfo& disk,
        RuntimeEnv currentEnv,
        int sysBootDiskIdx,
        int winpeUsbDiskIdx,
        InternalDiskLockOverride lockOverride
    );
    static std::string TrimAsciiString(const char* rawStr);
    static std::wstring AsciiToWide(const std::string& str);
};
