#include "StampManager.h"
#include "CertificateGen.h"
#include "EfiStampPayloads.h"
#include <sstream>
#include <cstring>
#include <algorithm>

namespace {
    constexpr UINT_PTR IDC_STAMP_BTN_FULLSCREEN  = 2001;
    constexpr UINT_PTR IDC_STAMP_BTN_SAVE_LOGS   = 2002;
    constexpr UINT_PTR IDC_STAMP_BTN_TOGGLE_DISK = 2003;
    constexpr UINT_PTR IDC_STAMP_BTN_OPEN_HTML   = 2004;
    constexpr UINT_PTR IDC_STAMP_BTN_COPY_CLIP   = 2005;
    constexpr UINT_PTR IDC_STAMP_BTN_CLOSE       = 2006;

    constexpr UINT_PTR IDC_FP_LIST_DRIVES        = 2101;
    constexpr UINT_PTR IDC_FP_EDT_PATH           = 2102;
    constexpr UINT_PTR IDC_FP_BTN_SHELL_BROWSE   = 2103;
    constexpr UINT_PTR IDC_FP_BTN_OK             = 2104;
    constexpr UINT_PTR IDC_FP_BTN_CANCEL         = 2105;

    #pragma pack(push, 1)
    struct EfiReportRow {
        char label[28];
        char value[92];
    };

    struct KadeEfiPayloadBlock {
        char magic[24];
        char headerSub[96];
        char badgeText[32];
        EfiReportRow reportRows[7];
        EfiReportRow hwRows[15];
    };

    struct FatDirEntry {
        uint8_t  name[11];
        uint8_t  attr;
        uint8_t  ntRes;
        uint8_t  crtTimeTenth;
        uint16_t crtTime;
        uint16_t crtDate;
        uint16_t lstAccDate;
        uint16_t fstClusHI;
        uint16_t wrtTime;
        uint16_t wrtDate;
        uint16_t fstClusLO;
        uint32_t fileSize;
    };
    #pragma pack(pop)

    struct StampDialogContext {
        DiskStampData stamp;
        std::wstring htmlPath;
        EraseResultReport fullReport;
        bool hasFullReport = false;
        DiskInfo targetDisk;
        bool hasTargetDisk = false;
        bool isFullScreen = false;
        RECT savedWindowRect = {};
        LONG_PTR savedStyle = 0;
        LONG_PTR savedExStyle = 0;
        HFONT hFontBtn = nullptr;
        HWND btnFullScreen = nullptr;
        HWND btnSaveLogs = nullptr;
        HWND btnToggleDisk = nullptr;
        HWND btnHtml = nullptr;
        HWND btnCopy = nullptr;
        HWND btnClose = nullptr;
    };

    struct FolderPickerContext {
        std::wstring selectedPath;
        bool accepted = false;
        HFONT hFont = nullptr;
        HWND listDrives = nullptr;
        HWND edtPath = nullptr;
        std::vector<std::wstring> drivePaths;
    };

    void CopyFixedAscii(char* dst, size_t cap, const std::string& src)
    {
        if (cap == 0) {
            return;
        }
        std::memset(dst, 0, cap);
        size_t n = (src.size() < cap - 1) ? src.size() : (cap - 1);
        for (size_t i = 0; i < n; ++i) {
            unsigned char c = static_cast<unsigned char>(src[i]);
            dst[i] = (c >= 32 && c <= 126) ? static_cast<char>(c) : '?';
        }
    }

    std::wstring ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valName)
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return L"";
        }
        wchar_t buf[512] = {};
        DWORD cb = sizeof(buf);
        DWORD type = 0;
        std::wstring res;
        if (RegQueryValueExW(hKey, valName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS) {
            if (type == REG_SZ || type == REG_EXPAND_SZ) {
                res = buf;
            } else if (type == REG_MULTI_SZ) {
                res = buf;
            }
        }
        RegCloseKey(hKey);
        return res;
    }

    DWORD ReadRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valName)
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return 0;
        }
        DWORD val = 0;
        DWORD cb = sizeof(val);
        RegQueryValueExW(hKey, valName, nullptr, nullptr, reinterpret_cast<LPBYTE>(&val), &cb);
        RegCloseKey(hKey);
        return val;
    }

    std::wstring TrimWide(const std::wstring& s)
    {
        size_t first = s.find_first_not_of(L" \t\r\n");
        if (first == std::wstring::npos) {
            return L"";
        }
        size_t last = s.find_last_not_of(L" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    std::wstring GetSmbiosString(const uint8_t* structStart, uint8_t structLen, const uint8_t* tableEnd, uint8_t strIdx)
    {
        if (strIdx == 0 || structStart + structLen >= tableEnd) {
            return L"";
        }
        const char* p = reinterpret_cast<const char*>(structStart + structLen);
        const char* end = reinterpret_cast<const char*>(tableEnd);
        uint8_t cur = 1;
        while (p < end && *p != '\0') {
            size_t len = strnlen(p, static_cast<size_t>(end - p));
            if (cur == strIdx) {
                int wlen = MultiByteToWideChar(CP_UTF8, 0, p, static_cast<int>(len), nullptr, 0);
                if (wlen > 0) {
                    std::wstring w(wlen, L'\0');
                    MultiByteToWideChar(CP_UTF8, 0, p, static_cast<int>(len), &w[0], wlen);
                    return TrimWide(w);
                }
                return L"";
            }
            p += len + 1;
            cur++;
        }
        return L"";
    }

    std::wstring MapSmbiosChassisType(uint8_t code)
    {
        switch (code & 0x7F) {
        case 0x03: return L"Desktop";
        case 0x04: return L"Low Profile Desktop";
        case 0x05: return L"Pizza Box";
        case 0x06: return L"Mini Tower";
        case 0x07: return L"Tower";
        case 0x08: return L"Portable";
        case 0x09: return L"Laptop";
        case 0x0A: return L"Notebook";
        case 0x0B: return L"Hand Held";
        case 0x0D: return L"All in One";
        case 0x0E: return L"Sub Notebook";
        case 0x0F: return L"Space-saving";
        case 0x10: return L"Lunch Box";
        case 0x11: return L"Main Server Chassis";
        case 0x17: return L"Rack Mount Chassis";
        case 0x1E: return L"Tablet";
        case 0x1F: return L"Convertible";
        case 0x20: return L"Detachable";
        case 0x23: return L"Mini PC";
        case 0x24: return L"Stick PC";
        default:   return L"Standard Enclosure";
        }
    }

    std::vector<std::wstring> EnumDevicesByClassGuid(const GUID& classGuid, int maxItems = 3)
    {
        std::vector<std::wstring> results;
        HDEVINFO hDevInfo = SetupDiGetClassDevsW(&classGuid, nullptr, nullptr, DIGCF_PRESENT);
        if (hDevInfo == INVALID_HANDLE_VALUE) {
            return results;
        }

        SP_DEVINFO_DATA devData = {};
        devData.cbSize = sizeof(devData);
        for (DWORD i = 0; SetupDiEnumDeviceInfo(hDevInfo, i, &devData); ++i) {
            wchar_t friendly[256] = {};
            wchar_t desc[256] = {};
            wchar_t mfg[128] = {};

            SetupDiGetDeviceRegistryPropertyW(hDevInfo, &devData, SPDRP_FRIENDLYNAME, nullptr, reinterpret_cast<PBYTE>(friendly), sizeof(friendly), nullptr);
            SetupDiGetDeviceRegistryPropertyW(hDevInfo, &devData, SPDRP_DEVICEDESC, nullptr, reinterpret_cast<PBYTE>(desc), sizeof(desc), nullptr);
            SetupDiGetDeviceRegistryPropertyW(hDevInfo, &devData, SPDRP_MFG, nullptr, reinterpret_cast<PBYTE>(mfg), sizeof(mfg), nullptr);

            std::wstring name = wcslen(friendly) > 0 ? friendly : desc;
            name = TrimWide(name);
            if (name.empty()) {
                continue;
            }

            std::wstring mfgStr = TrimWide(mfg);
            if (!mfgStr.empty() && mfgStr.find(L"標準") == std::wstring::npos &&
                mfgStr.find(L"Standard") == std::wstring::npos &&
                name.find(mfgStr) == std::wstring::npos) {
                name = mfgStr + L", " + name;
            }

            bool duplicate = false;
            for (const auto& existing : results) {
                if (existing == name) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                results.push_back(name);
                if (static_cast<int>(results.size()) >= maxItems) {
                    break;
                }
            }
        }

        SetupDiDestroyDeviceInfoList(hDevInfo);
        return results;
    }

    std::wstring JoinStrings(const std::vector<std::wstring>& items, const std::wstring& sep)
    {
        std::wstring out;
        for (size_t i = 0; i < items.size(); ++i) {
            if (i > 0) {
                out += sep;
            }
            out += items[i];
        }
        return out;
    }

    std::wstring CollectNetworkAdaptersWithMac()
    {
        // Query HKLM\SYSTEM\CurrentControlSet\Control\Class\{4d36e972-e325-11ce-bfc1-08002be10318}
        // combined with SetupAPI & dynamic iphlpapi GetAdaptersInfo for MAC addresses
        #pragma pack(push, 8)
        struct IP_ADDR_STRING_MIN {
            IP_ADDR_STRING_MIN* Next;
            char IpAddress[16];
            char IpMask[16];
            DWORD Context;
        };
        struct IP_ADAPTER_INFO_MIN {
            IP_ADAPTER_INFO_MIN* Next;
            DWORD ComboIndex;
            char AdapterName[260];
            char Description[132];
            UINT AddressLength;
            BYTE Address[8];
            DWORD Index;
            UINT Type;
        };
        #pragma pack(pop)

        std::vector<std::wstring> netItems;
        HMODULE hIphlp = LoadLibraryW(L"iphlpapi.dll");
        if (hIphlp) {
            using GetAdaptersInfoFn = ULONG(WINAPI*)(IP_ADAPTER_INFO_MIN*, PULONG);
            auto fnGetAdaptersInfo = reinterpret_cast<GetAdaptersInfoFn>(GetProcAddress(hIphlp, "GetAdaptersInfo"));
            if (fnGetAdaptersInfo) {
                ULONG bufLen = 0;
                if (fnGetAdaptersInfo(nullptr, &bufLen) == ERROR_BUFFER_OVERFLOW && bufLen > 0) {
                    std::vector<uint8_t> buf(bufLen, 0);
                    auto* pInfo = reinterpret_cast<IP_ADAPTER_INFO_MIN*>(buf.data());
                    if (fnGetAdaptersInfo(pInfo, &bufLen) == NO_ERROR) {
                        int idx = 1;
                        for (auto* cur = pInfo; cur != nullptr && idx <= 3; cur = cur->Next) {
                            if (cur->AddressLength == 6) {
                                wchar_t macStr[32] = {};
                                swprintf_s(macStr, L"%02x:%02x:%02x:%02x:%02x:%02x",
                                    cur->Address[0], cur->Address[1], cur->Address[2],
                                    cur->Address[3], cur->Address[4], cur->Address[5]);

                                int wlen = MultiByteToWideChar(CP_ACP, 0, cur->Description, -1, nullptr, 0);
                                std::wstring descW = L"Network Adapter";
                                if (wlen > 1) {
                                    descW.resize(wlen - 1);
                                    MultiByteToWideChar(CP_ACP, 0, cur->Description, -1, &descW[0], wlen);
                                }
                                netItems.push_back(L"Adapter " + std::to_wstring(idx) + L": " + descW + L", " + macStr);
                                idx++;
                            }
                        }
                    }
                }
            }
            FreeLibrary(hIphlp);
        }

        if (netItems.empty()) {
            const GUID guidNet = { 0x4d36e972, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };
            auto names = EnumDevicesByClassGuid(guidNet, 2);
            for (size_t i = 0; i < names.size(); ++i) {
                netItems.push_back(L"Adapter " + std::to_wstring(i + 1) + L": " + names[i]);
            }
        }

        return netItems.empty() ? L"None / Offline" : JoinStrings(netItems, L" | ");
    }
}

std::string StampManager::WideToUtf8(const std::wstring& wstr)
{
    if (wstr.empty()) {
        return "";
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return "";
    }
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &out[0], len, nullptr, nullptr);
    return out;
}

std::string StampManager::WideToAsciiSafe(const std::wstring& wstr)
{
    std::string out;
    out.reserve(wstr.size());
    for (wchar_t wc : wstr) {
        if (wc >= 32 && wc <= 126) {
            out.push_back(static_cast<char>(wc));
        } else if (wc == L'　') {
            out.push_back(' ');
        }
    }
    return out;
}

std::wstring StampManager::Utf8ToWide(const std::string& str)
{
    if (str.empty()) {
        return L"";
    }
    int len = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (len <= 0) {
        return L"";
    }
    std::wstring out(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, &out[0], len);
    return out;
}

std::string StampManager::SanitizePipe(const std::string& s)
{
    std::string out = s;
    for (char& c : out) {
        if (c == '|' || c == '\r' || c == '\n') {
            c = ' ';
        }
    }
    return out;
}

HardwareProfile StampManager::CollectMachineHardwareProfile(const DiskInfo& targetDisk)
{
    HardwareProfile hw;

    // 1. Parse Raw SMBIOS Firmware Table ('RSMB')
    struct RawSMBIOSData {
        BYTE  Used20CallingMethod;
        BYTE  SMBIOSMajorVersion;
        BYTE  SMBIOSMinorVersion;
        BYTE  DmiRevision;
        DWORD Length;
    };

    DWORD smbiosSize = GetSystemFirmwareTable('RSMB', 0, nullptr, 0);
    int populatedMemBanks = 0;
    int freeMemBanks = 0;
    DWORD smbiosCpuMhz = 0;
    DWORD smbiosCpuCores = 0;
    DWORD biosRomKb = 0;

    if (smbiosSize > sizeof(RawSMBIOSData)) {
        std::vector<uint8_t> smbiosBuf(smbiosSize, 0);
        if (GetSystemFirmwareTable('RSMB', 0, smbiosBuf.data(), smbiosSize) == smbiosSize) {
            auto* hdr = reinterpret_cast<const RawSMBIOSData*>(smbiosBuf.data());
            const uint8_t* p = smbiosBuf.data() + sizeof(RawSMBIOSData);
            const uint8_t* end = smbiosBuf.data() + smbiosSize;
            if ( sizeof(RawSMBIOSData) + hdr->Length <= smbiosSize ) {
                end = smbiosBuf.data() + sizeof(RawSMBIOSData) + hdr->Length;
            }

            while (p + 4 <= end) {
                uint8_t type = p[0];
                uint8_t len  = p[1];
                if (len < 4 || p + len > end) {
                    break;
                }

                if (type == 0 && len >= 0x0A) { // BIOS Information
                    std::wstring vendor = GetSmbiosString(p, len, end, p[0x04]);
                    std::wstring ver    = GetSmbiosString(p, len, end, p[0x05]);
                    std::wstring date   = GetSmbiosString(p, len, end, p[0x08]);
                    biosRomKb = (static_cast<DWORD>(p[0x09]) + 1) * 64;
                    hw.biosInfo = vendor;
                    if (!ver.empty())  hw.biosInfo += L", Version: " + ver;
                    if (!date.empty()) hw.biosInfo += L", Date: " + date;
                    if (biosRomKb > 0) hw.biosInfo += L", ROM size: " + std::to_wstring(biosRomKb) + L" KB";
                } else if (type == 1 && len >= 0x08) { // System Information
                    hw.manufacturer = GetSmbiosString(p, len, end, p[0x04]);
                    hw.systemModel  = GetSmbiosString(p, len, end, p[0x05]);
                    hw.systemSerial = GetSmbiosString(p, len, end, p[0x07]);
                    if (len >= 0x18) {
                        const uint8_t* u = p + 0x08;
                        wchar_t uuidBuf[64] = {};
                        swprintf_s(uuidBuf,
                            L"%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                            u[3], u[2], u[1], u[0], u[5], u[4], u[7], u[6],
                            u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
                        hw.systemUuid = uuidBuf;
                    }
                } else if (type == 2 && len >= 0x06) { // Baseboard / Motherboard
                    std::wstring mbMfg  = GetSmbiosString(p, len, end, p[0x04]);
                    std::wstring mbProd = GetSmbiosString(p, len, end, p[0x05]);
                    if (!mbMfg.empty() || !mbProd.empty()) {
                        hw.motherboard = mbMfg + (mbProd.empty() ? L"" : (L" / " + mbProd));
                    }
                } else if (type == 3 && len >= 0x09) { // System Enclosure / Chassis
                    hw.chassisType = MapSmbiosChassisType(p[0x05]);
                    std::wstring tag = GetSmbiosString(p, len, end, p[0x08]);
                    if (!tag.empty()) {
                        hw.assetTag = tag;
                    }
                } else if (type == 4 && len >= 0x18) { // Processor
                    uint16_t curSpd = *reinterpret_cast<const uint16_t*>(p + 0x16);
                    if (curSpd > 0) {
                        smbiosCpuMhz = curSpd;
                    }
                    if (len >= 0x24) {
                        smbiosCpuCores = p[0x23];
                    }
                } else if (type == 17 && len >= 0x0E) { // Memory Device
                    uint16_t memSz = *reinterpret_cast<const uint16_t*>(p + 0x0C);
                    if (memSz != 0 && memSz != 0xFFFF) {
                        populatedMemBanks++;
                    } else {
                        freeMemBanks++;
                    }
                }

                // Advance past string-set (terminated by double-null \0\0)
                const uint8_t* strPtr = p + len;
                while (strPtr + 1 < end && !(strPtr[0] == 0 && strPtr[1] == 0)) {
                    strPtr++;
                }
                p = (strPtr + 1 < end) ? (strPtr + 2) : end;
            }
        }
    }

    // 2. Registry Fallbacks for BIOS / System / Baseboard / CPU
    const wchar_t* biosRegKey = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
    if (hw.manufacturer.empty()) {
        hw.manufacturer = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"SystemManufacturer");
    }
    if (hw.systemModel.empty()) {
        hw.systemModel = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"SystemProductName");
    }
    if (hw.motherboard.empty()) {
        std::wstring bMfg  = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"BaseBoardManufacturer");
        std::wstring bProd = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"BaseBoardProduct");
        if (!bMfg.empty() || !bProd.empty()) {
            hw.motherboard = bMfg + L" / " + bProd;
        }
    }
    if (hw.biosInfo.empty()) {
        std::wstring bVen  = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"BIOSVendor");
        std::wstring bVer  = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"BIOSVersion");
        std::wstring bDate = ReadRegString(HKEY_LOCAL_MACHINE, biosRegKey, L"BIOSReleaseDate");
        hw.biosInfo = bVen + L", Version: " + bVer + L", Date: " + bDate;
    }

    if (hw.manufacturer.empty()) hw.manufacturer = L"Standard System Vendor";
    if (hw.chassisType.empty())  hw.chassisType  = L"Desktop / Space-saving";
    if (hw.systemModel.empty())  hw.systemModel  = L"Standard PC";
    if (hw.systemSerial.empty()) hw.systemSerial = L"None / System Default";
    if (hw.systemUuid.empty())   hw.systemUuid   = L"00000000-0000-0000-0000-000000000000";
    if (hw.assetTag.empty() || hw.assetTag == L"Default string" || hw.assetTag == L"To Be Filled By O.E.M.") {
        hw.assetTag = L"None";
    }
    if (hw.motherboard.empty())  hw.motherboard  = hw.manufacturer + L" / " + hw.systemModel;

    // 3. Processor Info
    const wchar_t* cpuKey = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    std::wstring cpuName = TrimWide(ReadRegString(HKEY_LOCAL_MACHINE, cpuKey, L"ProcessorNameString"));
    DWORD cpuMhz = ReadRegDword(HKEY_LOCAL_MACHINE, cpuKey, L"~MHz");
    if (cpuMhz == 0) {
        cpuMhz = smbiosCpuMhz;
    }
    SYSTEM_INFO sysInfo = {};
    GetNativeSystemInfo(&sysInfo);
    DWORD threads = sysInfo.dwNumberOfProcessors;
    DWORD cores = (smbiosCpuCores > 0) ? smbiosCpuCores : threads;
    if (cpuName.empty()) {
        cpuName = L"x86/x64 Compatible Processor";
    }
    hw.processorInfo = cpuName + L", Current speed: " + std::to_wstring(cpuMhz) +
        L" MHz, Cores: " + std::to_wstring(cores) + L" (" + std::to_wstring(threads) + L" Threads)";

    // 4. Memory Info
    MEMORYSTATUSEX memSt = {};
    memSt.dwLength = sizeof(memSt);
    GlobalMemoryStatusEx(&memSt);
    ULONGLONG totalMb = memSt.ullTotalPhys / (1024ULL * 1024ULL);
    hw.memoryInfo = std::to_wstring(totalMb) + L" MB, Populated banks: " +
        std::to_wstring(populatedMemBanks > 0 ? populatedMemBanks : 1) +
        L", Free memory banks: " + std::to_wstring(freeMemBanks);

    // 5. Disk Summary & Geometry
    DWORD secSz = (targetDisk.bytesPerSector >= 512) ? targetDisk.bytesPerSector : 512;
    ULONGLONG totalSectors = targetDisk.totalBytes / secSz;
    hw.diskSummary = FormatBytes(targetDisk.totalBytes) + L" " +
        GetMediaKindText(targetDisk.mediaKind) + L", Model: " + targetDisk.modelName +
        L", Serial: " + targetDisk.serialNumber;
    hw.diskGeometry = GetBusKindText(targetDisk.busKind) + L" " +
        FormatBytes(targetDisk.totalBytes) + L" / " +
        std::to_wstring(totalSectors) + L" Sector(s), Sector size: " +
        std::to_wstring(secSz) + L" B";

    // 6. Graphics Card, Sound Cards, Network Adapters, Storage Controllers
    const GUID guidDisplay = { 0x4d36e968, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };
    const GUID guidMedia   = { 0x4d36e96c, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };
    const GUID guidScsi    = { 0x4d36e97b, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };
    const GUID guidHdc     = { 0x4d36e96a, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };

    auto gpus = EnumDevicesByClassGuid(guidDisplay, 2);
    if (gpus.empty()) {
        DISPLAY_DEVICEW dd = {};
        dd.cb = sizeof(dd);
        if (EnumDisplayDevicesW(nullptr, 0, &dd, 0) && wcslen(dd.DeviceString) > 0) {
            gpus.push_back(dd.DeviceString);
        }
    }
    hw.graphicsCards = gpus.empty() ? L"Standard VGA / GOP Graphics Adapter" : JoinStrings(gpus, L" / ");

    auto sounds = EnumDevicesByClassGuid(guidMedia, 2);
    if (sounds.empty()) {
        hw.soundCards = L"None / Standard High Definition Audio";
    } else {
        std::wstring sndOut;
        for (size_t i = 0; i < sounds.size(); ++i) {
            if (i > 0) sndOut += L" | ";
            sndOut += L"Card " + std::to_wstring(i + 1) + L": " + sounds[i];
        }
        hw.soundCards = sndOut;
    }

    hw.networkAdapters = CollectNetworkAdaptersWithMac();

    auto scsiDevs = EnumDevicesByClassGuid(guidScsi, 2);
    auto hdcDevs  = EnumDevicesByClassGuid(guidHdc, 2);
    for (const auto& h : hdcDevs) {
        if (scsiDevs.size() < 3) {
            scsiDevs.push_back(h);
        }
    }
    hw.storageController = scsiDevs.empty() ? L"Standard Storage / NVMe / AHCI Controller" : JoinStrings(scsiDevs, L" / ");

    return hw;
}

DiskStampData StampManager::BuildStampFromReport(const EraseResultReport& report)
{
    DiskStampData s;
    s.presence = (report.finalStatus == EraseStatus::CompletedSuccess)
        ? StampPresence::ValidStampFound
        : StampPresence::NoStampPresent;
    s.certificateId = report.certificateId;
    s.timestampIso = report.endTimeIso;
    s.softwareVersion = std::wstring(APP_NAME) + L" Suite v" + APP_VERSION;
    s.eraseStandardName = GetEraseStandardName(report.config.standard);
    s.verifyStatus = report.verifyResultText;
    s.diskModel = report.config.targetDisk.modelName;
    s.diskSerial = report.config.targetDisk.serialNumber;
    s.capacityText = FormatBytes(report.config.targetDisk.totalBytes);
    s.operatorName = report.config.operatorName;
    s.organizationName = report.config.organizationName;
    s.sha256Digest = report.sha256Fingerprint;

    if (report.config.stampPolicy == DiskStampPolicy::SkipErasureStamp) {
        s.executionModeText = L"Pure Zero Wiped (スタンプなし・全セクタ完全未初期化状態)";
    } else if (report.config.execMode == ExecutionMode::SimulationDryRun) {
        s.executionModeText = L"Simulation / Dry-Run Report Stamp";
    } else {
        s.executionModeText = L"Bootable Report Stamp Active (UEFI GOP & BIOS/CSM MBR)";
    }

    s.passesCompleted = report.totalPassesCompleted;
    s.hwProfile = CollectMachineHardwareProfile(report.config.targetDisk);
    return s;
}

bool StampManager::WriteStampToDisk(
    HANDLE hDisk,
    DWORD sectorSize,
    const DiskStampData& stamp,
    std::function<void(const std::wstring&)> onLog)
{
    if (hDisk == INVALID_HANDLE_VALUE || hDisk == nullptr) {
        return false;
    }

    // We build a 256-sector (128 KB) image at LBA 0..255 containing:
    // - LBA 0     : Hybrid MBR (16-bit Real Mode BIOS/CSM bootloader + Partition 1 Type 0xEF at LBA 64)
    // - LBA 1..4  : KADE_STAMP_V2 structured UTF-8 digital stamp + full HardwareProfile
    // - LBA 5..12 : 16-bit Real Mode Stage-2 Full-Screen Report Viewer (loaded at 0x8000 by LBA 0)
    // - LBA 64..255: FAT16 EFI System Partition (8192 total sectors in BPB = 8095 clusters)
    //                with \EFI\BOOT\BOOTX64.EFI, \EFI\BOOT\BOOTIA32.EFI, and \EFI\BOOT\REPORT.TXT
    DWORD alignSector = (sectorSize >= 512) ? sectorSize : 512;
    const DWORD totalSectorsToWrite = 256;
    const DWORD totalBufSize = totalSectorsToWrite * 512;
    const DWORD allocSize = ((totalBufSize + alignSector - 1) / alignSector) * alignSector;

    BYTE* stampBuf = static_cast<BYTE*>(VirtualAlloc(
        nullptr,
        allocSize,
        MEM_COMMIT | MEM_RESERVE,
        PAGE_READWRITE
    ));
    if (!stampBuf) {
        return false;
    }

    std::memset(stampBuf, 0, allocSize);

    // ------------------------------------------------------------------------
    // Prepare KadeEfiPayloadBlock (shared between UEFI GOP and BIOS Stage-2)
    // ------------------------------------------------------------------------
    KadeEfiPayloadBlock payload = {};
    CopyFixedAscii(payload.magic, sizeof(payload.magic), "KADE_EFI_STAMP_V2_MAGIC");
    CopyFixedAscii(payload.headerSub, sizeof(payload.headerSub),
        "NIST SP 800-88 Rev.1 / DoD 5220.22-M Certified Sanitization & Hardware Verification");
    CopyFixedAscii(payload.badgeText, sizeof(payload.badgeText), "SANITIZED & VERIFIED");

    const struct { const char* lbl; std::string val; } repRows[7] = {
        { "Report / Cert ID  :", WideToAsciiSafe(stamp.certificateId) },
        { "Sanitization Date :", WideToAsciiSafe(stamp.timestampIso) },
        { "Software Version  :", WideToAsciiSafe(stamp.softwareVersion.empty() ? L"KanoAyu Disk Eraser v1.3.0" : stamp.softwareVersion) },
        { "Erasure Standard  :", WideToAsciiSafe(stamp.eraseStandardName) + " (" + std::to_string(stamp.passesCompleted) + " Passes)" },
        { "Verification      :", WideToAsciiSafe(stamp.verifyStatus) },
        { "Operator / Org    :", WideToAsciiSafe(stamp.operatorName + L" / " + stamp.organizationName) },
        { "SHA-256 Signature :", WideToAsciiSafe(stamp.sha256Digest) }
    };
    for (int i = 0; i < 7; ++i) {
        CopyFixedAscii(payload.reportRows[i].label, sizeof(payload.reportRows[i].label), repRows[i].lbl);
        CopyFixedAscii(payload.reportRows[i].value, sizeof(payload.reportRows[i].value), repRows[i].val);
    }

    const struct { const char* lbl; std::string val; } hwRows[15] = {
        { "Manufacturer      :", WideToAsciiSafe(stamp.hwProfile.manufacturer) },
        { "Chassis Type      :", WideToAsciiSafe(stamp.hwProfile.chassisType) },
        { "System Model      :", WideToAsciiSafe(stamp.hwProfile.systemModel) },
        { "System Serial     :", WideToAsciiSafe(stamp.hwProfile.systemSerial) },
        { "System UUID       :", WideToAsciiSafe(stamp.hwProfile.systemUuid) },
        { "Asset Tag         :", WideToAsciiSafe(stamp.hwProfile.assetTag) },
        { "Processor (CPU)   :", WideToAsciiSafe(stamp.hwProfile.processorInfo) },
        { "Total Memory      :", WideToAsciiSafe(stamp.hwProfile.memoryInfo) },
        { "Sanitized Disk    :", WideToAsciiSafe(stamp.hwProfile.diskSummary) },
        { "Disk Geometry     :", WideToAsciiSafe(stamp.hwProfile.diskGeometry) },
        { "Graphics Adapter  :", WideToAsciiSafe(stamp.hwProfile.graphicsCards) },
        { "Audio Controller  :", WideToAsciiSafe(stamp.hwProfile.soundCards) },
        { "Network / MAC     :", WideToAsciiSafe(stamp.hwProfile.networkAdapters) },
        { "Motherboard       :", WideToAsciiSafe(stamp.hwProfile.motherboard) },
        { "BIOS / Storage    :", WideToAsciiSafe(stamp.hwProfile.biosInfo + L" | " + stamp.hwProfile.storageController) }
    };
    for (int i = 0; i < 15; ++i) {
        CopyFixedAscii(payload.hwRows[i].label, sizeof(payload.hwRows[i].label), hwRows[i].lbl);
        CopyFixedAscii(payload.hwRows[i].value, sizeof(payload.hwRows[i].value), hwRows[i].val);
    }

    // ------------------------------------------------------------------------
    // 1. LBA 0: Hybrid MBR (BIOS Stage-1 Loader + Partition 1 Type 0xEF at LBA 64)
    // ------------------------------------------------------------------------
    // Loads 8 sectors from LBA 5 into 0x0000:0x8000 via INT 13h AH=42h (fallback AH=02h CHS)
    const BYTE mbrCode[] = {
        0xFA,                         // cli
        0x31, 0xC0,                   // xor ax, ax
        0x8E, 0xD8,                   // mov ds, ax
        0x8E, 0xC0,                   // mov es, ax
        0x8E, 0xD0,                   // mov ss, ax
        0xBC, 0x00, 0x7C,             // mov sp, 0x7C00
        0xFB,                         // sti
        // Try INT 13h AH=42h Extended Read using DAP at 0x7C40
        0xBE, 0x40, 0x7C,             // mov si, 0x7C40
        0xB4, 0x42,                   // mov ah, 0x42
        0xCD, 0x13,                   // int 0x13
        0x73, 0x0E,                   // jnc jump_stage2
        // Fallback: INT 13h AH=02h CHS Read (8 sectors, Cyl 0, Head 0, Sector 6 -> 0x8000)
        0x31, 0xC0,                   // xor ax, ax
        0xCD, 0x13,                   // int 0x13 (reset disk)
        0xBB, 0x00, 0x80,             // mov bx, 0x8000
        0xB8, 0x08, 0x02,             // mov ax, 0x0208 (8 sectors)
        0xB9, 0x06, 0x00,             // mov cx, 0x0006 (sector 6)
        0x30, 0xF6,                   // xor dh, dh (head 0, dl=drive)
        0xCD, 0x13,                   // int 0x13
        0x72, 0x05,                   // jc fallback_msg
        // jump_stage2:
        0xEA, 0x00, 0x80, 0x00, 0x00, // jmp 0x0000:0x8000
        // fallback_msg:
        0xBE, 0x50, 0x7C,             // mov si, 0x7C50
        0xB4, 0x0E,                   // mov ah, 0x0E
        0xAC,                         // lodsb
        0x84, 0xC0,                   // test al, al
        0x74, 0x04,                   // jz halt
        0xCD, 0x10,                   // int 0x10
        0xEB, 0xF7,                   // jmp loop
        0xF4,                         // hlt
        0xEB, 0xFD                    // jmp halt
    };
    std::memcpy(stampBuf, mbrCode, sizeof(mbrCode));

    // Disk Address Packet (DAP) at offset 0x40
    BYTE dap[16] = {
        0x10, 0x00,             // size = 16
        0x08, 0x00,             // count = 8 sectors
        0x00, 0x80, 0x00, 0x00, // buffer = 0x0000:0x8000
        0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 // LBA 5
    };
    std::memcpy(stampBuf + 0x40, dap, sizeof(dap));

    std::string fbBanner = "\r\n[KANOAYU DISK ERASER] SANITIZED & VERIFIED. Cert: " + WideToAsciiSafe(stamp.certificateId) + "\r\n";
    std::memcpy(stampBuf + 0x50, fbBanner.data(), (std::min)(fbBanner.size(), static_cast<size_t>(300)));

    // MBR Partition Entry 1 at 0x1BE: EFI System Partition (0xEF) starting at LBA 64, size 8192 sectors (4 MB)
    BYTE* part1 = stampBuf + 0x1BE;
    part1[0] = 0x80; // Active
    part1[1] = 0x01; part1[2] = 0x01; part1[3] = 0x00; // CHS start
    part1[4] = 0xEF; // EFI System Partition
    part1[5] = 0xFE; part1[6] = 0x3F; part1[7] = 0x04; // CHS end
    *reinterpret_cast<uint32_t*>(part1 + 8)  = 64;   // Start LBA = 64
    *reinterpret_cast<uint32_t*>(part1 + 12) = 8192; // Total Sectors = 8192 (4 MB FAT16)

    stampBuf[510] = 0x55;
    stampBuf[511] = 0xAA;

    // ------------------------------------------------------------------------
    // 2. LBA 1..4 (2048 bytes): KADE_STAMP_V2 Structured Digital Stamp Metadata
    // ------------------------------------------------------------------------
    std::ostringstream oss;
    oss << "KADE_STAMP_V2|"
        << SanitizePipe(WideToUtf8(stamp.certificateId)) << "|"
        << SanitizePipe(WideToUtf8(stamp.timestampIso)) << "|"
        << SanitizePipe(WideToUtf8(stamp.eraseStandardName)) << "|"
        << SanitizePipe(WideToUtf8(stamp.verifyStatus)) << "|"
        << SanitizePipe(WideToUtf8(stamp.diskModel)) << "|"
        << SanitizePipe(WideToUtf8(stamp.diskSerial)) << "|"
        << SanitizePipe(WideToUtf8(stamp.capacityText)) << "|"
        << SanitizePipe(WideToUtf8(stamp.operatorName)) << "|"
        << SanitizePipe(WideToUtf8(stamp.organizationName)) << "|"
        << SanitizePipe(WideToUtf8(stamp.sha256Digest)) << "|"
        << stamp.passesCompleted << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.manufacturer)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.chassisType)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.systemModel)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.systemSerial)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.systemUuid)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.assetTag)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.processorInfo)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.memoryInfo)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.diskSummary)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.diskGeometry)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.graphicsCards)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.soundCards)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.networkAdapters)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.motherboard)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.biosInfo)) << "|"
        << SanitizePipe(WideToUtf8(stamp.hwProfile.storageController)) << "|END";

    std::string metaPayload = oss.str();
    size_t maxMetaLen = 4 * 512 - 1;
    if (metaPayload.size() > maxMetaLen) {
        metaPayload.resize(maxMetaLen);
    }
    std::memcpy(stampBuf + 512, metaPayload.data(), metaPayload.size());

    // ------------------------------------------------------------------------
    // 3. LBA 5..12 (4096 bytes): 16-bit Real Mode BIOS Stage-2 Full-Screen Report Viewer
    // ------------------------------------------------------------------------
    BYTE* stage2 = stampBuf + (5 * 512);
    const BYTE stage2Code[] = {
        0xB8, 0x03, 0x00,             // mov ax, 0x0003 (80x25 color text)
        0xCD, 0x10,                   // int 0x10
        0xB8, 0x03, 0x10,             // mov ax, 0x1003 (disable blink -> bright bg)
        0x31, 0xDB,                   // xor bx, bx
        0xCD, 0x10,                   // int 0x10
        0xB4, 0x01,                   // mov ah, 0x01 (hide cursor)
        0xB9, 0x07, 0x26,             // mov cx, 0x2607
        0xCD, 0x10,                   // int 0x10
        // Paint row 0..1 Navy Header (attr 0x1F = White on Blue)
        0xB8, 0x00, 0x06,             // mov ax, 0x0600
        0xB7, 0x1F,                   // mov bh, 0x1F
        0x31, 0xC9,                   // xor cx, cx (0,0)
        0xBA, 0x4F, 0x01,             // mov dx, 0x014F (1,79)
        0xCD, 0x10,                   // int 0x10
        // Paint row 2..23 Light Slate Report Sheet (attr 0x70 = Black on Light Gray/White)
        0xB8, 0x00, 0x06,             // mov ax, 0x0600
        0xB7, 0x70,                   // mov bh, 0x70
        0xB9, 0x00, 0x02,             // mov cx, 0x0200 (2,0)
        0xBA, 0x4F, 0x17,             // mov dx, 0x174F (23,79)
        0xCD, 0x10,                   // int 0x10
        // Paint row 24 Footer Bar (attr 0x1E = Yellow on Blue)
        0xB8, 0x00, 0x06,             // mov ax, 0x0600
        0xB7, 0x1E,                   // mov bh, 0x1E
        0xB9, 0x00, 0x18,             // mov cx, 0x1800 (24,0)
        0xBA, 0x4F, 0x18,             // mov dx, 0x184F (24,79)
        0xCD, 0x10,                   // int 0x10
        // Reset cursor to (0,0)
        0xB4, 0x02,                   // mov ah, 0x02
        0x31, 0xDB,                   // xor bh, bh
        0x31, 0xD2,                   // xor dx, dx
        0xCD, 0x10,                   // int 0x10
        // Print full-screen report text starting at 0x8060
        0xBE, 0x60, 0x80,             // mov si, 0x8060
        0xB4, 0x0E,                   // mov ah, 0x0E
        0x31, 0xDB,                   // xor bx, bx
        0xAC,                         // lodsb
        0x84, 0xC0,                   // test al, al
        0x74, 0x04,                   // jz halt_loop
        0xCD, 0x10,                   // int 0x10
        0xEB, 0xF7,                   // jmp print_loop
        0xF4,                         // hlt
        0xEB, 0xFD                    // jmp halt_loop
    };
    std::memcpy(stage2, stage2Code, sizeof(stage2Code));

    auto FitLine78 = [](const std::string& s) -> std::string {
        if (s.size() > 78) {
            return s.substr(0, 78);
        }
        return s;
    };

    std::ostringstream biosScreen;
    biosScreen
        << FitLine78(" KANOAYU DISK ERASER - SANITIZATION & HARDWARE REPORT   [SANITIZED & VERIFIED]") << "\r\n"
        << FitLine78(" Cert: " + std::string(payload.reportRows[0].value) + " | Date: " + std::string(payload.reportRows[1].value)) << "\r\n"
        << FitLine78(" [Report Details]") << "\r\n"
        << FitLine78("  Software Version : " + std::string(payload.reportRows[2].value)) << "\r\n"
        << FitLine78("  Erasure Standard : " + std::string(payload.reportRows[3].value)) << "\r\n"
        << FitLine78("  Verification     : " + std::string(payload.reportRows[4].value)) << "\r\n"
        << FitLine78("  SHA-256 Digest   : " + std::string(payload.reportRows[6].value)) << "\r\n"
        << FitLine78(" [Hardware Details]") << "\r\n"
        << FitLine78("  Manufacturer     : " + std::string(payload.hwRows[0].value)) << "\r\n"
        << FitLine78("  Chassis / Model  : " + std::string(payload.hwRows[1].value) + " / " + std::string(payload.hwRows[2].value)) << "\r\n"
        << FitLine78("  Serial / Asset   : " + std::string(payload.hwRows[3].value) + " (Asset: " + std::string(payload.hwRows[5].value) + ")") << "\r\n"
        << FitLine78("  System UUID      : " + std::string(payload.hwRows[4].value)) << "\r\n"
        << FitLine78("  Processor (CPU)  : " + std::string(payload.hwRows[6].value)) << "\r\n"
        << FitLine78("  Total Memory     : " + std::string(payload.hwRows[7].value)) << "\r\n"
        << FitLine78("  Disk             : " + std::string(payload.hwRows[8].value)) << "\r\n"
        << FitLine78("  Disk Geometry    : " + std::string(payload.hwRows[9].value)) << "\r\n"
        << FitLine78("  Graphics Card    : " + std::string(payload.hwRows[10].value)) << "\r\n"
        << FitLine78("  Sound Cards      : " + std::string(payload.hwRows[11].value)) << "\r\n"
        << FitLine78("  Network / MAC    : " + std::string(payload.hwRows[12].value)) << "\r\n"
        << FitLine78("  Motherboard      : " + std::string(payload.hwRows[13].value)) << "\r\n"
        << FitLine78("  BIOS Information : " + WideToAsciiSafe(stamp.hwProfile.biosInfo)) << "\r\n"
        << FitLine78("  Storage Control  : " + WideToAsciiSafe(stamp.hwProfile.storageController)) << "\r\n"
        << FitLine78("  Operator / Org   : " + std::string(payload.reportRows[5].value)) << "\r\n"
        << "\r\n"
        << FitLine78(" Status: Data Permanently Sanitized. Bootable Report Stamp Active (No OS).");

    std::string biosText = biosScreen.str();
    size_t maxBiosLen = (8 * 512) - 0x64;
    if (biosText.size() > maxBiosLen) {
        biosText.resize(maxBiosLen);
    }
    std::memcpy(stage2 + 0x60, biosText.data(), biosText.size());

    // ------------------------------------------------------------------------
    // 4. LBA 64..255: FAT16 EFI System Partition (\EFI\BOOT\BOOTX64.EFI & BOOTIA32.EFI)
    // ------------------------------------------------------------------------
    BYTE* fatPart = stampBuf + (64 * 512);

    // Patch payload inside BOOTX64.EFI and BOOTIA32.EFI copies
    std::vector<uint8_t> efiX64(std::begin(g_BootX64EfiImage), std::end(g_BootX64EfiImage));
    std::vector<uint8_t> efiX86(std::begin(g_BootIa32EfiImage), std::end(g_BootIa32EfiImage));

    const char* magicKey = "KADE_EFI_STAMP_V2_MAGIC";
    size_t magicLen = std::strlen(magicKey);

    auto PatchEfiBinary = [&](std::vector<uint8_t>& bin) {
        if (bin.size() < sizeof(KadeEfiPayloadBlock)) {
            return;
        }
        for (size_t i = 0; i + sizeof(KadeEfiPayloadBlock) <= bin.size(); ++i) {
            if (std::memcmp(bin.data() + i, magicKey, magicLen) == 0) {
                std::memcpy(bin.data() + i, &payload, sizeof(KadeEfiPayloadBlock));
                break;
            }
        }
    };
    PatchEfiBinary(efiX64);
    PatchEfiBinary(efiX86);

    // Partition Sector 0 (LBA 64): FAT16 BPB
    BYTE* bpb = fatPart;
    bpb[0] = 0xEB; bpb[1] = 0x3C; bpb[2] = 0x90;
    std::memcpy(bpb + 3, "KANOAYU ", 8);
    *reinterpret_cast<uint16_t*>(bpb + 11) = 512;  // BytsPerSec
    bpb[13] = 1;                                   // SecPerClus = 1 (512B cluster)
    *reinterpret_cast<uint16_t*>(bpb + 14) = 1;    // RsvdSecCnt = 1
    bpb[16] = 2;                                   // NumFATs = 2
    *reinterpret_cast<uint16_t*>(bpb + 17) = 512;  // RootEntCnt = 512 (32 sectors)
    *reinterpret_cast<uint16_t*>(bpb + 19) = 8192; // TotSec16 = 8192 (8095 clusters -> pure FAT16)
    bpb[21] = 0xF8;                                // Media
    *reinterpret_cast<uint16_t*>(bpb + 22) = 32;   // FATSz16 = 32 sectors
    *reinterpret_cast<uint16_t*>(bpb + 24) = 63;   // SecPerTrk
    *reinterpret_cast<uint16_t*>(bpb + 26) = 255;  // NumHeads
    *reinterpret_cast<uint32_t*>(bpb + 28) = 64;   // HiddSec = 64
    bpb[36] = 0x80;                                // DrvNum
    bpb[38] = 0x29;                                // BootSig
    *reinterpret_cast<uint32_t*>(bpb + 39) = 0x20261023;
    std::memcpy(bpb + 43, "KADE_STAMP ", 11);
    std::memcpy(bpb + 54, "FAT16   ", 8);
    bpb[510] = 0x55;
    bpb[511] = 0xAA;

    // FAT #1 at Partition Sector 1..32, FAT #2 at Partition Sector 33..64
    uint16_t* fat1 = reinterpret_cast<uint16_t*>(fatPart + (1 * 512));
    uint16_t* fat2 = reinterpret_cast<uint16_t*>(fatPart + (33 * 512));

    fat1[0] = 0xFFF8;
    fat1[1] = 0xFFFF;
    fat1[2] = 0xFFFF; // Cluster 2: \EFI directory
    fat1[3] = 0xFFFF; // Cluster 3: \EFI\BOOT directory

    // Root Directory at Partition Sector 65..96 (32 sectors)
    auto* rootDir = reinterpret_cast<FatDirEntry*>(fatPart + (65 * 512));
    std::memcpy(rootDir[0].name, "KADE_STAMP ", 11);
    rootDir[0].attr = 0x08; // Volume Label

    std::memcpy(rootDir[1].name, "EFI        ", 11);
    rootDir[1].attr = 0x10; // Directory
    rootDir[1].fstClusLO = 2;

    // Cluster 2 (Partition Sector 97): \EFI directory
    auto* efiDir = reinterpret_cast<FatDirEntry*>(fatPart + (97 * 512));
    std::memcpy(efiDir[0].name, ".          ", 11);
    efiDir[0].attr = 0x10;
    efiDir[0].fstClusLO = 2;

    std::memcpy(efiDir[1].name, "..         ", 11);
    efiDir[1].attr = 0x10;
    efiDir[1].fstClusLO = 0;

    std::memcpy(efiDir[2].name, "BOOT       ", 11);
    efiDir[2].attr = 0x10;
    efiDir[2].fstClusLO = 3;

    // Cluster 3 (Partition Sector 98): \EFI\BOOT directory
    auto* bootDir = reinterpret_cast<FatDirEntry*>(fatPart + (98 * 512));
    std::memcpy(bootDir[0].name, ".          ", 11);
    bootDir[0].attr = 0x10;
    bootDir[0].fstClusLO = 3;

    std::memcpy(bootDir[1].name, "..         ", 11);
    bootDir[1].attr = 0x10;
    bootDir[1].fstClusLO = 2;

    // Place BOOTX64.EFI starting at Cluster 4 (Partition Sector 99)
    uint16_t nextCluster = 4;
    auto WriteFileToFat = [&](const char name11[11], const uint8_t* data, uint32_t size, FatDirEntry& dirEnt) {
        std::memcpy(dirEnt.name, name11, 11);
        dirEnt.attr = 0x20; // Archive
        dirEnt.fstClusLO = nextCluster;
        dirEnt.fileSize = size;

        uint32_t sectorsNeeded = (size + 511) / 512;
        if (sectorsNeeded == 0) {
            sectorsNeeded = 1;
        }
        uint16_t startClus = nextCluster;
        uint16_t endClus = static_cast<uint16_t>(startClus + sectorsNeeded - 1);

        BYTE* dst = fatPart + ((97 + (startClus - 2)) * 512);
        std::memcpy(dst, data, size);

        for (uint16_t c = startClus; c < endClus; ++c) {
            fat1[c] = c + 1;
        }
        fat1[endClus] = 0xFFFF;
        nextCluster = static_cast<uint16_t>(endClus + 1);
    };

    WriteFileToFat("BOOTX64 EFI", efiX64.data(), static_cast<uint32_t>(efiX64.size()), bootDir[2]);
    WriteFileToFat("BOOTIA32EFI", efiX86.data(), static_cast<uint32_t>(efiX86.size()), bootDir[3]);
    WriteFileToFat("REPORT  TXT", reinterpret_cast<const uint8_t*>(biosText.data()), static_cast<uint32_t>(biosText.size()), bootDir[4]);

    // Mirror FAT #1 into FAT #2
    std::memcpy(fat2, fat1, 32 * 512);

    // Write the 256-sector Hybrid Stamp to Disk LBA 0..255
    LARGE_INTEGER posZero = {};
    SetFilePointerEx(hDisk, posZero, nullptr, FILE_BEGIN);

    DWORD written = 0;
    BOOL ok = WriteFile(hDisk, stampBuf, allocSize, &written, nullptr);
    FlushFileBuffers(hDisk);

    DWORD bytesRet = 0;
    DeviceIoControl(hDisk, IOCTL_DISK_UPDATE_PROPERTIES, nullptr, 0, nullptr, 0, &bytesRet, nullptr);

    VirtualFree(stampBuf, 0, MEM_RELEASE);

    if (ok && written == allocSize) {
        if (onLog) {
            onLog(L"[DISK STAMP] 実機起動レポート画面 (BIOS/CSM フルスクリーン & UEFI GOP グラフィック両対応スタンプ) をディスクへ記録しました。");
        }
        return true;
    }

    return false;
}

bool StampManager::ApplyStampToDisk(
    const DiskInfo& disk,
    const DiskStampData& stamp,
    std::function<void(const std::wstring&)> onLog)
{
    if (disk.safetyState != SafetyState::SafeToErase &&
        disk.safetyState != SafetyState::UnlockedInternalSecondary) {
        if (onLog) {
            onLog(L"[SAFETY] 保護ロック中のディスクにはスタンプを書き込めません。");
        }
        return false;
    }

    HANDLE hDisk = CreateFileW(
        disk.devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH,
        nullptr
    );
    if (hDisk == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool ok = WriteStampToDisk(hDisk, disk.bytesPerSector, stamp, onLog);
    CloseHandle(hDisk);
    return ok;
}

bool StampManager::ClearStampFromDisk(
    const DiskInfo& disk,
    std::function<void(const std::wstring&)> onLog)
{
    if (disk.safetyState != SafetyState::SafeToErase &&
        disk.safetyState != SafetyState::UnlockedInternalSecondary) {
        if (onLog) {
            onLog(L"[SAFETY] 保護ロック中のディスクは操作できません。");
        }
        return false;
    }

    HANDLE hDisk = CreateFileW(
        disk.devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH,
        nullptr
    );
    if (hDisk == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD bytesRet = 0;
    DeviceIoControl(hDisk, IOCTL_DISK_DELETE_DRIVE_LAYOUT, nullptr, 0, nullptr, 0, &bytesRet, nullptr);

    DWORD alignSector = (disk.bytesPerSector >= 512) ? disk.bytesPerSector : 512;
    const DWORD clearBytes = ((256 * 512 + alignSector - 1) / alignSector) * alignSector;
    BYTE* zeroBuf = static_cast<BYTE*>(VirtualAlloc(nullptr, clearBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!zeroBuf) {
        CloseHandle(hDisk);
        return false;
    }

    std::memset(zeroBuf, 0, clearBytes);

    LARGE_INTEGER posZero = {};
    SetFilePointerEx(hDisk, posZero, nullptr, FILE_BEGIN);
    DWORD written = 0;
    BOOL ok = WriteFile(hDisk, zeroBuf, clearBytes, &written, nullptr);
    FlushFileBuffers(hDisk);
    DeviceIoControl(hDisk, IOCTL_DISK_UPDATE_PROPERTIES, nullptr, 0, nullptr, 0, &bytesRet, nullptr);

    VirtualFree(zeroBuf, 0, MEM_RELEASE);
    CloseHandle(hDisk);

    if (ok && written == clearBytes) {
        if (onLog) {
            onLog(L"[DISK STAMP] ディスク先頭領域 (LBA 0..255) の実機レポートスタンプを消去し、完全未初期化状態 (全0x00) に切り替えました。");
        }
        return true;
    }
    return false;
}

DiskStampData StampManager::ReadStampFromDisk(const DiskInfo& disk)
{
    DiskStampData result;
    result.presence = StampPresence::NoStampPresent;
    result.softwareVersion = std::wstring(APP_NAME) + L" Suite v" + APP_VERSION;
    result.diskModel = disk.modelName;
    result.diskSerial = disk.serialNumber;
    result.capacityText = FormatBytes(disk.totalBytes);
    result.hwProfile = CollectMachineHardwareProfile(disk);

    HANDLE hDisk = CreateFileW(
        disk.devicePath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_NO_BUFFERING,
        nullptr
    );
    if (hDisk == INVALID_HANDLE_VALUE) {
        return result;
    }

    DWORD alignSector = (disk.bytesPerSector >= 512) ? disk.bytesPerSector : 512;
    DWORD readSize = ((5 * 512 + alignSector - 1) / alignSector) * alignSector;

    BYTE* buf = static_cast<BYTE*>(VirtualAlloc(nullptr, readSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!buf) {
        CloseHandle(hDisk);
        return result;
    }

    LARGE_INTEGER posZero = {};
    SetFilePointerEx(hDisk, posZero, nullptr, FILE_BEGIN);

    DWORD bytesRead = 0;
    BOOL ok = ReadFile(hDisk, buf, readSize, &bytesRead, nullptr);
    CloseHandle(hDisk);

    if (!ok || bytesRead < 1024) {
        VirtualFree(buf, 0, MEM_RELEASE);
        return result;
    }

    const char* metaPtr = reinterpret_cast<const char*>(buf + 512);
    size_t maxMeta = readSize - 512 - 1;
    std::string rawMeta(metaPtr, strnlen(metaPtr, maxMeta));
    VirtualFree(buf, 0, MEM_RELEASE);

    const std::string prefixV2 = "KADE_STAMP_V2|";
    const std::string prefixV1 = "KADE_STAMP_V1|";
    if (rawMeta.rfind(prefixV2, 0) != 0 && rawMeta.rfind(prefixV1, 0) != 0) {
        return result;
    }

    std::vector<std::string> tokens;
    std::istringstream iss(rawMeta);
    std::string token;
    while (std::getline(iss, token, '|')) {
        tokens.push_back(token);
    }

    if (tokens.size() < 12) {
        return result;
    }

    result.presence = StampPresence::ValidStampFound;
    result.certificateId = Utf8ToWide(tokens[1]);
    result.timestampIso = Utf8ToWide(tokens[2]);
    result.eraseStandardName = Utf8ToWide(tokens[3]);
    result.verifyStatus = Utf8ToWide(tokens[4]);
    result.diskModel = Utf8ToWide(tokens[5]);
    result.diskSerial = Utf8ToWide(tokens[6]);
    result.capacityText = Utf8ToWide(tokens[7]);
    result.operatorName = Utf8ToWide(tokens[8]);
    result.organizationName = Utf8ToWide(tokens[9]);
    result.sha256Digest = Utf8ToWide(tokens[10]);
    result.passesCompleted = std::atoi(tokens[11].c_str());
    result.executionModeText = L"Bootable Report Stamp Active (UEFI GOP & BIOS/CSM MBR)";

    if (tokens.size() >= 28) {
        result.hwProfile.manufacturer      = Utf8ToWide(tokens[12]);
        result.hwProfile.chassisType       = Utf8ToWide(tokens[13]);
        result.hwProfile.systemModel       = Utf8ToWide(tokens[14]);
        result.hwProfile.systemSerial      = Utf8ToWide(tokens[15]);
        result.hwProfile.systemUuid        = Utf8ToWide(tokens[16]);
        result.hwProfile.assetTag          = Utf8ToWide(tokens[17]);
        result.hwProfile.processorInfo     = Utf8ToWide(tokens[18]);
        result.hwProfile.memoryInfo        = Utf8ToWide(tokens[19]);
        result.hwProfile.diskSummary       = Utf8ToWide(tokens[20]);
        result.hwProfile.diskGeometry      = Utf8ToWide(tokens[21]);
        result.hwProfile.graphicsCards     = Utf8ToWide(tokens[22]);
        result.hwProfile.soundCards        = Utf8ToWide(tokens[23]);
        result.hwProfile.networkAdapters   = Utf8ToWide(tokens[24]);
        result.hwProfile.motherboard       = Utf8ToWide(tokens[25]);
        result.hwProfile.biosInfo          = Utf8ToWide(tokens[26]);
        result.hwProfile.storageController = Utf8ToWide(tokens[27]);
    }

    return result;
}

void StampManager::RenderStampCard(HDC hdc, const RECT& rcClient, const DiskStampData& stamp)
{
    const wchar_t* jpFace = SelectBestJapaneseUiFontName();

    // Clean Slate-White Canvas (KanoAyu Original Report Sheet Theme)
    HBRUSH bgBrush = CreateSolidBrush(RGB(241, 245, 249));
    FillRect(hdc, &rcClient, bgBrush);
    DeleteObject(bgBrush);

    // Top Header Banner (Deep Navy + Cyan Accent Strip)
    RECT rcBanner = { 0, 0, rcClient.right, 68 };
    HBRUSH bannerBrush = CreateSolidBrush(RGB(15, 23, 42));
    FillRect(hdc, &rcBanner, bannerBrush);
    DeleteObject(bannerBrush);

    RECT rcAccent = { 0, 68, rcClient.right, 72 };
    HBRUSH accentBrush = CreateSolidBrush(RGB(14, 165, 233));
    FillRect(hdc, &rcAccent, accentBrush);
    DeleteObject(accentBrush);

    // Original KanoAyu Geometric Emblem (Cyan/Emerald 4-Tile Hex Shield)
    HBRUSH emOuter = CreateSolidBrush(RGB(14, 165, 233));
    HBRUSH emInner = CreateSolidBrush(RGB(15, 23, 42));
    HBRUSH emGreen = CreateSolidBrush(RGB(16, 185, 129));
    HBRUSH emWhite = CreateSolidBrush(RGB(255, 255, 255));

    RECT r0 = { 22, 14, 62, 54 }; FillRect(hdc, &r0, emOuter);
    RECT r1 = { 26, 18, 58, 50 }; FillRect(hdc, &r1, emInner);
    RECT q1 = { 30, 22, 40, 32 }; FillRect(hdc, &q1, emOuter);
    RECT q2 = { 44, 22, 54, 32 }; FillRect(hdc, &q2, emGreen);
    RECT q3 = { 30, 36, 40, 46 }; FillRect(hdc, &q3, emGreen);
    RECT q4 = { 44, 36, 54, 46 }; FillRect(hdc, &q4, emWhite);

    DeleteObject(emOuter);
    DeleteObject(emInner);
    DeleteObject(emGreen);
    DeleteObject(emWhite);

    SetBkMode(hdc, TRANSPARENT);

    HFONT fontBrand = CreateFontW(24, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFace);
    HFONT fontSub = CreateFontW(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFace);
    HFONT fontSecHdr = CreateFontW(17, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFace);
    HFONT fontLabel = CreateFontW(14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFace);
    HFONT fontVal = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFace);

    HGDIOBJ oldFont = SelectObject(hdc, fontBrand);
    SetTextColor(hdc, RGB(255, 255, 255));
    const wchar_t* brandTitle = L"KANOAYU DISK ERASER  -  実機消去証明＆ハードウェアレポート";
    TextOutW(hdc, 74, 11, brandTitle, static_cast<int>(wcslen(brandTitle)));

    SelectObject(hdc, fontSub);
    SetTextColor(hdc, RGB(186, 230, 253));
    const wchar_t* brandSub = L"Machine Sanitization & Hardware Verification Report (BIOS/CSM & UEFI Bootable Stamp Suite)";
    TextOutW(hdc, 76, 40, brandSub, static_cast<int>(wcslen(brandSub)));

    bool isCertified = (stamp.presence == StampPresence::ValidStampFound);
    COLORREF badgeColor = isCertified ? RGB(16, 185, 129) : RGB(245, 158, 11);
    RECT rcBadge = { rcClient.right - 250, 16, rcClient.right - 22, 52 };
    HBRUSH badgeBrush = CreateSolidBrush(badgeColor);
    FillRect(hdc, &rcBadge, badgeBrush);
    DeleteObject(badgeBrush);

    SelectObject(hdc, fontLabel);
    SetTextColor(hdc, RGB(15, 23, 42));
    const wchar_t* badgeText = isCertified
        ? L"★ SANITIZED & VERIFIED"
        : L"● HARDWARE PREVIEW";
    DrawTextW(hdc, badgeText, -1, &rcBadge, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int marginX = 22;
    int cardRight = rcClient.right - 22;
    HPEN borderPen = CreatePen(PS_SOLID, 1, RGB(203, 213, 225));
    HBRUSH whiteBrush = CreateSolidBrush(RGB(255, 255, 255));
    HGDIOBJ oldPen = SelectObject(hdc, borderPen);
    HGDIOBJ oldBr  = SelectObject(hdc, whiteBrush);

    // ------------------------------------------------------------------------
    // Section 1: Report details (消去レポート詳細)
    // ------------------------------------------------------------------------
    int y = 80;
    SelectObject(hdc, fontSecHdr);
    SetTextColor(hdc, RGB(15, 23, 42));
    const wchar_t* sec1Title = L"Report details (消去証明・レポート詳細)";
    TextOutW(hdc, marginX, y, sec1Title, static_cast<int>(wcslen(sec1Title)));
    y += 22;

    const struct { const wchar_t* label; std::wstring val; } repRows[] = {
        { L"Report UUID / ID :", stamp.certificateId.empty() ? L"(未発行 - 消去実行で自動採番)" : stamp.certificateId },
        { L"Report date      :", stamp.timestampIso.empty() ? CertificateGen::GetCurrentIsoTimestamp() : stamp.timestampIso },
        { L"Software version :", stamp.softwareVersion.empty() ? (std::wstring(APP_NAME) + L" Suite v" + APP_VERSION) : stamp.softwareVersion },
        { L"Erasure standard :", stamp.eraseStandardName.empty() ? L"NIST SP 800-88 Rev.1 Purge" : (stamp.eraseStandardName + L" (" + std::to_wstring(stamp.passesCompleted) + L" Passes)") },
        { L"Verification     :", stamp.verifyStatus.empty() ? L"READY" : stamp.verifyStatus },
        { L"Disk stamp state :", stamp.executionModeText.empty() ? L"Bootable Report Stamp Ready" : stamp.executionModeText },
        { L"SHA-256 digest   :", stamp.sha256Digest.empty() ? L"N/A (Generated upon sanitization completion)" : stamp.sha256Digest }
    };

    int sec1Bottom = y + 7 * 20 + 12;
    Rectangle(hdc, marginX, y, cardRight, sec1Bottom);

    int rowY = y + 6;
    for (const auto& r : repRows) {
        SelectObject(hdc, fontLabel);
        SetTextColor(hdc, RGB(51, 65, 85));
        TextOutW(hdc, marginX + 14, rowY, r.label, static_cast<int>(wcslen(r.label)));

        SelectObject(hdc, fontVal);
        SetTextColor(hdc, RGB(15, 23, 42));
        TextOutW(hdc, marginX + 185, rowY, r.val.c_str(), static_cast<int>(r.val.size()));
        rowY += 20;
    }

    // ------------------------------------------------------------------------
    // Section 2: Hardware details (実機ハードウェア詳細仕様)
    // ------------------------------------------------------------------------
    y = sec1Bottom + 10;
    SelectObject(hdc, fontSecHdr);
    SetTextColor(hdc, RGB(15, 23, 42));
    const wchar_t* sec2Title = L"Hardware details (対象実機ハードウェアプロファイル)";
    TextOutW(hdc, marginX, y, sec2Title, static_cast<int>(wcslen(sec2Title)));
    y += 22;

    const auto& hw = stamp.hwProfile;
    const struct { const wchar_t* label; std::wstring val; } hwRows[] = {
        { L"Manufacturer     :", hw.manufacturer },
        { L"Chassis type     :", hw.chassisType },
        { L"Model            :", hw.systemModel },
        { L"Serial           :", hw.systemSerial },
        { L"UUID             :", hw.systemUuid },
        { L"Asset tag        :", hw.assetTag },
        { L"Processor        :", hw.processorInfo },
        { L"Total memory     :", hw.memoryInfo },
        { L"Disk             :", hw.diskSummary },
        { L"Disk geometry    :", hw.diskGeometry },
        { L"Graphics card    :", hw.graphicsCards },
        { L"Sound cards      :", hw.soundCards },
        { L"Network adapters :", hw.networkAdapters },
        { L"Motherboard      :", hw.motherboard },
        { L"BIOS information :", hw.biosInfo },
        { L"Storage control  :", hw.storageController }
    };

    int sec2Bottom = y + 16 * 20 + 12;
    Rectangle(hdc, marginX, y, cardRight, sec2Bottom);

    rowY = y + 6;
    for (const auto& r : hwRows) {
        SelectObject(hdc, fontLabel);
        SetTextColor(hdc, RGB(51, 65, 85));
        TextOutW(hdc, marginX + 14, rowY, r.label, static_cast<int>(wcslen(r.label)));

        SelectObject(hdc, fontVal);
        SetTextColor(hdc, RGB(15, 23, 42));
        TextOutW(hdc, marginX + 185, rowY, r.val.c_str(), static_cast<int>(r.val.size()));
        rowY += 20;
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldFont);

    DeleteObject(borderPen);
    DeleteObject(whiteBrush);
    DeleteObject(fontBrand);
    DeleteObject(fontSub);
    DeleteObject(fontSecHdr);
    DeleteObject(fontLabel);
    DeleteObject(fontVal);
}

LRESULT CALLBACK StampManager::StampDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<StampDialogContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    auto LayoutButtons = [](HWND h, StampDialogContext* c) {
        if (!c) return;
        RECT rc = {};
        GetClientRect(h, &rc);
        int btnY = rc.bottom - 44;
        if (btnY < 605) btnY = 605;

        MoveWindow(c->btnFullScreen,  22,  btnY, 175, 34, TRUE);
        MoveWindow(c->btnSaveLogs,    203, btnY, 215, 34, TRUE);
        MoveWindow(c->btnToggleDisk,  424, btnY, 225, 34, TRUE);
        MoveWindow(c->btnHtml,        655, btnY, 130, 34, TRUE);
        MoveWindow(c->btnCopy,        791, btnY, 125, 34, TRUE);
        MoveWindow(c->btnClose,       rc.right - 122, btnY, 100, 34, TRUE);
    };

    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        ctx = static_cast<StampDialogContext*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));

        const wchar_t* jpFace = SelectBestJapaneseUiFontName();
        ctx->hFontBtn = CreateFontW(14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, jpFace);

        ctx->btnFullScreen = CreateWindowExW(0, L"BUTTON", L"全画面レポート表示 (ESC)",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 22, 610, 175, 34,
            hwnd, reinterpret_cast<HMENU>(IDC_STAMP_BTN_FULLSCREEN), cs->hInstance, nullptr);

        ctx->btnSaveLogs = CreateWindowExW(0, L"BUTTON", L"別ドライブへログ・証明書保存...",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 203, 610, 215, 34,
            hwnd, reinterpret_cast<HMENU>(IDC_STAMP_BTN_SAVE_LOGS), cs->hInstance, nullptr);

        ctx->btnToggleDisk = CreateWindowExW(0, L"BUTTON", L"スタンプ消去(完全0x00化) / 再刻印",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 424, 610, 225, 34,
            hwnd, reinterpret_cast<HMENU>(IDC_STAMP_BTN_TOGGLE_DISK), cs->hInstance, nullptr);

        ctx->btnHtml = CreateWindowExW(0, L"BUTTON", L"HTML証明書を開く",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 655, 610, 130, 34,
            hwnd, reinterpret_cast<HMENU>(IDC_STAMP_BTN_OPEN_HTML), cs->hInstance, nullptr);

        ctx->btnCopy = CreateWindowExW(0, L"BUTTON", L"レポートコピー",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 791, 610, 125, 34,
            hwnd, reinterpret_cast<HMENU>(IDC_STAMP_BTN_COPY_CLIP), cs->hInstance, nullptr);

        ctx->btnClose = CreateWindowExW(0, L"BUTTON", L"閉じる",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 922, 610, 100, 34,
            hwnd, reinterpret_cast<HMENU>(IDC_STAMP_BTN_CLOSE), cs->hInstance, nullptr);

        SendMessageW(ctx->btnFullScreen, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFontBtn), TRUE);
        SendMessageW(ctx->btnSaveLogs,   WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFontBtn), TRUE);
        SendMessageW(ctx->btnToggleDisk, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFontBtn), TRUE);
        SendMessageW(ctx->btnHtml,       WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFontBtn), TRUE);
        SendMessageW(ctx->btnCopy,       WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFontBtn), TRUE);
        SendMessageW(ctx->btnClose,      WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFontBtn), TRUE);

        LayoutButtons(hwnd, ctx);
        return 0;
    }

    case WM_SIZE:
        LayoutButtons(hwnd, ctx);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        if (ctx) {
            RenderStampCard(hdc, rc, ctx->stamp);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE && ctx && ctx->isFullScreen) {
            SendMessageW(hwnd, WM_COMMAND, IDC_STAMP_BTN_FULLSCREEN, 0);
            return 0;
        }
        break;

    case WM_COMMAND: {
        UINT id = LOWORD(wParam);

        if (id == IDC_STAMP_BTN_FULLSCREEN && ctx) {
            if (!ctx->isFullScreen) {
                GetWindowRect(hwnd, &ctx->savedWindowRect);
                ctx->savedStyle = GetWindowLongPtrW(hwnd, GWL_STYLE);
                ctx->savedExStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);

                SetWindowLongPtrW(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, WS_EX_TOPMOST);

                int scrW = GetSystemMetrics(SM_CXSCREEN);
                int scrH = GetSystemMetrics(SM_CYSCREEN);
                SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, scrW, scrH, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
                SetWindowTextW(ctx->btnFullScreen, L"通常ウィンドウに戻す");
                ctx->isFullScreen = true;
            } else {
                SetWindowLongPtrW(hwnd, GWL_STYLE, ctx->savedStyle);
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ctx->savedExStyle);
                int w = ctx->savedWindowRect.right - ctx->savedWindowRect.left;
                int h = ctx->savedWindowRect.bottom - ctx->savedWindowRect.top;
                SetWindowPos(hwnd, HWND_NOTOPMOST, ctx->savedWindowRect.left, ctx->savedWindowRect.top, w, h, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
                SetWindowTextW(ctx->btnFullScreen, L"全画面レポート表示 (ESC)");
                ctx->isFullScreen = false;
            }
            return 0;
        }

        if (id == IDC_STAMP_BTN_SAVE_LOGS && ctx) {
            std::wstring targetDir = SelectWritableFolderDialog(hwnd, L"");
            if (targetDir.empty()) {
                return 0;
            }

            EraseResultReport repToSave;
            if (ctx->hasFullReport) {
                repToSave = ctx->fullReport;
            } else {
                repToSave.certificateId = ctx->stamp.certificateId.empty() ? CertificateGen::GenerateCertificateId() : ctx->stamp.certificateId;
                repToSave.startTimeIso = ctx->stamp.timestampIso.empty() ? CertificateGen::GetCurrentIsoTimestamp() : ctx->stamp.timestampIso;
                repToSave.endTimeIso = repToSave.startTimeIso;
                repToSave.finalStatus = EraseStatus::CompletedSuccess;
                repToSave.totalPassesCompleted = ctx->stamp.passesCompleted > 0 ? ctx->stamp.passesCompleted : 1;
                repToSave.totalPassesPlanned = repToSave.totalPassesCompleted;
                repToSave.verifyResultText = ctx->stamp.verifyStatus.empty() ? L"VERIFIED" : ctx->stamp.verifyStatus;
                repToSave.stampStatusText = ctx->stamp.executionModeText;
                repToSave.config.operatorName = ctx->stamp.operatorName;
                repToSave.config.organizationName = ctx->stamp.organizationName;
                if (ctx->hasTargetDisk) {
                    repToSave.config.targetDisk = ctx->targetDisk;
                } else {
                    repToSave.config.targetDisk.modelName = ctx->stamp.diskModel;
                    repToSave.config.targetDisk.serialNumber = ctx->stamp.diskSerial;
                }
            }

            repToSave.config.outputDirectory = targetDir;
            if (CertificateGen::SaveAllReports(repToSave)) {
                ctx->htmlPath = repToSave.savedHtmlPath;
                ctx->stamp.sha256Digest = repToSave.sha256Fingerprint;
                InvalidateRect(hwnd, nullptr, TRUE);

                std::wstring okMsg = L"指定された保存先へ証明書および監査ログ一式を保存しました！\n\n"
                    L"・HTML証明書: " + repToSave.savedHtmlPath + L"\n"
                    L"・JSONレポート: " + repToSave.savedJsonPath + L"\n"
                    L"・TXT監査ログ: " + repToSave.savedLogPath;
                MessageBoxW(hwnd, okMsg.c_str(), L"ログ・証明書保存完了", MB_ICONINFORMATION);
            } else {
                MessageBoxW(hwnd, L"指定されたフォルダへの書き込みに失敗しました。USBメモリ等の書き込み可能なドライブを選択してください。", APP_NAME, MB_ICONERROR);
            }
            return 0;
        }

        if (id == IDC_STAMP_BTN_TOGGLE_DISK && ctx) {
            if (!ctx->hasTargetDisk) {
                MessageBoxW(hwnd, L"メイン画面で対象ディスクを選択してください。", APP_NAME, MB_ICONWARNING);
                return 0;
            }
            if (ctx->targetDisk.safetyState != SafetyState::SafeToErase &&
                ctx->targetDisk.safetyState != SafetyState::UnlockedInternalSecondary) {
                MessageBoxW(hwnd,
                    L"選択されているディスクは安全保護ロック中（OS起動ディスク等）のため、物理セクタのスタンプ切り替えはできません。\n"
                    L"（WinPE起動時または外部ディスク・ロック解除済セカンダリディスクで実行できます）",
                    L"KanoAyu Safety Guard", MB_ICONWARNING);
                return 0;
            }

            int ans = MessageBoxW(
                hwnd,
                L"対象ディスクの物理状態を切り替えます。\n\n"
                L"・[はい (Yes)]  : 通常通りディスクを完全消去した状態 (全セクタ0x00・未初期化・スタンプなし) に切り替える\n"
                L"・[いいえ (No)] : 実機ブート時にこのレポート画面を表示するブータブルスタンプ (BIOS/UEFI両対応) をディスクに書き込む\n"
                L"・[キャンセル]  : 何もしない",
                L"ディスク状態の切り替え (レポートスタンプ ⇔ 完全消去0x00状態)",
                MB_ICONQUESTION | MB_YESNOCANCEL
            );

            if (ans == IDYES) {
                if (ClearStampFromDisk(ctx->targetDisk, nullptr)) {
                    ctx->stamp.executionModeText = L"Pure Zero Wiped (スタンプ消去済・全セクタ完全未初期化 0x00)";
                    InvalidateRect(hwnd, nullptr, TRUE);
                    MessageBoxW(hwnd, L"ディスク先頭のレポートスタンプを消去し、通常通りの完全消去・未初期化状態 (全0x00) に戻しました！", APP_NAME, MB_ICONINFORMATION);
                } else {
                    MessageBoxW(hwnd, L"スタンプ消去に失敗しました。管理者権限を確認してください。", APP_NAME, MB_ICONERROR);
                }
            } else if (ans == IDNO) {
                if (ctx->stamp.certificateId.empty()) {
                    ctx->stamp.certificateId = CertificateGen::GenerateCertificateId();
                    ctx->stamp.timestampIso = CertificateGen::GetCurrentIsoTimestamp();
                    ctx->stamp.verifyStatus = L"STAMPED BY OPERATOR";
                }
                if (ApplyStampToDisk(ctx->targetDisk, ctx->stamp, nullptr)) {
                    ctx->stamp.presence = StampPresence::ValidStampFound;
                    ctx->stamp.executionModeText = L"Bootable Report Stamp Active (UEFI GOP & BIOS/CSM MBR)";
                    InvalidateRect(hwnd, nullptr, TRUE);
                    MessageBoxW(hwnd, L"実機起動レポート画面 (BIOS/CSM ＆ UEFI GOP 両対応ブータブルスタンプ) をディスクに記録しました！\nこのディスクから実機を起動するとレポート画面が表示されます。", APP_NAME, MB_ICONINFORMATION);
                } else {
                    MessageBoxW(hwnd, L"スタンプの書き込みに失敗しました。管理者権限を確認してください。", APP_NAME, MB_ICONERROR);
                }
            }
            return 0;
        }

        if (id == IDC_STAMP_BTN_OPEN_HTML && ctx) {
            if (!ctx->htmlPath.empty() && GetFileAttributesW(ctx->htmlPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                ShellExecuteW(hwnd, L"open", ctx->htmlPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            } else {
                MessageBoxW(hwnd, L"HTML証明書ファイルがまだ保存されていないか、ログ出力がオフになっています。\n左の「別ドライブへログ・証明書保存...」ボタンから任意の場所へ保存できます！", APP_NAME, MB_ICONINFORMATION);
            }
            return 0;
        }

        if (id == IDC_STAMP_BTN_COPY_CLIP && ctx) {
            const auto& hw = ctx->stamp.hwProfile;
            std::wstringstream ss;
            ss << L"========================================================================\r\n"
               << L"  KANOAYU DISK ERASER - SANITIZATION & HARDWARE VERIFICATION REPORT\r\n"
               << L"========================================================================\r\n"
               << L"[Report details]\r\n"
               << L"  Report UUID / ID : " << ctx->stamp.certificateId << L"\r\n"
               << L"  Report date      : " << ctx->stamp.timestampIso << L"\r\n"
               << L"  Software version : " << ctx->stamp.softwareVersion << L"\r\n"
               << L"  Erasure standard : " << ctx->stamp.eraseStandardName << L" (" << ctx->stamp.passesCompleted << L" Passes)\r\n"
               << L"  Verification     : " << ctx->stamp.verifyStatus << L"\r\n"
               << L"  Disk stamp state : " << ctx->stamp.executionModeText << L"\r\n"
               << L"  SHA-256 digest   : " << ctx->stamp.sha256Digest << L"\r\n\r\n"
               << L"[Hardware details]\r\n"
               << L"  Manufacturer     : " << hw.manufacturer << L"\r\n"
               << L"  Chassis type     : " << hw.chassisType << L"\r\n"
               << L"  Model            : " << hw.systemModel << L"\r\n"
               << L"  Serial           : " << hw.systemSerial << L"\r\n"
               << L"  UUID             : " << hw.systemUuid << L"\r\n"
               << L"  Asset tag        : " << hw.assetTag << L"\r\n"
               << L"  Processor        : " << hw.processorInfo << L"\r\n"
               << L"  Total memory     : " << hw.memoryInfo << L"\r\n"
               << L"  Disk             : " << hw.diskSummary << L"\r\n"
               << L"  Disk geometry    : " << hw.diskGeometry << L"\r\n"
               << L"  Graphics card    : " << hw.graphicsCards << L"\r\n"
               << L"  Sound cards      : " << hw.soundCards << L"\r\n"
               << L"  Network adapters : " << hw.networkAdapters << L"\r\n"
               << L"  Motherboard      : " << hw.motherboard << L"\r\n"
               << L"  BIOS information : " << hw.biosInfo << L"\r\n"
               << L"  Storage control  : " << hw.storageController << L"\r\n";

            std::wstring text = ss.str();
            if (OpenClipboard(hwnd)) {
                EmptyClipboard();
                size_t bytes = (text.size() + 1) * sizeof(wchar_t);
                HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
                if (hMem) {
                    void* ptr = GlobalLock(hMem);
                    std::memcpy(ptr, text.c_str(), bytes);
                    GlobalUnlock(hMem);
                    SetClipboardData(CF_UNICODETEXT, hMem);
                }
                CloseClipboard();
            }
            MessageBoxW(hwnd, L"消去証明＆ハードウェアレポート情報をクリップボードにコピーしました！", APP_NAME, MB_ICONINFORMATION);
            return 0;
        }

        if (id == IDC_STAMP_BTN_CLOSE || id == IDCANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }

    case WM_DESTROY:
        if (ctx && ctx->hFontBtn) {
            DeleteObject(ctx->hFontBtn);
            ctx->hFontBtn = nullptr;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void StampManager::ShowStampDialog(
    HWND hwndParent,
    const DiskStampData& stamp,
    const std::wstring& htmlCertPath,
    const EraseResultReport* optFullReport,
    const DiskInfo* optTargetDisk)
{
    EnsureJapaneseFontsLoaded();

    const wchar_t* clsName = L"KanoAyuErasureStampDlgClassV2";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = StampManager::StampDlgProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = LoadIconW(nullptr, IDI_SHIELD);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = clsName;
    RegisterClassExW(&wc);

    StampDialogContext ctx;
    ctx.stamp = stamp;
    ctx.htmlPath = htmlCertPath;
    if (optFullReport) {
        ctx.fullReport = *optFullReport;
        ctx.hasFullReport = true;
    }
    if (optTargetDisk) {
        ctx.targetDisk = *optTargetDisk;
        ctx.hasTargetDisk = true;
    }
    if (ctx.stamp.hwProfile.manufacturer.empty()) {
        DiskInfo dummyDisk = ctx.hasTargetDisk ? ctx.targetDisk : DiskInfo{};
        ctx.stamp.hwProfile = CollectMachineHardwareProfile(dummyDisk);
    }

    RECT rcParent = {};
    GetWindowRect(hwndParent, &rcParent);
    int dlgW = 1055;
    int dlgH = 695;
    int posX = rcParent.left + ((rcParent.right - rcParent.left) - dlgW) / 2;
    int posY = rcParent.top + ((rcParent.bottom - rcParent.top) - dlgH) / 2;
    if (posX < 0) posX = 10;
    if (posY < 0) posY = 10;

    HWND hDlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        clsName,
        L"KanoAyu Disk Eraser - 実機消去証明＆ハードウェアレポート画面 (Machine Sanitization & Hardware Report)",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        posX, posY, dlgW, dlgH,
        hwndParent,
        nullptr,
        GetModuleHandleW(nullptr),
        &ctx
    );

    if (!hDlg) {
        return;
    }

    EnableWindow(hwndParent, FALSE);

    MSG msg = {};
    while (IsWindow(hDlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && ctx.isFullScreen) {
            SendMessageW(hDlg, WM_KEYDOWN, VK_ESCAPE, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(hwndParent, TRUE);
    SetForegroundWindow(hwndParent);
}

bool StampManager::IsPathOnVolatileOrReadOnlyMedia(const std::wstring& path, std::wstring& outReason)
{
    if (path.size() < 2 || path[1] != L':') {
        outReason = L"相対パスまたは無効なパスです。";
        return true;
    }

    wchar_t root[4] = { static_cast<wchar_t>(towupper(path[0])), L':', L'\\', L'\0' };
    UINT dtype = GetDriveTypeW(root);
    if (dtype == DRIVE_CDROM) {
        outReason = std::wstring(root) + L" は CD/DVD/ISO 読み取り専用ドライブのため書き込みできません。";
        return true;
    }

    HKEY hMinNt = nullptr;
    bool isWinPe = (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT", 0, KEY_READ, &hMinNt) == ERROR_SUCCESS);
    if (hMinNt) {
        RegCloseKey(hMinNt);
    }

    if (isWinPe && root[0] == L'X') {
        outReason = L"X:\\ は WinPE の一時RAMディスクのため、PCを再起動・電源OFFすると保存したログが消えてしまいます。";
        return true;
    }

    return false;
}

LRESULT CALLBACK StampManager::FolderPickerDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<FolderPickerContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        ctx = static_cast<FolderPickerContext*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));

        const wchar_t* jpFace = SelectBestJapaneseUiFontName();
        ctx->hFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, jpFace);

        HWND lbl1 = CreateWindowExW(0, L"STATIC",
            L"1. 接続されているドライブから選択 (ISO/CD/DVD起動時はUSBメモリ等の書き込み可能ドライブを選択してください):",
            WS_CHILD | WS_VISIBLE, 16, 14, 650, 20, hwnd, nullptr, cs->hInstance, nullptr);

        ctx->listDrives = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL,
            16, 38, 650, 145, hwnd, reinterpret_cast<HMENU>(IDC_FP_LIST_DRIVES), cs->hInstance, nullptr);

        HWND lbl2 = CreateWindowExW(0, L"STATIC",
            L"2. 保存先フォルダパス (存在しないフォルダ名を入力した場合は自動作成されます):",
            WS_CHILD | WS_VISIBLE, 16, 192, 650, 20, hwnd, nullptr, cs->hInstance, nullptr);

        ctx->edtPath = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", ctx->selectedPath.c_str(),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            16, 216, 485, 26, hwnd, reinterpret_cast<HMENU>(IDC_FP_EDT_PATH), cs->hInstance, nullptr);

        HWND btnBrowse = CreateWindowExW(0, L"BUTTON", L"フォルダツリー参照...",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            510, 215, 156, 28, hwnd, reinterpret_cast<HMENU>(IDC_FP_BTN_SHELL_BROWSE), cs->hInstance, nullptr);

        HWND btnOk = CreateWindowExW(0, L"BUTTON", L"この保存先に決定 (OK)",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            350, 260, 180, 34, hwnd, reinterpret_cast<HMENU>(IDC_FP_BTN_OK), cs->hInstance, nullptr);

        HWND btnCancel = CreateWindowExW(0, L"BUTTON", L"キャンセル",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            540, 260, 126, 34, hwnd, reinterpret_cast<HMENU>(IDC_FP_BTN_CANCEL), cs->hInstance, nullptr);

        HWND kids[] = { lbl1, ctx->listDrives, lbl2, ctx->edtPath, btnBrowse, btnOk, btnCancel };
        for (HWND k : kids) {
            SendMessageW(k, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFont), TRUE);
        }

        // Populate drives
        wchar_t drivesBuf[512] = {};
        DWORD len = GetLogicalDriveStringsW(510, drivesBuf);
        for (DWORD i = 0; i < len; ) {
            std::wstring root = &drivesBuf[i];
            i += static_cast<DWORD>(root.size()) + 1;
            if (root.size() < 2) continue;

            UINT dtype = GetDriveTypeW(root.c_str());
            wchar_t volName[128] = {};
            wchar_t fsName[64] = {};
            GetVolumeInformationW(root.c_str(), volName, 128, nullptr, nullptr, nullptr, fsName, 64);

            ULARGE_INTEGER freeBytes = {};
            ULARGE_INTEGER totalBytes = {};
            GetDiskFreeSpaceExW(root.c_str(), &freeBytes, &totalBytes, nullptr);

            std::wstring typeDesc;
            if (dtype == DRIVE_CDROM) {
                typeDesc = L"[CD/DVD/ISO 読取専用 - 保存不可]";
            } else if (towupper(root[0]) == L'X') {
                typeDesc = L"[WinPE RAMディスク - 電源OFFで消去]";
            } else if (dtype == DRIVE_REMOVABLE) {
                typeDesc = L"★推奨 [USB/リムーバブル - 書込可能]";
            } else if (dtype == DRIVE_FIXED) {
                typeDesc = L"[ローカル/外付け固定ドライブ - 書込可能]";
            } else if (dtype == DRIVE_REMOTE) {
                typeDesc = L"[ネットワークドライブ - 書込可能]";
            } else {
                typeDesc = L"[ドライブ]";
            }

            std::wstring defaultSub = root + L"KanoAyu_Erasure_Logs";
            std::wstring itemText = root + L"  " + typeDesc +
                L"  Label: " + (wcslen(volName) ? volName : L"(なし)") +
                L" (" + (wcslen(fsName) ? fsName : L"RAW") + L", 空き: " + FormatBytes(freeBytes.QuadPart) + L")" +
                L"  ->  " + defaultSub;

            SendMessageW(ctx->listDrives, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(itemText.c_str()));
            ctx->drivePaths.push_back(defaultSub);
        }

        return 0;
    }

    case WM_COMMAND: {
        UINT id = LOWORD(wParam);
        UINT code = HIWORD(wParam);

        if (id == IDC_FP_LIST_DRIVES && (code == LBN_SELCHANGE || code == LBN_DBLCLK) && ctx) {
            int sel = static_cast<int>(SendMessageW(ctx->listDrives, LB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(ctx->drivePaths.size())) {
                SetWindowTextW(ctx->edtPath, ctx->drivePaths[sel].c_str());
            }
            return 0;
        }

        if (id == IDC_FP_BTN_SHELL_BROWSE && ctx) {
            BROWSEINFOW bi = {};
            bi.hwndOwner = hwnd;
            bi.lpszTitle = L"保存先フォルダを選択してください";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t path[MAX_PATH] = {};
                if (SHGetPathFromIDListW(pidl, path)) {
                    SetWindowTextW(ctx->edtPath, path);
                }
                CoTaskMemFree(pidl);
            }
            return 0;
        }

        if (id == IDC_FP_BTN_OK && ctx) {
            wchar_t buf[MAX_PATH] = {};
            GetWindowTextW(ctx->edtPath, buf, MAX_PATH);
            std::wstring chosen = TrimWide(buf);
            if (chosen.empty()) {
                MessageBoxW(hwnd, L"保存先フォルダパスを入力または選択してください。", APP_NAME, MB_ICONWARNING);
                return 0;
            }

            SHCreateDirectoryExW(hwnd, chosen.c_str(), nullptr);
            CreateDirectoryW(chosen.c_str(), nullptr);

            // Test write permission
            std::wstring testFile = chosen + L"\\_kade_write_test.tmp";
            HANDLE hTest = CreateFileW(testFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (hTest == INVALID_HANDLE_VALUE) {
                MessageBoxW(
                    hwnd,
                    L"選択されたフォルダに書き込みができません！\n"
                    L"CD/DVD/ISOドライブや書き込み禁止メディアではなく、USBメモリ等の書き込み可能なドライブを選択してください。",
                    L"書き込み不可エラー",
                    MB_ICONERROR
                );
                return 0;
            }
            CloseHandle(hTest);
            DeleteFileW(testFile.c_str());

            ctx->selectedPath = chosen;
            ctx->accepted = true;
            DestroyWindow(hwnd);
            return 0;
        }

        if (id == IDC_FP_BTN_CANCEL || id == IDCANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }

    case WM_DESTROY:
        if (ctx && ctx->hFont) {
            DeleteObject(ctx->hFont);
            ctx->hFont = nullptr;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

std::wstring StampManager::SelectWritableFolderDialog(
    HWND hwndOwner,
    const std::wstring& currentPath)
{
    EnsureJapaneseFontsLoaded();

    const wchar_t* clsName = L"KanoAyuFolderPickerDlgClass";
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = StampManager::FolderPickerDlgProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = LoadIconW(nullptr, IDI_SHIELD);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = clsName;
    RegisterClassExW(&wc);

    FolderPickerContext ctx;
    ctx.selectedPath = currentPath;

    RECT rcOwner = {};
    GetWindowRect(hwndOwner, &rcOwner);
    int dlgW = 695;
    int dlgH = 345;
    int posX = rcOwner.left + ((rcOwner.right - rcOwner.left) - dlgW) / 2;
    int posY = rcOwner.top + ((rcOwner.bottom - rcOwner.top) - dlgH) / 2;

    HWND hDlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        clsName,
        L"証明書・監査ログ 保存先ドライブ＆フォルダ指定 (ISO/CD/DVD・WinPE対応)",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        posX, posY, dlgW, dlgH,
        hwndOwner,
        nullptr,
        GetModuleHandleW(nullptr),
        &ctx
    );
    if (!hDlg) {
        return L"";
    }

    EnableWindow(hwndOwner, FALSE);

    MSG msg = {};
    while (IsWindow(hDlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(hwndOwner, TRUE);
    SetForegroundWindow(hwndOwner);

    return ctx.accepted ? ctx.selectedPath : L"";
}
