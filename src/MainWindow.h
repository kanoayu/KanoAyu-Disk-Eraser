#pragma once

#include "Common.h"
#include "DiskManager.h"
#include "EraserEngine.h"
#include "ConfigManager.h"
#include "WinpeBuilder.h"
#include "StampManager.h"

class MainWindow {
public:
    MainWindow();
    ~MainWindow();

    bool Create(HINSTANCE hInst, int nCmdShow);
    int MessageLoop();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void InitControls();
    void ApplyFonts();
    void RefreshDiskList();
    void RefreshUsbDriveList();
    void RefreshAdkStatus();
    void UpdateSelectedDiskDetails();
    void UpdateLogOutputControlsState();

    void OnStartEraseClicked();
    void OnCancelEraseClicked();
    void OnShowStampClicked();
    void OnOpenLastCertClicked();
    void OnOpenCertFolderClicked();
    void OnBrowseCertFolderClicked();
    void OnInstallAdkClicked();
    void OnBuildWinpeClicked();
    void OnRestartAsAdminClicked();

    void AppendLog(const std::wstring& line);
    void SaveUiToSettings();

private:
    HINSTANCE m_hInst = nullptr;
    HWND m_hwnd = nullptr;
    HFONT m_hFontNormal = nullptr;
    HFONT m_hFontBold = nullptr;
    HFONT m_hFontTitle = nullptr;
    HFONT m_hFontMono = nullptr;

    // Header / Status controls
    HWND m_lblEnvBadge = nullptr;
    HWND m_lblAdminStatus = nullptr;
    HWND m_btnRestartAdmin = nullptr;
    HWND m_chkSimulateWinpeEnv = nullptr;

    // Disk List controls
    HWND m_listDisks = nullptr;
    HWND m_btnRefreshDisks = nullptr;
    HWND m_chkUnlockInternal = nullptr;
    HWND m_lblSelectedDiskSummary = nullptr;

    // Erase Options controls
    HWND m_cmbStandard = nullptr;
    HWND m_lblStandardDesc = nullptr;
    HWND m_cmbVerify = nullptr;
    HWND m_cmbExecMode = nullptr;
    HWND m_cmbStampPolicy = nullptr;
    HWND m_edtOperator = nullptr;
    HWND m_edtOrganization = nullptr;
    HWND m_edtNotes = nullptr;
    HWND m_chkEnableLogOutput = nullptr;
    HWND m_edtCertDir = nullptr;
    HWND m_btnBrowseCertDir = nullptr;
    HWND m_btnOpenCertDir = nullptr;

    // Safety Confirmation & Execution controls
    HWND m_edtConfirmCode = nullptr;
    HWND m_btnStartErase = nullptr;
    HWND m_btnCancelErase = nullptr;
    HWND m_btnShowStamp = nullptr;
    HWND m_btnOpenLastCert = nullptr;

    // Progress controls
    HWND m_progOverall = nullptr;
    HWND m_progCurrentPass = nullptr;
    HWND m_lblProgressStatus = nullptr;

    // WinPE Builder controls
    HWND m_lblAdkStatus = nullptr;
    HWND m_cmbAdkChoice = nullptr;
    HWND m_btnInstallAdk = nullptr;
    HWND m_cmbWinpeArch = nullptr;
    HWND m_cmbWinpeTarget = nullptr;
    HWND m_cmbWinpeBootStyle = nullptr;
    HWND m_cmbWinpeUsbDrive = nullptr;
    HWND m_btnBuildWinpe = nullptr;

    // Audit Log console
    HWND m_edtLogConsole = nullptr;

    // State
    RuntimeEnv m_detectedEnv = RuntimeEnv::NormalWindows;
    PrivilegeLevel m_privLevel = PrivilegeLevel::StandardUser;
    AppSettings m_settings;
    std::vector<DiskInfo> m_disks;
    int m_selectedDiskVecIdx = -1;

    std::atomic<int> m_cancelToken{ 0 };
    std::atomic<int> m_isBusy{ 0 };
    std::thread m_workerThread;

    std::mutex m_uiMutex;
    EraseProgressInfo m_latestProgress;
    EraseResultReport m_lastReport;
    std::vector<std::wstring> m_pendingLogs;
};
