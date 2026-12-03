#include "DiskManager.h"
#include <algorithm>
#include <cctype>

RuntimeEnv DiskManager::DetectRuntimeEnv()
{
    HKEY hKey = nullptr;
    LONG res = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\MiniNT",
        0,
        KEY_READ,
        &hKey
    );
    if (res == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return RuntimeEnv::WinPE;
    }

    wchar_t sysDir[MAX_PATH] = {};
    if (GetSystemDirectoryW(sysDir, MAX_PATH) > 0) {
        if (sysDir[0] == L'X' || sysDir[0] == L'x') {
            return RuntimeEnv::WinPE;
        }
    }

    return RuntimeEnv::NormalWindows;
}

PrivilegeLevel DiskManager::CheckPrivilegeLevel()
{
    BOOL isMember = FALSE;
    PSID adminGroup = nullptr;
    SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;

    BOOL allocOk = AllocateAndInitializeSid(
        &ntAuth,
        2,
        SECURITY_BUILTIN_DOMAIN_RID,
        DOMAIN_ALIAS_RID_ADMINS,
        0, 0, 0, 0, 0, 0,
        &adminGroup
    );
    if (!allocOk) {
        return PrivilegeLevel::StandardUser;
    }

    CheckTokenMembership(nullptr, adminGroup, &isMember);
    FreeSid(adminGroup);

    if (isMember) {
        return PrivilegeLevel::Administrator;
    }

    return PrivilegeLevel::StandardUser;
}

int DiskManager::GetSystemBootDiskIndex()
{
    wchar_t sysDir[MAX_PATH] = {};
    if (GetSystemDirectoryW(sysDir, MAX_PATH) == 0) {
        return 0;
    }

    wchar_t volPath[16] = L"\\\\.\\C:";
    volPath[4] = sysDir[0];

    HANDLE hVol = CreateFileW(
        volPath,
        0,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr
    );
    if (hVol == INVALID_HANDLE_VALUE) {
        return 0;
    }

    VOLUME_DISK_EXTENTS extents = {};
    DWORD bytesRet = 0;
    BOOL ok = DeviceIoControl(
        hVol,
        IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS,
        nullptr,
        0,
        &extents,
        sizeof(extents),
        &bytesRet,
        nullptr
    );
    CloseHandle(hVol);

    if (!ok || extents.NumberOfDiskExtents == 0) {
        return 0;
    }

    return static_cast<int>(extents.Extents[0].DiskNumber);
}

int DiskManager::GetWinpeSourceUsbDiskIndex()
{
    wchar_t driveStrings[512] = {};
    DWORD len = GetLogicalDriveStringsW(511, driveStrings);
    if (len == 0) {
        return -1;
    }

    const wchar_t* ptr = driveStrings;
    while (*ptr != L'\0') {
        std::wstring root = ptr;
        ptr += root.length() + 1;

        std::wstring bootWimPath = root + L"sources\\boot.wim";
        DWORD attr = GetFileAttributesW(bootWimPath.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) {
            continue;
        }

        wchar_t volPath[16] = L"\\\\.\\C:";
        volPath[4] = root[0];
        HANDLE hVol = CreateFileW(
            volPath,
            0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );
        if (hVol == INVALID_HANDLE_VALUE) {
            continue;
        }

        VOLUME_DISK_EXTENTS extents = {};
        DWORD bytesRet = 0;
        BOOL ok = DeviceIoControl(
            hVol,
            IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS,
            nullptr,
            0,
            &extents,
            sizeof(extents),
            &bytesRet,
            nullptr
        );
        CloseHandle(hVol);

        if (ok && extents.NumberOfDiskExtents > 0) {
            return static_cast<int>(extents.Extents[0].DiskNumber);
        }
    }

    return -1;
}

BusKind DiskManager::MapStorageBusType(STORAGE_BUS_TYPE busType)
{
    switch (busType) {
    case BusTypeUsb:
        return BusKind::USB;
    case BusTypeSata:
    case BusTypeAta:
        return BusKind::SATA;
    case BusTypeNvme:
        return BusKind::NVMe;
    case BusTypeScsi:
    case BusTypeSas:
    case BusTypeFibre:
    case BusTypeiScsi:
        return BusKind::SCSI;
    case BusTypeSd:
        return BusKind::SD;
    case BusTypeMmc:
        return BusKind::MMC;
    case BusTypeRAID:
    case BusTypeSpaces:
        return BusKind::RAID;
    case BusTypeVirtual:
    case BusTypeFileBackedVirtual:
        return BusKind::Virtual;
    default:
        return BusKind::Unknown;
    }
}

MediaKind DiskManager::DetectMediaKind(HANDLE hDisk, BusKind busKind, BYTE removableMedia)
{
    if (busKind == BusKind::NVMe) {
        return MediaKind::NVMeSSD;
    }

    if (removableMedia != 0 || busKind == BusKind::SD || busKind == BusKind::MMC) {
        return MediaKind::RemovableFlash;
    }

    STORAGE_PROPERTY_QUERY seekQuery = {};
    seekQuery.PropertyId = StorageDeviceSeekPenaltyProperty;
    seekQuery.QueryType = PropertyStandardQuery;

    DEVICE_SEEK_PENALTY_DESCRIPTOR seekDesc = {};
    DWORD bytesRet = 0;
    BOOL ok = DeviceIoControl(
        hDisk,
        IOCTL_STORAGE_QUERY_PROPERTY,
        &seekQuery,
        sizeof(seekQuery),
        &seekDesc,
        sizeof(seekDesc),
        &bytesRet,
        nullptr
    );
    if (ok && bytesRet >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
        return seekDesc.IncursSeekPenalty ? MediaKind::HDD : MediaKind::SSD;
    }

    if (busKind == BusKind::USB) {
        return MediaKind::RemovableFlash;
    }

    return MediaKind::HDD;
}

std::string DiskManager::TrimAsciiString(const char* rawStr)
{
    if (!rawStr) {
        return "";
    }

    std::string s(rawStr);
    auto first = std::find_if_not(s.begin(), s.end(), [](unsigned char c) {
        return std::isspace(c) || c == '\0';
    });
    if (first == s.end()) {
        return "";
    }

    auto last = std::find_if_not(s.rbegin(), s.rend(), [](unsigned char c) {
        return std::isspace(c) || c == '\0';
    }).base();

    return std::string(first, last);
}

std::wstring DiskManager::AsciiToWide(const std::string& str)
{
    if (str.empty()) {
        return L"";
    }

    int len = MultiByteToWideChar(CP_ACP, 0, str.c_str(), -1, nullptr, 0);
    if (len <= 0) {
        return L"";
    }

    std::wstring result(len - 1, L'\0');
    MultiByteToWideChar(CP_ACP, 0, str.c_str(), -1, &result[0], len);
    return result;
}

void DiskManager::PopulateMountedVolumes(std::vector<DiskInfo>& disks)
{
    wchar_t driveStrings[512] = {};
    DWORD len = GetLogicalDriveStringsW(511, driveStrings);
    if (len == 0) {
        return;
    }

    const wchar_t* ptr = driveStrings;
    while (*ptr != L'\0') {
        std::wstring root = ptr;
        ptr += root.length() + 1;

        if (root.length() < 2) {
            continue;
        }

        wchar_t volPath[16] = L"\\\\.\\C:";
        volPath[4] = root[0];
        HANDLE hVol = CreateFileW(
            volPath,
            0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );
        if (hVol == INVALID_HANDLE_VALUE) {
            continue;
        }

        BYTE extBuf[512] = {};
        DWORD bytesRet = 0;
        BOOL ok = DeviceIoControl(
            hVol,
            IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS,
            nullptr,
            0,
            extBuf,
            sizeof(extBuf),
            &bytesRet,
            nullptr
        );
        CloseHandle(hVol);

        if (!ok) {
            continue;
        }

        auto* extents = reinterpret_cast<VOLUME_DISK_EXTENTS*>(extBuf);
        for (DWORD i = 0; i < extents->NumberOfDiskExtents; ++i) {
            int diskNum = static_cast<int>(extents->Extents[i].DiskNumber);
            for (auto& d : disks) {
                if (d.diskIndex != diskNum) {
                    continue;
                }
                if (!d.mountedVolumes.empty()) {
                    d.mountedVolumes += L", ";
                }
                d.mountedVolumes += root.substr(0, 2);
            }
        }
    }
}

void DiskManager::EvaluateSafetyState(
    DiskInfo& disk,
    RuntimeEnv currentEnv,
    int sysBootDiskIdx,
    int winpeUsbDiskIdx,
    InternalDiskLockOverride lockOverride)
{
    bool hasCDrive = (disk.mountedVolumes.find(L"C:") != std::wstring::npos) ||
                     (disk.mountedVolumes.find(L"c:") != std::wstring::npos);

    if (currentEnv == RuntimeEnv::NormalWindows && (disk.diskIndex == sysBootDiskIdx || hasCDrive)) {
        disk.safetyState = SafetyState::LockedSystemBootDisk;
        disk.safetyReason = L"現在のWindows OSが稼働しているシステム起動ディスクのため、安全保護ロックにより消去できません。";
        return;
    }

    if (currentEnv == RuntimeEnv::WinPE && disk.diskIndex == winpeUsbDiskIdx) {
        disk.safetyState = SafetyState::LockedWinpeBootDisk;
        disk.safetyReason = L"現在起動中のWinPEメディア自体のため、保護ロックされています。";
        return;
    }

    bool isExternalBus = (disk.busKind == BusKind::USB ||
                          disk.busKind == BusKind::SD ||
                          disk.busKind == BusKind::MMC ||
                          disk.mediaKind == MediaKind::RemovableFlash);

    if (currentEnv == RuntimeEnv::NormalWindows && !isExternalBus) {
        if (lockOverride == InternalDiskLockOverride::AllowNonBootInternal) {
            disk.safetyState = SafetyState::UnlockedInternalSecondary;
            disk.safetyReason = L"内蔵セカンダリディスク (ロック解除中 - 消去時は十分ご注意ください)";
            return;
        }

        disk.safetyState = SafetyState::LockedInternalDiskInWindows;
        disk.safetyReason = L"内蔵ストレージです。通常Windows上では誤消去防止のため保護されています(WinPE起動または上級者ロック解除で消去可能)。";
        return;
    }

    disk.safetyState = SafetyState::SafeToErase;
    if (currentEnv == RuntimeEnv::WinPE) {
        disk.safetyReason = L"WinPEモード: 内蔵・外部ストレージとして安全に完全消去可能です。";
    } else {
        disk.safetyReason = L"外部/リムーバブルストレージ: Windows上から安全に完全消去可能です。";
    }
}

std::vector<DiskInfo> DiskManager::EnumerateDisks(
    RuntimeEnv currentEnv,
    InternalDiskLockOverride lockOverride)
{
    std::vector<DiskInfo> result;
    int sysBootIdx = GetSystemBootDiskIndex();
    int winpeUsbIdx = (currentEnv == RuntimeEnv::WinPE) ? GetWinpeSourceUsbDiskIndex() : -1;

    for (int idx = 0; idx < 32; ++idx) {
        wchar_t devPath[64] = {};
        swprintf_s(devPath, L"\\\\.\\PhysicalDrive%d", idx);

        HANDLE hDisk = CreateFileW(
            devPath,
            0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );
        if (hDisk == INVALID_HANDLE_VALUE) {
            continue;
        }

        DiskInfo info;
        info.diskIndex = idx;
        info.devicePath = devPath;

        STORAGE_PROPERTY_QUERY propQuery = {};
        propQuery.PropertyId = StorageDeviceProperty;
        propQuery.QueryType = PropertyStandardQuery;

        BYTE propBuf[1024] = {};
        DWORD bytesRet = 0;
        BYTE removableFlag = 0;

        BOOL propOk = DeviceIoControl(
            hDisk,
            IOCTL_STORAGE_QUERY_PROPERTY,
            &propQuery,
            sizeof(propQuery),
            propBuf,
            sizeof(propBuf),
            &bytesRet,
            nullptr
        );
        if (propOk && bytesRet >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
            auto* desc = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(propBuf);
            removableFlag = desc->RemovableMedia;
            info.busKind = MapStorageBusType(desc->BusType);

            std::string vendorStr;
            std::string prodStr;
            if (desc->VendorIdOffset > 0 && desc->VendorIdOffset < bytesRet) {
                vendorStr = TrimAsciiString(reinterpret_cast<const char*>(propBuf + desc->VendorIdOffset));
            }
            if (desc->ProductIdOffset > 0 && desc->ProductIdOffset < bytesRet) {
                prodStr = TrimAsciiString(reinterpret_cast<const char*>(propBuf + desc->ProductIdOffset));
            }
            if (desc->ProductRevisionOffset > 0 && desc->ProductRevisionOffset < bytesRet) {
                info.firmwareRev = AsciiToWide(TrimAsciiString(reinterpret_cast<const char*>(propBuf + desc->ProductRevisionOffset)));
            }
            if (desc->SerialNumberOffset > 0 && desc->SerialNumberOffset < bytesRet) {
                info.serialNumber = AsciiToWide(TrimAsciiString(reinterpret_cast<const char*>(propBuf + desc->SerialNumberOffset)));
            }

            std::string combinedModel = vendorStr.empty() ? prodStr : (vendorStr + " " + prodStr);
            info.modelName = AsciiToWide(combinedModel);
        }

        if (info.modelName.empty()) {
            info.modelName = L"Generic Physical Disk";
        }
        if (info.serialNumber.empty()) {
            info.serialNumber = L"N/A";
        }

        BYTE geomBuf[256] = {};
        BOOL geomOk = DeviceIoControl(
            hDisk,
            IOCTL_DISK_GET_DRIVE_GEOMETRY_EX,
            nullptr,
            0,
            geomBuf,
            sizeof(geomBuf),
            &bytesRet,
            nullptr
        );
        if (geomOk) {
            auto* geomEx = reinterpret_cast<DISK_GEOMETRY_EX*>(geomBuf);
            info.totalBytes = static_cast<ULONGLONG>(geomEx->DiskSize.QuadPart);
            info.bytesPerSector = geomEx->Geometry.BytesPerSector;
            if (info.bytesPerSector == 0) {
                info.bytesPerSector = 512;
            }
        }

        info.mediaKind = DetectMediaKind(hDisk, info.busKind, removableFlag);
        CloseHandle(hDisk);

        if (info.totalBytes > 0) {
            result.push_back(info);
        }
    }

    PopulateMountedVolumes(result);

    for (auto& disk : result) {
        if (disk.mountedVolumes.empty()) {
            disk.mountedVolumes = L"(未割当/マウントなし)";
        }
        EvaluateSafetyState(disk, currentEnv, sysBootIdx, winpeUsbIdx, lockOverride);
    }

    return result;
}

std::vector<std::wstring> DiskManager::EnumerateRemovableUsbDrives()
{
    std::vector<std::wstring> usbDrives;
    wchar_t driveStrings[512] = {};
    DWORD len = GetLogicalDriveStringsW(511, driveStrings);
    if (len == 0) {
        return usbDrives;
    }

    const wchar_t* ptr = driveStrings;
    while (*ptr != L'\0') {
        std::wstring root = ptr;
        ptr += root.length() + 1;

        UINT driveType = GetDriveTypeW(root.c_str());
        if (driveType != DRIVE_REMOVABLE) {
            continue;
        }

        wchar_t volName[MAX_PATH] = {};
        GetVolumeInformationW(root.c_str(), volName, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);

        ULARGE_INTEGER totalBytes = {};
        GetDiskFreeSpaceExW(root.c_str(), nullptr, &totalBytes, nullptr);

        std::wstring label = root.substr(0, 2) + L" [";
        label += (wcslen(volName) > 0) ? volName : L"USB Drive";
        label += L" - " + FormatBytes(totalBytes.QuadPart) + L"]";
        usbDrives.push_back(label);
    }

    return usbDrives;
}
