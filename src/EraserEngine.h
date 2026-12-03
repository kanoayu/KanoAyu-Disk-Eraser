#pragma once

#include "Common.h"

enum class PassPatternType {
    FixedByte,
    ThreeByteCycle,
    CryptoRandom
};

struct PassSpec {
    int passNumber = 1;
    PassPatternType patternType = PassPatternType::FixedByte;
    BYTE byteVal1 = 0x00;
    BYTE byteVal2 = 0x00;
    BYTE byteVal3 = 0x00;
    std::wstring description;
};

struct EraseProgressInfo {
    EraseStatus status = EraseStatus::Idle;
    int currentPass = 0;
    int totalPasses = 0;
    int overallPercent = 0;
    int passPercent = 0;
    double speedMBps = 0.0;
    std::wstring statusText;
};

using ProgressCallback = std::function<void(const EraseProgressInfo&)>;
using LogCallback = std::function<void(const std::wstring&)>;

class EraserEngine {
public:
    static std::vector<PassSpec> BuildPassSchedule(EraseStandard standard);
    static EraseResultReport ExecuteErase(
        const EraseConfig& config,
        RuntimeEnv runtimeEnv,
        std::atomic<int>& cancelToken,
        ProgressCallback onProgress,
        LogCallback onLog
    );

private:
    static void FillBufferWithPattern(BYTE* buf, size_t bufSize, const PassSpec& spec);
    static std::vector<HANDLE> LockAndDismountVolumes(int diskIndex, LogCallback onLog);
    static void UnlockAndCloseVolumes(std::vector<HANDLE>& volHandles);
    static void IssueTrimNotification(HANDLE hDisk, ULONGLONG totalBytes, LogCallback onLog);
    static void ClearPartitionHeaders(HANDLE hDisk, ULONGLONG totalBytes, DWORD sectorSize, LogCallback onLog);
    static EraseStatus RunSimulationPass(
        const EraseConfig& config,
        const PassSpec& spec,
        int totalPasses,
        std::atomic<int>& cancelToken,
        ProgressCallback onProgress,
        LogCallback onLog
    );
    static EraseStatus RunHardwarePass(
        HANDLE hDisk,
        const EraseConfig& config,
        const PassSpec& spec,
        int totalPasses,
        std::atomic<int>& cancelToken,
        ProgressCallback onProgress,
        LogCallback onLog
    );
    static EraseStatus RunVerification(
        HANDLE hDisk,
        const EraseConfig& config,
        const PassSpec& lastPass,
        std::atomic<int>& cancelToken,
        ProgressCallback onProgress,
        LogCallback onLog,
        std::wstring& outVerifySummary
    );
};
