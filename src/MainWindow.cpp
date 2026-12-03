#include "MainWindow.h"
#include "CertificateGen.h"

namespace {
    constexpr UINT_PTR IDC_LIST_DISKS          = 1001;
    constexpr UINT_PTR IDC_BTN_REFRESH_DISKS   = 1002;
    constexpr UINT_PTR IDC_CHK_UNLOCK_INTERNAL = 1003;
    constexpr UINT_PTR IDC_CHK_SIM_WINPE       = 1004;
    constexpr UINT_PTR IDC_BTN_RESTART_ADMIN   = 1005;

    constexpr UINT_PTR IDC_CMB_STANDARD        = 1010;
    constexpr UINT_PTR IDC_CMB_VERIFY          = 1011;
    constexpr UINT_PTR IDC_CMB_EXEC_MODE       = 1012;
    constexpr UINT_PTR IDC_EDT_OPERATOR        = 1013;
    constexpr UINT_PTR IDC_EDT_ORGANIZATION    = 1014;
    constexpr UINT_PTR IDC_EDT_NOTES           = 1015;
    constexpr UINT_PTR IDC_EDT_CERT_DIR        = 1016;
    constexpr UINT_PTR IDC_BTN_BROWSE_CERT     = 1017;
    constexpr UINT_PTR IDC_BTN_OPEN_CERT_DIR   = 1018;
    constexpr UINT_PTR IDC_CMB_STAMP_POLICY    = 1019;
    constexpr UINT_PTR IDC_CHK_ENABLE_LOG      = 1025;

    constexpr UINT_PTR IDC_EDT_CONFIRM_CODE    = 1020;
    constexpr UINT_PTR IDC_BTN_START_ERASE     = 1021;
    constexpr UINT_PTR IDC_BTN_CANCEL_ERASE    = 1022;
    constexpr UINT_PTR IDC_BTN_OPEN_LAST_CERT  = 1023;
    constexpr UINT_PTR IDC_BTN_SHOW_STAMP      = 1024;

    constexpr UINT_PTR IDC_CMB_ADK_CHOICE      = 1029;
    constexpr UINT_PTR IDC_BTN_INSTALL_ADK     = 1030;
    constexpr UINT_PTR IDC_CMB_WINPE_TARGET    = 1031;
    constexpr UINT_PTR IDC_CMB_WINPE_USB       = 1032;
    constexpr UINT_PTR IDC_BTN_BUILD_WINPE     = 1033;
    constexpr UINT_PTR IDC_CMB_WINPE_BOOT      = 1034;
    constexpr UINT_PTR IDC_CMB_WINPE_ARCH      = 1035;

    constexpr UINT WM_APP_PROGRESS        = WM_APP + 10;
    constexpr UINT WM_APP_LOG             = WM_APP + 11;
    constexpr UINT WM_APP_ERASE_DONE      = WM_APP + 12;
    constexpr UINT WM_APP_WINPE_DONE      = WM_APP + 13;
}

MainWindow::MainWindow() = default;

MainWindow::~MainWindow()
{
    m_cancelToken.store(1);
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    if (m_hFontNormal) DeleteObject(m_hFontNormal);
    if (m_hFontBold) DeleteObject(m_hFontBold);
    if (m_hFontTitle) DeleteObject(m_hFontTitle);
    if (m_hFontMono) DeleteObject(m_hFontMono);
}

bool MainWindow::Create(HINSTANCE hInst, int nCmdShow)
{
    EnsureJapaneseFontsLoaded();

    m_hInst = hInst;
    m_detectedEnv = DiskManager::DetectRuntimeEnv();
    m_privLevel = DiskManager::CheckPrivilegeLevel();
    m_settings = ConfigManager::LoadSettings();

    INITCOMMONCONTROLSEX icex = {};
    icex.dwSize = sizeof(icex);
    icex.dwICC = ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icex);

    const wchar_t* className = L"KanoAyuDiskEraserWndClass";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWindow::WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(nullptr, IDI_SHIELD);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = className;
    wc.hIconSm = LoadIconW(nullptr, IDI_SHIELD);

    RegisterClassExW(&wc);

    std::wstring wndTitle = std::wstring(APP_NAME) + L" v" + APP_VERSION +
        L" - Enterprise HDD/SSD Sanitization, Erasure Stamp & x86/x64 Hybrid WinPE Suite";

    m_hwnd = CreateWindowExW(
        0,
        className,
        wndTitle.c_str(),
        WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME,
        CW_USEDEFAULT, CW_USEDEFAULT,
        1155, 865,
        nullptr,
        nullptr,
        hInst,
        this
    );

    if (!m_hwnd) {
        return false;
    }

    ShowWindow(m_hwnd, nCmdShow);
    UpdateWindow(m_hwnd);
    return true;
}

int MainWindow::MessageLoop()
{
    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(m_hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(msg, wParam, lParam);
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void MainWindow::InitControls()
{
    const wchar_t* jpFontFace = SelectBestJapaneseUiFontName();

    m_hFontNormal = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFontFace);

    m_hFontBold = CreateFontW(15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFontFace);

    m_hFontTitle = CreateFontW(20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, jpFontFace);

    m_hFontMono = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        FIXED_PITCH | FF_MODERN, L"MS Gothic");

    // Top Header Banner
    HWND lblTitle = CreateWindowExW(0, L"STATIC",
        L"KanoAyu Disk Eraser  |  NIST SP 800-88 Rev.1 / DoD完全消去・証明スタンプ・x86/x64日本語WinPEスイート",
        WS_CHILD | WS_VISIBLE, 16, 12, 920, 26, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(lblTitle, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontTitle), TRUE);

    m_lblEnvBadge = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE, 16, 40, 480, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_lblAdminStatus = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE, 505, 40, 260, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_btnRestartAdmin = CreateWindowExW(0, L"BUTTON", L"管理者権限で再起動",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 770, 35, 145, 26,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_RESTART_ADMIN), m_hInst, nullptr);

    m_chkSimulateWinpeEnv = CreateWindowExW(0, L"BUTTON", L"WinPE環境認識シミュレーション",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 925, 37, 195, 22,
        m_hwnd, reinterpret_cast<HMENU>(IDC_CHK_SIM_WINPE), m_hInst, nullptr);

    // 1. Target Disk List Section
    HWND grpDisks = CreateWindowExW(0, L"BUTTON",
        L"1. 対象物理ディスク選択 (OSシステムドライブ保護ロック ＆ NVMe/SSD自動識別)",
        WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 14, 68, 1110, 206, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(grpDisks, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);

    m_listDisks = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        26, 92, 1086, 134, m_hwnd, reinterpret_cast<HMENU>(IDC_LIST_DISKS), m_hInst, nullptr);

    ListView_SetExtendedListViewStyle(m_listDisks, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    const struct { const wchar_t* title; int width; } cols[] = {
        { L"Disk #", 68 },
        { L"モデル名 (Model)", 215 },
        { L"シリアル番号 (S/N)", 140 },
        { L"種別 (Media)", 140 },
        { L"バス", 65 },
        { L"容量", 90 },
        { L"ドライブ", 95 },
        { L"安全保護ステータス (Safety Lock)", 255 }
    };

    for (int i = 0; i < 8; ++i) {
        LVCOLUMNW lvc = {};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        lvc.pszText = const_cast<wchar_t*>(cols[i].title);
        lvc.cx = cols[i].width;
        lvc.iSubItem = i;
        ListView_InsertColumn(m_listDisks, i, &lvc);
    }

    m_btnRefreshDisks = CreateWindowExW(0, L"BUTTON", L"ディスク一覧を再スキャン",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 26, 234, 175, 30,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_REFRESH_DISKS), m_hInst, nullptr);

    m_chkUnlockInternal = CreateWindowExW(0, L"BUTTON",
        L"非ブート内蔵セカンダリディスクのロックを解除 (C:ドライブは常時絶対保護)",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 212, 238, 455, 24,
        m_hwnd, reinterpret_cast<HMENU>(IDC_CHK_UNLOCK_INTERNAL), m_hInst, nullptr);

    m_lblSelectedDiskSummary = CreateWindowExW(0, L"STATIC", L"対象ディスクを選択してください。",
        WS_CHILD | WS_VISIBLE, 675, 239, 435, 22, m_hwnd, nullptr, m_hInst, nullptr);

    // 2. Sanitization Options & Certificate Metadata (Left Column)
    HWND grpOptions = CreateWindowExW(0, L"BUTTON",
        L"2. 消去規格 (NIST 800-88 / DoD) ＆ 消去後の実機レポート画面切替・ログ保存先設定",
        WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 14, 282, 650, 268, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(grpOptions, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);

    CreateWindowExW(0, L"STATIC", L"消去方式 (Standard):", WS_CHILD | WS_VISIBLE,
        28, 306, 135, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbStandard = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        168, 302, 480, 260, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_STANDARD), m_hInst, nullptr);

    for (int i = 0; i <= 7; ++i) {
        std::wstring name = GetEraseStandardName(static_cast<EraseStandard>(i));
        SendMessageW(m_cmbStandard, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
    }
    SendMessageW(m_cmbStandard, CB_SETCURSEL, static_cast<WPARAM>(m_settings.defaultStandard), 0);

    m_lblStandardDesc = CreateWindowExW(0, L"STATIC",
        GetEraseStandardDesc(m_settings.defaultStandard).c_str(),
        WS_CHILD | WS_VISIBLE, 168, 329, 480, 32, m_hwnd, nullptr, m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC", L"ベリファイ検証:", WS_CHILD | WS_VISIBLE,
        28, 365, 135, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbVerify = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        168, 361, 230, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_VERIFY), m_hInst, nullptr);
    SendMessageW(m_cmbVerify, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"検証なし (Skip Verify)"));
    SendMessageW(m_cmbVerify, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"クイック検証 (Quick Sample Verify)"));
    SendMessageW(m_cmbVerify, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全領域検証 (Full Surface Verify)"));
    SendMessageW(m_cmbVerify, CB_SETCURSEL, static_cast<WPARAM>(m_settings.defaultVerify), 0);

    CreateWindowExW(0, L"STATIC", L"動作モード:", WS_CHILD | WS_VISIBLE,
        408, 365, 75, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbExecMode = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        482, 361, 166, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_EXEC_MODE), m_hInst, nullptr);
    SendMessageW(m_cmbExecMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"安全シミュレーション(DryRun)"));
    SendMessageW(m_cmbExecMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"実機物理セクタ完全消去"));
    SendMessageW(m_cmbExecMode, CB_SETCURSEL, static_cast<WPARAM>(m_settings.defaultExecMode), 0);

    CreateWindowExW(0, L"STATIC", L"消去後のディスク状態:", WS_CHILD | WS_VISIBLE,
        28, 394, 138, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbStampPolicy = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        168, 390, 480, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_STAMP_POLICY), m_hInst, nullptr);
    SendMessageW(m_cmbStampPolicy, CB_ADDSTRING, 0,
        reinterpret_cast<LPARAM>(L"[実機レポート画面を有効] 消去後にブータブルレポート画面を記録 (BIOS/UEFI起動で表示)"));
    SendMessageW(m_cmbStampPolicy, CB_ADDSTRING, 0,
        reinterpret_cast<LPARAM>(L"[完全消去状態(スタンプなし)] 通常通りディスクを完全消去した状態にする (全セクタ0x00)"));
    SendMessageW(m_cmbStampPolicy, CB_SETCURSEL,
        (m_settings.defaultStampPolicy == DiskStampPolicy::SkipErasureStamp) ? 1 : 0, 0);

    CreateWindowExW(0, L"STATIC", L"作業担当者名:", WS_CHILD | WS_VISIBLE,
        28, 423, 135, 20, m_hwnd, nullptr, m_hInst, nullptr);
    m_edtOperator = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", m_settings.operatorName.c_str(),
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 168, 419, 190, 24,
        m_hwnd, reinterpret_cast<HMENU>(IDC_EDT_OPERATOR), m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC", L"組織・部署名:", WS_CHILD | WS_VISIBLE,
        370, 423, 90, 20, m_hwnd, nullptr, m_hInst, nullptr);
    m_edtOrganization = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", m_settings.organizationName.c_str(),
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 462, 419, 186, 24,
        m_hwnd, reinterpret_cast<HMENU>(IDC_EDT_ORGANIZATION), m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC", L"証明書備考 (Notes):", WS_CHILD | WS_VISIBLE,
        28, 451, 135, 20, m_hwnd, nullptr, m_hInst, nullptr);
    m_edtNotes = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"社内PC・ストレージ廃棄/再利用前サニタイズ処理 (NIST SP 800-88 Rev.1)",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 168, 447, 480, 24,
        m_hwnd, reinterpret_cast<HMENU>(IDC_EDT_NOTES), m_hInst, nullptr);

    m_chkEnableLogOutput = CreateWindowExW(0, L"BUTTON",
        L"証明書・監査ログファイル作成を有効にする (ISO/CD・DVD起動時はUSBメモリ等の保存先を指定可能)",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 478, 620, 22,
        m_hwnd, reinterpret_cast<HMENU>(IDC_CHK_ENABLE_LOG), m_hInst, nullptr);
    SendMessageW(m_chkEnableLogOutput, BM_SETCHECK,
        (m_settings.defaultLogPolicy == LogOutputPolicy::EnableFileLogs) ? BST_CHECKED : BST_UNCHECKED, 0);

    CreateWindowExW(0, L"STATIC", L"ログ・証明書保存先:", WS_CHILD | WS_VISIBLE,
        28, 507, 135, 20, m_hwnd, nullptr, m_hInst, nullptr);
    m_edtCertDir = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", m_settings.defaultCertDir.c_str(),
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 168, 503, 305, 24,
        m_hwnd, reinterpret_cast<HMENU>(IDC_EDT_CERT_DIR), m_hInst, nullptr);

    m_btnBrowseCertDir = CreateWindowExW(0, L"BUTTON", L"保存先指定...",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 479, 502, 95, 26,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_BROWSE_CERT), m_hInst, nullptr);

    m_btnOpenCertDir = CreateWindowExW(0, L"BUTTON", L"開く",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 578, 502, 70, 26,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_OPEN_CERT_DIR), m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC",
        L"※完了時に実機消去＆ハードウェアレポート画面を表示します (画面上から別ドライブへのログ保存・スタンプ切替も可能)。",
        WS_CHILD | WS_VISIBLE, 28, 531, 622, 18, m_hwnd, nullptr, m_hInst, nullptr);

    // 3. WinPE Bootable USB / ISO Creator Section (Right Column)
    HWND grpWinpe = CreateWindowExW(0, L"BUTTON",
        L"3. 日本語WinPE起動メディア作成 (x86 32bit / x64 64bit・CSM/UEFI両対応)",
        WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 674, 282, 450, 268, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(grpWinpe, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);

    m_lblAdkStatus = CreateWindowExW(0, L"STATIC", L"Windows ADK 状態: 確認中...",
        WS_CHILD | WS_VISIBLE, 688, 304, 424, 20, m_hwnd, nullptr, m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC", L"ADK 任意取得:", WS_CHILD | WS_VISIBLE,
        688, 328, 95, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbAdkChoice = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        786, 324, 324, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_ADK_CHOICE), m_hInst, nullptr);
    SendMessageW(m_cmbAdkChoice, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Win10 ADK + PE Add-on (x86 32bit/x64・CSM最適)"));
    SendMessageW(m_cmbAdkChoice, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Win11 ADK + PE Add-on (x64 最新環境向け)"));
    SendMessageW(m_cmbAdkChoice, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Win10/Win11 ADK 公式インストーラーのみDL保存"));
    SendMessageW(m_cmbAdkChoice, CB_SETCURSEL, 0, 0);

    m_btnInstallAdk = CreateWindowExW(0, L"BUTTON",
        L"選択した ADK + WinPE Add-on を任意ダウンロード / 導入",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 688, 352, 422, 26,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_INSTALL_ADK), m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC", L"対象アーキテクチャ:", WS_CHILD | WS_VISIBLE,
        688, 386, 110, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbWinpeArch = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        800, 382, 310, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_WINPE_ARCH), m_hInst, nullptr);
    SendMessageW(m_cmbWinpeArch, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"x64 (64-bit PC用 - 日本語フォント&ロケール組込)"));
    SendMessageW(m_cmbWinpeArch, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"x86 (32-bit 旧型PC用 - Win10 PEベース・日本語組込)"));
    SendMessageW(m_cmbWinpeArch, CB_SETCURSEL, 0, 0);

    CreateWindowExW(0, L"STATIC", L"出力メディア:", WS_CHILD | WS_VISIBLE,
        688, 414, 95, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbWinpeTarget = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        800, 410, 310, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_WINPE_TARGET), m_hInst, nullptr);
    SendMessageW(m_cmbWinpeTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"起動用 WinPE USBメモリ直接作成 (/UFD)"));
    SendMessageW(m_cmbWinpeTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"起動用 WinPE ISOイメージ出力 (.iso)"));
    SendMessageW(m_cmbWinpeTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WinPE メディアフォルダ出力 (手動コピー用)"));
    SendMessageW(m_cmbWinpeTarget, CB_SETCURSEL, 1, 0);

    CreateWindowExW(0, L"STATIC", L"ブート方式:", WS_CHILD | WS_VISIBLE,
        688, 442, 95, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbWinpeBootStyle = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        800, 438, 310, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_WINPE_BOOT), m_hInst, nullptr);
    SendMessageW(m_cmbWinpeBootStyle, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"UEFI + CSM (Legacy BIOS) ハイブリッド両対応"));
    SendMessageW(m_cmbWinpeBootStyle, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"UEFI ネイティブブートのみ"));
    SendMessageW(m_cmbWinpeBootStyle, CB_SETCURSEL, 0, 0);

    CreateWindowExW(0, L"STATIC", L"対象USBドライブ:", WS_CHILD | WS_VISIBLE,
        688, 470, 110, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_cmbWinpeUsbDrive = CreateWindowExW(0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        800, 466, 310, 120, m_hwnd, reinterpret_cast<HMENU>(IDC_CMB_WINPE_USB), m_hInst, nullptr);

    m_btnBuildWinpe = CreateWindowExW(0, L"BUTTON",
        L"日本語対応・即時起動 WinPE メディア (x86 / x64) を作成",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 688, 502, 422, 36,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_BUILD_WINPE), m_hInst, nullptr);

    // 4. Execution & Progress & Audit Log Section
    HWND grpExec = CreateWindowExW(0, L"BUTTON",
        L"4. 消去実行インターロック ＆ 消去証明スタンプ表示・リアルタイム進捗コンソール",
        WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 14, 558, 1110, 250, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(grpExec, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);

    CreateWindowExW(0, L"STATIC", L"確認コード(「ERASE」):",
        WS_CHILD | WS_VISIBLE, 26, 586, 150, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_edtConfirmCode = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"ERASE",
        WS_CHILD | WS_VISIBLE | ES_UPPERCASE | ES_AUTOHSCROLL, 178, 582, 78, 26,
        m_hwnd, reinterpret_cast<HMENU>(IDC_EDT_CONFIRM_CODE), m_hInst, nullptr);

    m_btnStartErase = CreateWindowExW(0, L"BUTTON", L"選択ディスクの完全消去を開始",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 266, 579, 240, 32,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_START_ERASE), m_hInst, nullptr);

    m_btnCancelErase = CreateWindowExW(0, L"BUTTON", L"緊急停止 (Abort)",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_DISABLED, 514, 579, 130, 32,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_CANCEL_ERASE), m_hInst, nullptr);

    m_btnShowStamp = CreateWindowExW(0, L"BUTTON", L"★ 実機消去＆HWレポート画面 (スタンプ切替)",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 652, 579, 265, 32,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_SHOW_STAMP), m_hInst, nullptr);

    m_btnOpenLastCert = CreateWindowExW(0, L"BUTTON", L"HTML消去証明書を開く",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 925, 579, 182, 32,
        m_hwnd, reinterpret_cast<HMENU>(IDC_BTN_OPEN_LAST_CERT), m_hInst, nullptr);

    CreateWindowExW(0, L"STATIC", L"現在パス進捗:", WS_CHILD | WS_VISIBLE,
        28, 620, 95, 20, m_hwnd, nullptr, m_hInst, nullptr);
    m_progCurrentPass = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 125, 618, 410, 20, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(m_progCurrentPass, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

    CreateWindowExW(0, L"STATIC", L"全体進捗:", WS_CHILD | WS_VISIBLE,
        550, 620, 70, 20, m_hwnd, nullptr, m_hInst, nullptr);
    m_progOverall = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 622, 618, 486, 20, m_hwnd, nullptr, m_hInst, nullptr);
    SendMessageW(m_progOverall, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

    m_lblProgressStatus = CreateWindowExW(0, L"STATIC",
        L"待機中 (Ready) - 消去対象ディスクとアルゴリズムを選択してください。",
        WS_CHILD | WS_VISIBLE, 28, 644, 1080, 20, m_hwnd, nullptr, m_hInst, nullptr);

    m_edtLogConsole = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        28, 668, 1080, 128, m_hwnd, nullptr, m_hInst, nullptr);

    ApplyFonts();
    UpdateLogOutputControlsState();
    RefreshAdkStatus();
    RefreshUsbDriveList();
    RefreshDiskList();

    AppendLog(L"KanoAyu Disk Eraser v" + std::wstring(APP_VERSION) + L" が起動しました。");
    AppendLog(L"対応機能: 実機ブータブルレポートスタンプ(BIOS/UEFI両対応)＆完全消去(0x00)切替、ISO/CD起動向けログ保存先指定、x86/x64日本語WinPE。");
}

void MainWindow::ApplyFonts()
{
    HWND children = GetWindow(m_hwnd, GW_CHILD);
    while (children) {
        if (children != m_edtLogConsole) {
            SendMessageW(children, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontNormal), TRUE);
        }
        children = GetWindow(children, GW_HWNDNEXT);
    }

    SendMessageW(m_btnStartErase, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);
    SendMessageW(m_btnShowStamp, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);
    SendMessageW(m_btnBuildWinpe, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);
    SendMessageW(m_lblEnvBadge, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold), TRUE);
    SendMessageW(m_edtLogConsole, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontMono), TRUE);
}

void MainWindow::RefreshAdkStatus()
{
    AdkInstallState state = WinpeBuilder::DetectAdkState();
    bool hasX86 = WinpeBuilder::HasX86WinpeSupport();

    if (state == AdkInstallState::BothInstalled) {
        if (hasX86) {
            SetWindowTextW(m_lblAdkStatus, L"ADK状態: [OK] x64 + x86(32bit Win10 PE) + 日本語ロケール 完全対応");
        } else {
            SetWindowTextW(m_lblAdkStatus, L"ADK状態: [OK] x64 導入済 (x86 32bitは下のWin10 ADK導入で追加可)");
        }
    } else if (state == AdkInstallState::AdkOnlyInstalled) {
        SetWindowTextW(m_lblAdkStatus, L"ADK状態: [要追加] WinPE Add-on が未導入です");
    } else {
        SetWindowTextW(m_lblAdkStatus, L"ADK状態: [未導入] 下のボタンから任意ダウンロード・導入可能");
    }
}

void MainWindow::RefreshUsbDriveList()
{
    SendMessageW(m_cmbWinpeUsbDrive, CB_RESETCONTENT, 0, 0);
    auto usbList = DiskManager::EnumerateRemovableUsbDrives();
    if (usbList.empty()) {
        SendMessageW(m_cmbWinpeUsbDrive, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(リムーバブルUSB未検出 - ISO出力推奨)"));
        SendMessageW(m_cmbWinpeUsbDrive, CB_SETCURSEL, 0, 0);
        return;
    }

    for (const auto& item : usbList) {
        SendMessageW(m_cmbWinpeUsbDrive, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
    }
    SendMessageW(m_cmbWinpeUsbDrive, CB_SETCURSEL, 0, 0);
}

void MainWindow::RefreshDiskList()
{
    bool simWinpe = (SendMessageW(m_chkSimulateWinpeEnv, BM_GETCHECK, 0, 0) == BST_CHECKED);
    RuntimeEnv activeEnv = simWinpe ? RuntimeEnv::WinPE : m_detectedEnv;

    if (activeEnv == RuntimeEnv::WinPE) {
        SetWindowTextW(m_lblEnvBadge, L"稼働環境: [WinPE スタンドアロンモード] 内蔵SSD/HDDの完全消去が可能");
    } else {
        SetWindowTextW(m_lblEnvBadge, L"稼働環境: [通常 Windows OS モード] 外部USB/リムーバブル消去 ＆ WinPE作成");
    }

    if (m_privLevel == PrivilegeLevel::Administrator) {
        SetWindowTextW(m_lblAdminStatus, L"権限状態: [管理者権限 (Administrator)]");
        EnableWindow(m_btnRestartAdmin, FALSE);
    } else {
        SetWindowTextW(m_lblAdminStatus, L"権限状態: [標準ユーザー (実機消去は要昇格)]");
        EnableWindow(m_btnRestartAdmin, TRUE);
    }

    bool unlockInternal = (SendMessageW(m_chkUnlockInternal, BM_GETCHECK, 0, 0) == BST_CHECKED);
    InternalDiskLockOverride lockMode = unlockInternal
        ? InternalDiskLockOverride::AllowNonBootInternal
        : InternalDiskLockOverride::StrictLockInternal;

    m_disks = DiskManager::EnumerateDisks(activeEnv, lockMode);

    if (simWinpe) {
        for (auto& d : m_disks) {
            bool hasC = (d.mountedVolumes.find(L"C:") != std::wstring::npos);
            if (hasC) {
                d.safetyReason = L"[WinPEシミュレーション] 実WinPE起動時は消去可能 (現在はWindows稼働中のためSimulationのみ許可)";
            }
        }
    }

    ListView_DeleteAllItems(m_listDisks);

    for (size_t i = 0; i < m_disks.size(); ++i) {
        const auto& d = m_disks[i];
        wchar_t diskNumStr[32] = {};
        swprintf_s(diskNumStr, L"Disk %d", d.diskIndex);

        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT | LVIF_PARAM;
        lvi.iItem = static_cast<int>(i);
        lvi.iSubItem = 0;
        lvi.pszText = diskNumStr;
        lvi.lParam = static_cast<LPARAM>(i);
        ListView_InsertItem(m_listDisks, &lvi);

        std::wstring mediaStr = GetMediaKindText(d.mediaKind);
        std::wstring busStr = GetBusKindText(d.busKind);
        std::wstring capStr = FormatBytes(d.totalBytes);
        std::wstring safeStr = GetSafetyStateText(d.safetyState);

        ListView_SetItemText(m_listDisks, static_cast<int>(i), 1, const_cast<wchar_t*>(d.modelName.c_str()));
        ListView_SetItemText(m_listDisks, static_cast<int>(i), 2, const_cast<wchar_t*>(d.serialNumber.c_str()));
        ListView_SetItemText(m_listDisks, static_cast<int>(i), 3, const_cast<wchar_t*>(mediaStr.c_str()));
        ListView_SetItemText(m_listDisks, static_cast<int>(i), 4, const_cast<wchar_t*>(busStr.c_str()));
        ListView_SetItemText(m_listDisks, static_cast<int>(i), 5, const_cast<wchar_t*>(capStr.c_str()));
        ListView_SetItemText(m_listDisks, static_cast<int>(i), 6, const_cast<wchar_t*>(d.mountedVolumes.c_str()));
        ListView_SetItemText(m_listDisks, static_cast<int>(i), 7, const_cast<wchar_t*>(safeStr.c_str()));
    }

    if (!m_disks.empty()) {
        ListView_SetItemState(m_listDisks, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        m_selectedDiskVecIdx = 0;
    } else {
        m_selectedDiskVecIdx = -1;
    }

    UpdateSelectedDiskDetails();
    RefreshUsbDriveList();
}

void MainWindow::UpdateSelectedDiskDetails()
{
    int sel = ListView_GetNextItem(m_listDisks, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= static_cast<int>(m_disks.size())) {
        m_selectedDiskVecIdx = -1;
        SetWindowTextW(m_lblSelectedDiskSummary, L"ディスクが選択されていません。");
        return;
    }

    m_selectedDiskVecIdx = sel;
    const auto& d = m_disks[sel];

    std::wstring recTag = (d.mediaKind == MediaKind::NVMeSSD || d.mediaKind == MediaKind::SSD)
        ? L" [推奨: NIST 800-88 Rev.1 Purge]"
        : L" [推奨: NIST 800-88 / DoD]";

    std::wstring summary = L"選択: Disk " + std::to_wstring(d.diskIndex) + L" (" + d.modelName + L")" + recTag;
    SetWindowTextW(m_lblSelectedDiskSummary, summary.c_str());
}

void MainWindow::AppendLog(const std::wstring& line)
{
    std::wstring timestamp = CertificateGen::GetCurrentIsoTimestamp();
    std::wstring fullLine = L"[" + timestamp + L"] " + line + L"\r\n";

    int len = GetWindowTextLengthW(m_edtLogConsole);
    SendMessageW(m_edtLogConsole, EM_SETSEL, len, len);
    SendMessageW(m_edtLogConsole, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(fullLine.c_str()));
}

void MainWindow::UpdateLogOutputControlsState()
{
    bool enableLogs = (SendMessageW(m_chkEnableLogOutput, BM_GETCHECK, 0, 0) == BST_CHECKED);
    EnableWindow(m_edtCertDir, enableLogs);
    EnableWindow(m_btnBrowseCertDir, enableLogs);
    EnableWindow(m_btnOpenCertDir, enableLogs);
}

void MainWindow::SaveUiToSettings()
{
    wchar_t buf[MAX_PATH] = {};
    GetWindowTextW(m_edtOperator, buf, MAX_PATH);
    m_settings.operatorName = buf;

    GetWindowTextW(m_edtOrganization, buf, MAX_PATH);
    m_settings.organizationName = buf;

    GetWindowTextW(m_edtCertDir, buf, MAX_PATH);
    m_settings.defaultCertDir = buf;

    int stdIdx = static_cast<int>(SendMessageW(m_cmbStandard, CB_GETCURSEL, 0, 0));
    if (stdIdx >= 0 && stdIdx <= 7) {
        m_settings.defaultStandard = static_cast<EraseStandard>(stdIdx);
    }

    int verIdx = static_cast<int>(SendMessageW(m_cmbVerify, CB_GETCURSEL, 0, 0));
    if (verIdx >= 0 && verIdx <= 2) {
        m_settings.defaultVerify = static_cast<VerifyPolicy>(verIdx);
    }

    int modeIdx = static_cast<int>(SendMessageW(m_cmbExecMode, CB_GETCURSEL, 0, 0));
    m_settings.defaultExecMode = (modeIdx == 1) ? ExecutionMode::RealHardwareWrite : ExecutionMode::SimulationDryRun;

    int stampIdx = static_cast<int>(SendMessageW(m_cmbStampPolicy, CB_GETCURSEL, 0, 0));
    m_settings.defaultStampPolicy = (stampIdx == 1)
        ? DiskStampPolicy::SkipErasureStamp
        : DiskStampPolicy::WriteErasureStamp;

    bool enableLogs = (SendMessageW(m_chkEnableLogOutput, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_settings.defaultLogPolicy = enableLogs
        ? LogOutputPolicy::EnableFileLogs
        : LogOutputPolicy::DisableFileLogs;

    ConfigManager::SaveSettings(m_settings);
}

void MainWindow::OnStartEraseClicked()
{
    if (m_isBusy.load() != 0) {
        MessageBoxW(m_hwnd, L"現在別の処理が実行中です。", APP_NAME, MB_ICONWARNING);
        return;
    }

    if (m_selectedDiskVecIdx < 0 || m_selectedDiskVecIdx >= static_cast<int>(m_disks.size())) {
        MessageBoxW(m_hwnd, L"消去対象のディスクを一覧から選択してください。", APP_NAME, MB_ICONWARNING);
        return;
    }

    SaveUiToSettings();

    const DiskInfo& target = m_disks[m_selectedDiskVecIdx];
    int modeIdx = static_cast<int>(SendMessageW(m_cmbExecMode, CB_GETCURSEL, 0, 0));
    ExecutionMode execMode = (modeIdx == 1) ? ExecutionMode::RealHardwareWrite : ExecutionMode::SimulationDryRun;

    bool hasCDrive = (target.mountedVolumes.find(L"C:") != std::wstring::npos) ||
                     (target.mountedVolumes.find(L"c:") != std::wstring::npos);

    if (execMode == ExecutionMode::RealHardwareWrite) {
        if (m_detectedEnv == RuntimeEnv::NormalWindows && hasCDrive) {
            MessageBoxW(
                m_hwnd,
                L"【絶対安全保護ロック】\n"
                L"選択されたディスクには現在稼働中の Windows OS (C:ドライブ) が含まれています！\n"
                L"Windows上から自身のOS起動ディスクを実機消去することはハードウェア保護により禁止されています。\n\n"
                L"・動作や消去証明スタンプ・証明書発行のテストを行う場合は「動作モード」を『安全シミュレーション(DryRun)』にしてください。\n"
                L"・このPCの内蔵OSディスクを本当に完全消去する場合は、右側のパネルで『WinPE起動メディア』を作成し、USB/ISOから起動して消去してください。",
                L"KanoAyu Safety Guard - OS起動ディスク保護",
                MB_ICONSTOP | MB_OK
            );
            return;
        }

        if (target.safetyState != SafetyState::SafeToErase &&
            target.safetyState != SafetyState::UnlockedInternalSecondary) {
            std::wstring lockMsg = L"【安全保護ロック中】\n" + target.safetyReason +
                L"\n\n※テスト実行したい場合は動作モードを『安全シミュレーション(DryRun)』に切り替えてください。";
            MessageBoxW(m_hwnd, lockMsg.c_str(), L"KanoAyu Safety Guard", MB_ICONWARNING | MB_OK);
            return;
        }

        if (m_privLevel != PrivilegeLevel::Administrator) {
            MessageBoxW(
                m_hwnd,
                L"実機物理セクタ消去を行うには管理者権限が必要です。\n右上の「管理者権限で再起動」ボタンを押してください。",
                APP_NAME,
                MB_ICONWARNING | MB_OK
            );
            return;
        }
    }

    wchar_t codeBuf[64] = {};
    GetWindowTextW(m_edtConfirmCode, codeBuf, 64);
    if (_wcsicmp(codeBuf, L"ERASE") != 0) {
        MessageBoxW(
            m_hwnd,
            L"安全確認コード欄に「ERASE」と入力してください。\n誤操作防止のためのインターロック機構です。",
            L"確認コード未入力",
            MB_ICONWARNING | MB_OK
        );
        return;
    }

    EraseConfig cfg;
    cfg.targetDisk = target;
    cfg.standard = m_settings.defaultStandard;
    cfg.verifyPolicy = m_settings.defaultVerify;
    cfg.execMode = execMode;
    cfg.stampPolicy = m_settings.defaultStampPolicy;
    cfg.logPolicy = m_settings.defaultLogPolicy;
    cfg.operatorName = m_settings.operatorName;
    cfg.organizationName = m_settings.organizationName;
    cfg.outputDirectory = m_settings.defaultCertDir;

    wchar_t notesBuf[512] = {};
    GetWindowTextW(m_edtNotes, notesBuf, 512);
    cfg.notes = notesBuf;

    if (cfg.logPolicy == LogOutputPolicy::EnableFileLogs) {
        std::wstring volWarnReason;
        if (StampManager::IsPathOnVolatileOrReadOnlyMedia(cfg.outputDirectory, volWarnReason)) {
            std::wstring askMsg = L"【ログ・証明書の保存先確認 (ISO/CD・DVD / WinPE起動サポート)】\n"
                L"現在の保存先: " + cfg.outputDirectory + L"\n"
                L"理由: " + volWarnReason + L"\n\n"
                L"・[はい (Yes)]   : 今すぐ書き込み可能な保存先 (USBメモリ等) を指定する\n"
                L"・[いいえ (No)]  : このまま続行する (消去完了後のレポート画面からも別ドライブへ保存可能)\n"
                L"・[キャンセル]   : 消去を中止する";
            int ans = MessageBoxW(m_hwnd, askMsg.c_str(), L"ログ保存先の確認", MB_ICONQUESTION | MB_YESNOCANCEL);
            if (ans == IDCANCEL) {
                return;
            }
            if (ans == IDYES) {
                std::wstring chosen = StampManager::SelectWritableFolderDialog(m_hwnd, cfg.outputDirectory);
                if (chosen.empty()) {
                    return;
                }
                SetWindowTextW(m_edtCertDir, chosen.c_str());
                SaveUiToSettings();
                cfg.outputDirectory = chosen;
            }
        }
    }

    std::wstring stampPolicyDesc = (cfg.stampPolicy == DiskStampPolicy::WriteErasureStamp)
        ? L"実機起動レポート画面 (BIOS/UEFIブータブルスタンプ) を記録"
        : L"通常通りディスクを完全消去した状態 (全セクタ0x00・スタンプなし)";

    std::wstring logPolicyDesc = (cfg.logPolicy == LogOutputPolicy::EnableFileLogs)
        ? (L"有効 (保存先: " + cfg.outputDirectory + L")")
        : L"無効 (画面レポート表示のみ)";

    std::wstring confirmPrompt = L"以下の内容でデータ消去プロセスを開始します。よろしいですか？\n\n"
        L"・対象ディスク   : Disk " + std::to_wstring(target.diskIndex) + L" (" + target.modelName + L")\n"
        L"・容量 / ドライブ: " + FormatBytes(target.totalBytes) + L" / " + target.mountedVolumes + L"\n"
        L"・消去規格       : " + GetEraseStandardName(cfg.standard) + L"\n"
        L"・消去後の状態   : " + stampPolicyDesc + L"\n"
        L"・ログ/証明書保存: " + logPolicyDesc + L"\n"
        L"・実行モード     : " + ((execMode == ExecutionMode::SimulationDryRun)
            ? L"【安全シミュレーション(DryRun) - 実データは消えません】"
            : L"【警告: 実機物理セクタ完全消去 - データは永久に復元できません！】");

    UINT mbFlags = (execMode == ExecutionMode::SimulationDryRun)
        ? (MB_ICONQUESTION | MB_YESNO)
        : (MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);

    if (MessageBoxW(m_hwnd, confirmPrompt.c_str(), L"最終確認 - KanoAyu Disk Eraser", mbFlags) != IDYES) {
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_cancelToken.store(0);
    m_isBusy.store(1);
    EnableWindow(m_btnStartErase, FALSE);
    EnableWindow(m_btnCancelErase, TRUE);
    SendMessageW(m_progCurrentPass, PBM_SETPOS, 0, 0);
    SendMessageW(m_progOverall, PBM_SETPOS, 0, 0);

    RuntimeEnv envForReport = m_detectedEnv;

    m_workerThread = std::thread([this, cfg, envForReport]() {
        EraseResultReport rep = EraserEngine::ExecuteErase(
            cfg,
            envForReport,
            m_cancelToken,
            [this](const EraseProgressInfo& prog) {
                {
                    std::lock_guard<std::mutex> lock(m_uiMutex);
                    m_latestProgress = prog;
                }
                PostMessageW(m_hwnd, WM_APP_PROGRESS, 0, 0);
            },
            [this](const std::wstring& logLine) {
                {
                    std::lock_guard<std::mutex> lock(m_uiMutex);
                    m_pendingLogs.push_back(logLine);
                }
                PostMessageW(m_hwnd, WM_APP_LOG, 0, 0);
            }
        );

        {
            std::lock_guard<std::mutex> lock(m_uiMutex);
            m_lastReport = rep;
        }
        PostMessageW(m_hwnd, WM_APP_ERASE_DONE, 0, 0);
    });
}

void MainWindow::OnCancelEraseClicked()
{
    if (m_isBusy.load() == 0) {
        return;
    }

    m_cancelToken.store(1);
    AppendLog(L"[ABORT] ユーザーにより緊急停止シグナルが送信されました。安全に停止しています...");
}

void MainWindow::OnShowStampClicked()
{
    DiskStampData stampToShow;
    std::wstring htmlPath;
    EraseResultReport repCopy;
    bool hasRep = false;

    {
        std::lock_guard<std::mutex> lock(m_uiMutex);
        if (m_lastReport.finalStatus == EraseStatus::CompletedSuccess) {
            stampToShow = m_lastReport.stampData;
            htmlPath = m_lastReport.savedHtmlPath;
            repCopy = m_lastReport;
            hasRep = true;
        }
    }

    const DiskInfo* pSelectedDisk = nullptr;
    if (m_selectedDiskVecIdx >= 0 && m_selectedDiskVecIdx < static_cast<int>(m_disks.size())) {
        pSelectedDisk = &m_disks[m_selectedDiskVecIdx];
    }

    if (stampToShow.presence != StampPresence::ValidStampFound && pSelectedDisk) {
        stampToShow = StampManager::ReadStampFromDisk(*pSelectedDisk);
        if (stampToShow.presence == StampPresence::ValidStampFound) {
            AppendLog(L"[DISK STAMP] Disk " + std::to_wstring(pSelectedDisk->diskIndex) + L" から実機消去＆ハードウェアレポートスタンプを検出しました！");
        }
    }

    StampManager::ShowStampDialog(
        m_hwnd,
        stampToShow,
        htmlPath,
        hasRep ? &repCopy : nullptr,
        pSelectedDisk
    );
}

void MainWindow::OnOpenLastCertClicked()
{
    std::wstring certPath;
    {
        std::lock_guard<std::mutex> lock(m_uiMutex);
        certPath = m_lastReport.savedHtmlPath;
    }

    if (certPath.empty() || GetFileAttributesW(certPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(
            m_hwnd,
            L"まだこのセッションで保存されたHTML消去証明書ファイルがありません。\n"
            L"・「★ 実機消去＆HWレポート画面」の『別ドライブへログ・証明書保存...』から任意のUSBメモリやフォルダへ保存できます。",
            APP_NAME,
            MB_ICONINFORMATION
        );
        return;
    }

    ShellExecuteW(m_hwnd, L"open", certPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void MainWindow::OnOpenCertFolderClicked()
{
    wchar_t dirBuf[MAX_PATH] = {};
    GetWindowTextW(m_edtCertDir, dirBuf, MAX_PATH);
    SHCreateDirectoryExW(m_hwnd, dirBuf, nullptr);
    CreateDirectoryW(dirBuf, nullptr);
    ShellExecuteW(m_hwnd, L"open", dirBuf, nullptr, nullptr, SW_SHOWNORMAL);
}

void MainWindow::OnBrowseCertFolderClicked()
{
    wchar_t curDir[MAX_PATH] = {};
    GetWindowTextW(m_edtCertDir, curDir, MAX_PATH);
    std::wstring chosen = StampManager::SelectWritableFolderDialog(m_hwnd, curDir);
    if (!chosen.empty()) {
        SetWindowTextW(m_edtCertDir, chosen.c_str());
        SaveUiToSettings();
        AppendLog(L"[LOG PATH] 証明書・監査ログ保存先を変更しました: " + chosen);
    }
}

void MainWindow::OnInstallAdkClicked()
{
    if (m_isBusy.load() != 0) {
        MessageBoxW(m_hwnd, L"現在別の処理が実行中です。", APP_NAME, MB_ICONWARNING);
        return;
    }

    int sel = static_cast<int>(SendMessageW(m_cmbAdkChoice, CB_GETCURSEL, 0, 0));
    AdkPackageChoice choice = AdkPackageChoice::Win10AdkAndPe_X86AndX64;
    if (sel == 1) {
        choice = AdkPackageChoice::Win11AdkAndPe_Latest;
    } else if (sel == 2) {
        choice = AdkPackageChoice::DownloadInstallersToFolder;
    }

    std::wstring saveDir;
    if (choice == AdkPackageChoice::DownloadInstallersToFolder) {
        wchar_t certDirBuf[MAX_PATH] = {};
        GetWindowTextW(m_edtCertDir, certDirBuf, MAX_PATH);
        saveDir = std::wstring(certDirBuf) + L"\\ADK_Installers";
    }

    std::wstring promptMsg = (choice == AdkPackageChoice::DownloadInstallersToFolder)
        ? L"Microsoft 公式サーバーから Windows 10 ADK & PE Add-on (x86/x64対応版) および Windows 11 ADK & PE Add-on のインストーラー一式をダウンロード保存しますか？"
        : L"選択した Windows ADK および WinPE Add-on (x86 32bit / x64 64bit サポート) を自動ダウンロード＆導入しますか？";

    if (MessageBoxW(m_hwnd, promptMsg.c_str(), L"Windows ADK 任意ダウンロード / 導入", MB_ICONQUESTION | MB_YESNO) != IDYES) {
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isBusy.store(1);
    EnableWindow(m_btnInstallAdk, FALSE);
    EnableWindow(m_btnBuildWinpe, FALSE);

    m_workerThread = std::thread([this, choice, saveDir]() {
        WinpeOpResult res = WinpeBuilder::DownloadOrInstallAdk(choice, saveDir, [this](const std::wstring& line) {
            {
                std::lock_guard<std::mutex> lock(m_uiMutex);
                m_pendingLogs.push_back(line);
            }
            PostMessageW(m_hwnd, WM_APP_LOG, 0, 0);
        });
        PostMessageW(m_hwnd, WM_APP_WINPE_DONE, static_cast<WPARAM>(res), 1);
    });
}

void MainWindow::OnBuildWinpeClicked()
{
    if (m_isBusy.load() != 0) {
        MessageBoxW(m_hwnd, L"現在別の処理が実行中です。", APP_NAME, MB_ICONWARNING);
        return;
    }

    if (m_privLevel != PrivilegeLevel::Administrator) {
        MessageBoxW(
            m_hwnd,
            L"WinPE起動メディアの作成 (DISMイメージマウント) には管理者権限が必要です。\n"
            L"画面右上の「管理者権限で再起動」ボタンを押してから実行してください。",
            APP_NAME,
            MB_ICONWARNING
        );
        return;
    }

    if (WinpeBuilder::DetectAdkState() != AdkInstallState::BothInstalled) {
        MessageBoxW(
            m_hwnd,
            L"Windows ADK または WinPE Add-on がまだインストールされていません。\n"
            L"先に上の「選択した ADK + WinPE Add-on を任意ダウンロード / 導入」を実行してください。",
            APP_NAME,
            MB_ICONWARNING
        );
        return;
    }

    WinpeBuildRequest req;
    int archSel = static_cast<int>(SendMessageW(m_cmbWinpeArch, CB_GETCURSEL, 0, 0));
    req.archKind = (archSel == 1) ? WinpeArchKind::X86_32Bit_Win10PE : WinpeArchKind::Amd64_64Bit;

    int targetSel = static_cast<int>(SendMessageW(m_cmbWinpeTarget, CB_GETCURSEL, 0, 0));
    int bootSel = static_cast<int>(SendMessageW(m_cmbWinpeBootStyle, CB_GETCURSEL, 0, 0));
    req.bootStyle = (bootSel == 0) ? WinpeBootStyle::HybridUefiAndCsmBios : WinpeBootStyle::UefiStandardOnly;

    std::wstring archTag = (req.archKind == WinpeArchKind::X86_32Bit_Win10PE) ? L"x86_32bit" : L"x64_64bit";

    if (targetSel == 0) {
        req.targetKind = WinpeTargetKind::BootableUsbDrive;
        wchar_t usbText[256] = {};
        GetWindowTextW(m_cmbWinpeUsbDrive, usbText, 256);
        if (usbText[0] == L'(' || wcslen(usbText) < 2) {
            MessageBoxW(m_hwnd, L"有効なリムーバブルUSBドライブが選択されていません。", APP_NAME, MB_ICONWARNING);
            return;
        }
        req.usbDriveLetter = std::wstring(usbText).substr(0, 2);

        std::wstring warnUsb = L"対象USBドライブ (" + req.usbDriveLetter + L") をフォーマットし、\n"
            L"「日本語対応・即時起動 WinPE USB (" + archTag + L" / UEFI+CSM両対応)」を作成します。\n"
            L"USBメモリ内の既存データは消去されます。よろしいですか？";
        if (MessageBoxW(m_hwnd, warnUsb.c_str(), L"WinPE USB作成確認", MB_ICONWARNING | MB_YESNO) != IDYES) {
            return;
        }
    } else if (targetSel == 1) {
        req.targetKind = WinpeTargetKind::IsoImageFile;
        wchar_t isoPath[MAX_PATH] = {};
        swprintf_s(isoPath, L"KanoAyu_Disk_Eraser_WinPE_%s_JP.iso", archTag.c_str());

        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"ISO Image (*.iso)\0*.iso\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = isoPath;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"iso";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

        if (!GetSaveFileNameW(&ofn)) {
            return;
        }
        req.outputIsoPath = isoPath;
    } else {
        req.targetKind = WinpeTargetKind::MediaFolderOnly;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isBusy.store(1);
    EnableWindow(m_btnInstallAdk, FALSE);
    EnableWindow(m_btnBuildWinpe, FALSE);

    m_workerThread = std::thread([this, req]() {
        WinpeOpResult res = WinpeBuilder::BuildBootableWinpeMedia(req, [this](const std::wstring& line) {
            {
                std::lock_guard<std::mutex> lock(m_uiMutex);
                m_pendingLogs.push_back(line);
            }
            PostMessageW(m_hwnd, WM_APP_LOG, 0, 0);
        });
        PostMessageW(m_hwnd, WM_APP_WINPE_DONE, static_cast<WPARAM>(res), 2);
    });
}

void MainWindow::OnRestartAsAdminClicked()
{
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = exePath;
    sei.nShow = SW_SHOWNORMAL;

    if (ShellExecuteExW(&sei)) {
        PostQuitMessage(0);
    }
}

LRESULT MainWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE:
        InitControls();
        return 0;

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);

        if (id == IDC_BTN_REFRESH_DISKS || id == IDC_CHK_UNLOCK_INTERNAL || id == IDC_CHK_SIM_WINPE) {
            RefreshDiskList();
            return 0;
        }

        if (id == IDC_CMB_STANDARD && code == CBN_SELCHANGE) {
            int idx = static_cast<int>(SendMessageW(m_cmbStandard, CB_GETCURSEL, 0, 0));
            SetWindowTextW(m_lblStandardDesc, GetEraseStandardDesc(static_cast<EraseStandard>(idx)).c_str());
            return 0;
        }

        if (id == IDC_CHK_ENABLE_LOG) {
            UpdateLogOutputControlsState();
            SaveUiToSettings();
            return 0;
        }

        if (id == IDC_BTN_START_ERASE) {
            OnStartEraseClicked();
            return 0;
        }
        if (id == IDC_BTN_CANCEL_ERASE) {
            OnCancelEraseClicked();
            return 0;
        }
        if (id == IDC_BTN_SHOW_STAMP) {
            OnShowStampClicked();
            return 0;
        }
        if (id == IDC_BTN_OPEN_LAST_CERT) {
            OnOpenLastCertClicked();
            return 0;
        }
        if (id == IDC_BTN_BROWSE_CERT) {
            OnBrowseCertFolderClicked();
            return 0;
        }
        if (id == IDC_BTN_OPEN_CERT_DIR) {
            OnOpenCertFolderClicked();
            return 0;
        }
        if (id == IDC_BTN_INSTALL_ADK) {
            OnInstallAdkClicked();
            return 0;
        }
        if (id == IDC_BTN_BUILD_WINPE) {
            OnBuildWinpeClicked();
            return 0;
        }
        if (id == IDC_BTN_RESTART_ADMIN) {
            OnRestartAsAdminClicked();
            return 0;
        }
        break;
    }

    case WM_NOTIFY: {
        auto* nmhdr = reinterpret_cast<NMHDR*>(lParam);
        if (nmhdr && nmhdr->idFrom == IDC_LIST_DISKS && nmhdr->code == LVN_ITEMCHANGED) {
            UpdateSelectedDiskDetails();
            return 0;
        }
        break;
    }

    case WM_APP_PROGRESS: {
        EraseProgressInfo prog;
        {
            std::lock_guard<std::mutex> lock(m_uiMutex);
            prog = m_latestProgress;
        }

        SendMessageW(m_progCurrentPass, PBM_SETPOS, prog.passPercent, 0);
        SendMessageW(m_progOverall, PBM_SETPOS, prog.overallPercent, 0);

        wchar_t statusBuf[512] = {};
        swprintf_s(
            statusBuf,
            L"%s  |  現在パス: %d%%  |  全体進捗: %d%%  |  処理速度: %.1f MB/s",
            prog.statusText.c_str(),
            prog.passPercent,
            prog.overallPercent,
            prog.speedMBps
        );
        SetWindowTextW(m_lblProgressStatus, statusBuf);
        return 0;
    }

    case WM_APP_LOG: {
        std::vector<std::wstring> logs;
        {
            std::lock_guard<std::mutex> lock(m_uiMutex);
            logs.swap(m_pendingLogs);
        }
        for (const auto& l : logs) {
            AppendLog(l);
        }
        return 0;
    }

    case WM_APP_ERASE_DONE: {
        m_isBusy.store(0);
        EnableWindow(m_btnStartErase, TRUE);
        EnableWindow(m_btnCancelErase, FALSE);

        EraseResultReport rep;
        {
            std::lock_guard<std::mutex> lock(m_uiMutex);
            rep = m_lastReport;
        }

        if (rep.finalStatus == EraseStatus::CompletedSuccess) {
            SendMessageW(m_progCurrentPass, PBM_SETPOS, 100, 0);
            SendMessageW(m_progOverall, PBM_SETPOS, 100, 0);
            SetWindowTextW(m_lblProgressStatus, L"完了 (COMPLETED) - 実機消去証明＆ハードウェアレポートを発行しました！");
            if (!rep.savedHtmlPath.empty()) {
                AppendLog(L"[CERTIFICATE] 証明書・監査ログ保存完了: " + rep.savedHtmlPath);
            } else {
                AppendLog(L"[REPORT] 画面レポート発行完了 (レポート画面のボタンから別ドライブへログ保存も可能です)。");
            }
            AppendLog(L"[SHA-256] " + rep.sha256Fingerprint);

            const DiskInfo* pTarget = &rep.config.targetDisk;
            StampManager::ShowStampDialog(m_hwnd, rep.stampData, rep.savedHtmlPath, &rep, pTarget);
        } else if (rep.finalStatus == EraseStatus::CompletedCancelled) {
            SetWindowTextW(m_lblProgressStatus, L"中断 (CANCELLED) - ユーザーによって停止されました。");
            MessageBoxW(m_hwnd, L"消去処理を中断しました。中断ログが保存されました。", APP_NAME, MB_ICONWARNING);
        } else {
            SetWindowTextW(m_lblProgressStatus, (L"エラー終了: " + rep.errorMessage).c_str());
            MessageBoxW(m_hwnd, (L"消去処理中にエラーが発生しました:\n" + rep.errorMessage).c_str(), APP_NAME, MB_ICONERROR);
        }

        RefreshDiskList();
        return 0;
    }

    case WM_APP_WINPE_DONE: {
        m_isBusy.store(0);
        EnableWindow(m_btnInstallAdk, TRUE);
        EnableWindow(m_btnBuildWinpe, TRUE);
        RefreshAdkStatus();

        WinpeOpResult res = static_cast<WinpeOpResult>(wParam);
        int opKind = static_cast<int>(lParam);

        if (res == WinpeOpResult::Success) {
            if (opKind == 1) {
                MessageBoxW(m_hwnd, L"Windows ADK / WinPE Add-on (x86/x64) のダウンロード・導入処理が完了しました！", APP_NAME, MB_ICONINFORMATION);
            } else {
                MessageBoxW(
                    m_hwnd,
                    L"日本語ロケール＆フォント組込済・即時起動 (winpeshl.ini) ＆ UEFI/CSM(BIOS) 両対応の WinPE メディア作成が完了しました！\n\n"
                    L"作成したメディアからPCをブートすると、文字化けなしで即座に KanoAyu Disk Eraser が起動します。",
                    L"WinPE メディア作成完了",
                    MB_ICONINFORMATION
                );
            }
        } else {
            MessageBoxW(m_hwnd, L"WinPE 処理中にエラーが発生しました。監査ログコンソールの出力を確認してください。", APP_NAME, MB_ICONERROR);
        }
        return 0;
    }

    case WM_CLOSE:
        if (m_isBusy.load() != 0) {
            if (MessageBoxW(m_hwnd, L"現在処理が実行中です。強制終了してもよろしいですか？", APP_NAME, MB_ICONWARNING | MB_YESNO) != IDYES) {
                return 0;
            }
            m_cancelToken.store(1);
        }
        SaveUiToSettings();
        DestroyWindow(m_hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}
