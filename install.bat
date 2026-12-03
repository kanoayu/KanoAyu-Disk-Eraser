@echo off
chcp 932 > nul
title KanoAyu Disk Eraser v1.3.0 インストーラー
echo ============================================================================
echo   KanoAyu Disk Eraser v1.3.0 インストーラー
echo   (実機ブータブルHWレポートスタンプ＆完全0x00切替 / ログ保存先指定 / x64&x86日本語PE)
echo ============================================================================
echo.

net session >nul 2>&1
if %errorlevel% neq 0 (
    echo [!] 管理者権限が必要です。右クリックして「管理者として実行」してください。
    pause
    exit /b 1
)

set "INSTALL_DIR=C:\Program Files\KanoAyu Disk Eraser"
set "START_MENU_DIR=%APPDATA%\Microsoft\Windows\Start Menu\Programs\かのあゆTools"

echo [*] インストール先フォルダを作成しています: "%INSTALL_DIR%"
if not exist "%INSTALL_DIR%" mkdir "%INSTALL_DIR%"
if not exist "%INSTALL_DIR%\Certificates" mkdir "%INSTALL_DIR%\Certificates"
if not exist "%INSTALL_DIR%\Logs" mkdir "%INSTALL_DIR%\Logs"
if not exist "%INSTALL_DIR%\x86" mkdir "%INSTALL_DIR%\x86"
if not exist "%INSTALL_DIR%\Fonts" mkdir "%INSTALL_DIR%\Fonts"

echo [*] アプリケーションファイル (x64 / x86 / 日本語フォント) をコピーしています...
if exist "%~dp0KanoAyuDiskEraser.exe" (
    copy /Y "%~dp0KanoAyuDiskEraser.exe" "%INSTALL_DIR%\" > nul
    if exist "%~dp0KanoAyuDiskEraser_x86.exe" copy /Y "%~dp0KanoAyuDiskEraser_x86.exe" "%INSTALL_DIR%\" > nul
    copy /Y "%~dp0*.dll" "%INSTALL_DIR%\" > nul 2>&1
    if exist "%~dp0x86\*" xcopy /E /I /Y "%~dp0x86\*" "%INSTALL_DIR%\x86\" > nul 2>&1
    if exist "%~dp0Fonts\*" xcopy /E /I /Y "%~dp0Fonts\*" "%INSTALL_DIR%\Fonts\" > nul 2>&1
) else if exist "%~dp0build\Release\KanoAyuDiskEraser.exe" (
    copy /Y "%~dp0build\Release\KanoAyuDiskEraser.exe" "%INSTALL_DIR%\" > nul
    if exist "%~dp0build\Release\KanoAyuDiskEraser_x86.exe" copy /Y "%~dp0build\Release\KanoAyuDiskEraser_x86.exe" "%INSTALL_DIR%\" > nul
    copy /Y "%~dp0build\Release\*.dll" "%INSTALL_DIR%\" > nul 2>&1
    if exist "%~dp0build\Release\x86\*" xcopy /E /I /Y "%~dp0build\Release\x86\*" "%INSTALL_DIR%\x86\" > nul 2>&1
    if exist "%~dp0build\Release\Fonts\*" xcopy /E /I /Y "%~dp0build\Release\Fonts\*" "%INSTALL_DIR%\Fonts\" > nul 2>&1
)

if exist "%~dp0Readme.txt" copy /Y "%~dp0Readme.txt" "%INSTALL_DIR%\" > nul
if exist "%~dp0要件定義書.md" copy /Y "%~dp0要件定義書.md" "%INSTALL_DIR%\" > nul
if exist "%~dp0プロジェクト概要.md" copy /Y "%~dp0プロジェクト概要.md" "%INSTALL_DIR%\" > nul
if exist "%~dp0仕様書.md" copy /Y "%~dp0仕様書.md" "%INSTALL_DIR%\" > nul
if exist "%~dp0作業ステータス.md" copy /Y "%~dp0作業ステータス.md" "%INSTALL_DIR%\" > nul
if exist "%~dp0uninstall_reset.bat" copy /Y "%~dp0uninstall_reset.bat" "%INSTALL_DIR%\" > nul

echo [*] スタートメニュー「かのあゆTools」にショートカットを作成しています...
if not exist "%START_MENU_DIR%" mkdir "%START_MENU_DIR%"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ws = New-Object -ComObject WScript.Shell; $s = $ws.CreateShortcut('%START_MENU_DIR%\KanoAyu Disk Eraser.lnk'); $s.TargetPath = '%INSTALL_DIR%\KanoAyuDiskEraser.exe'; $s.WorkingDirectory = '%INSTALL_DIR%'; $s.Description = 'KanoAyu Disk Eraser - HDD/SSD Secure Sanitization Suite'; $s.Save()"

echo.
echo [OK] インストールが完了しました！
echo      インストール先: %INSTALL_DIR%
echo      ショートカット: %START_MENU_DIR%\KanoAyu Disk Eraser.lnk
echo.
pause