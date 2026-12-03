#include "Common.h"
#include "MainWindow.h"
#include "CertificateGen.h"
#include "StampManager.h"
#include <objbase.h>

static int RunAutomatedSelfTest()
{
    RuntimeEnv env = DiskManager::DetectRuntimeEnv();
    auto disks = DiskManager::EnumerateDisks(env, InternalDiskLockOverride::StrictLockInternal);

    DiskInfo dummyDisk;
    if (!disks.empty()) {
        dummyDisk = disks[0];
    } else {
        dummyDisk.diskIndex = 99;
        dummyDisk.devicePath = L"\\\\.\\PhysicalDrive99";
        dummyDisk.modelName = L"KanoAyu Virtual Test NVMe SSD";
        dummyDisk.serialNumber = L"KA-NVME-0001";
        dummyDisk.totalBytes = 512ULL * 1024 * 1024 * 1024;
        dummyDisk.bytesPerSector = 512;
        dummyDisk.mediaKind = MediaKind::NVMeSSD;
        dummyDisk.busKind = BusKind::NVMe;
    }

    EraseConfig cfg;
    cfg.targetDisk = dummyDisk;
    cfg.standard = EraseStandard::NistSp800_88_Rev1_Purge;
    cfg.verifyPolicy = VerifyPolicy::QuickSampleVerify;
    cfg.execMode = ExecutionMode::SimulationDryRun;
    cfg.stampPolicy = DiskStampPolicy::WriteErasureStamp;
    cfg.operatorName = L"KanoAyu Automated Test";
    cfg.organizationName = L"KanoAyu QA Suite";
    cfg.notes = L"NIST SP 800-88 Rev.1 Purge & Stamp Verification Run";
    cfg.outputDirectory = ConfigManager::GetDefaultCertFolder();

    std::atomic<int> cancelToken{ 0 };
    EraseResultReport rep = EraserEngine::ExecuteErase(cfg, env, cancelToken, nullptr, nullptr);

    if (rep.finalStatus != EraseStatus::CompletedSuccess) {
        return 1;
    }

    if (rep.stampData.presence != StampPresence::ValidStampFound) {
        return 2;
    }

    if (GetFileAttributesW(rep.savedHtmlPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return 3;
    }

    if (rep.stampData.hwProfile.manufacturer.empty() || rep.stampData.hwProfile.processorInfo.empty()) {
        return 4;
    }

    // Verify 256-sector Hybrid BIOS/UEFI Bootable Report Stamp writer on a temporary test image
    wchar_t tempDir[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempDir);
    std::wstring tempStampImg = std::wstring(tempDir) + L"kade_stamp_selftest.bin";
    HANDLE hImg = CreateFileW(tempStampImg.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hImg != INVALID_HANDLE_VALUE) {
        bool wrote = StampManager::WriteStampToDisk(hImg, 512, rep.stampData, nullptr);
        CloseHandle(hImg);
        DeleteFileW(tempStampImg.c_str());
        if (!wrote) {
            return 5;
        }
    }

    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow)
{
    if (lpCmdLine && wcsstr(lpCmdLine, L"--self-test") != nullptr) {
        return RunAutomatedSelfTest();
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    MainWindow mainWnd;
    if (!mainWnd.Create(hInstance, nCmdShow)) {
        CoUninitialize();
        return -1;
    }

    int ret = mainWnd.MessageLoop();
    CoUninitialize();
    return ret;
}
