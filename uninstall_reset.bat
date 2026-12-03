@echo off
chcp 932 >nul
echo ====================================================================
echo   KanoAyu Disk Eraser アンインストール ＆ 設定リセットツール
echo ====================================================================

set "INSTALL_DIR=C:\Program Files\KanoAyu Disk Eraser"
set "STARTMENU_LNK=%APPDATA%\Microsoft\Windows\Start Menu\Programs\かのあゆTools\KanoAyu Disk Eraser.lnk"
set "LOCAL_CFG_DIR=%LOCALAPPDATA%\KanoAyu\DiskEraser"

echo [1/4] 登録レジストリ (HKCU\Software\KanoAyu\DiskEraser) をリセットしています...
reg delete "HKCU\Software\KanoAyu\DiskEraser" /f >nul 2>&1

echo [2/4] 設定ファイル (%LOCAL_CFG_DIR%) をリセットしています...
if exist "%LOCAL_CFG_DIR%" rmdir /s /q "%LOCAL_CFG_DIR%"

echo [3/4] スタートメニューのショートカットを削除しています...
if exist "%STARTMENU_LNK%" del /f /q "%STARTMENU_LNK%"

echo [4/4] プログラムフォルダ (%INSTALL_DIR%) を削除しています...
taskkill /f /im KanoAyuDiskEraser.exe >nul 2>&1
if exist "%INSTALL_DIR%" (
    rmdir /s /q "%INSTALL_DIR%" 2>nul
)

echo.
echo ====================================================================
echo   アンインストールおよび設定リセットが完了しました！
echo ====================================================================
pause