#include <stdint.h>
#include "EfiFont8x16.h"

#if defined(_M_IX86)
#define EFIAPI __stdcall
#else
#define EFIAPI __cdecl
#endif

typedef void* EFI_HANDLE;
typedef uintptr_t EFI_STATUS;
typedef uintptr_t UINTN;
typedef uint64_t UINT64;
typedef uint32_t UINT32;
typedef uint16_t UINT16;
typedef uint8_t  UINT8;
typedef wchar_t  CHAR16;

struct EFI_GUID {
    UINT32 Data1;
    UINT16 Data2;
    UINT16 Data3;
    UINT8  Data4[8];
};

struct EFI_TABLE_HEADER {
    UINT64 Signature;
    UINT32 Revision;
    UINT32 HeaderSize;
    UINT32 CRC32;
    UINT32 Reserved;
};

struct EFI_INPUT_KEY {
    UINT16 ScanCode;
    CHAR16 UnicodeChar;
};

struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
    void* Reset;
    EFI_STATUS(EFIAPI* ReadKeyStroke)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL* This, EFI_INPUT_KEY* Key);
    void* WaitForKey;
};

struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    void* Reset;
    EFI_STATUS(EFIAPI* OutputString)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* This, const CHAR16* String);
    void* TestString;
    void* QueryMode;
    void* SetMode;
    EFI_STATUS(EFIAPI* SetAttribute)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* This, UINTN Attribute);
    EFI_STATUS(EFIAPI* ClearScreen)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* This);
    void* SetCursorPosition;
    void* EnableCursor;
    void* Mode;
};

struct EFI_BOOT_SERVICES {
    EFI_TABLE_HEADER Hdr;
    void* RaiseTPL;
    void* RestoreTPL;
    void* AllocatePages;
    void* FreePages;
    void* GetMemoryMap;
    void* AllocatePool;
    void* FreePool;
    void* CreateEvent;
    void* SetTimer;
    void* WaitForEvent;
    void* SignalEvent;
    void* CloseEvent;
    void* CheckEvent;
    void* InstallProtocolInterface;
    void* ReinstallProtocolInterface;
    void* UninstallProtocolInterface;
    void* HandleProtocol;
    void* Reserved;
    void* RegisterProtocolNotify;
    void* LocateHandle;
    void* LocateDevicePath;
    void* InstallConfigurationTable;
    void* LoadImage;
    void* StartImage;
    void* Exit;
    void* UnloadImage;
    void* ExitBootServices;
    void* GetNextMonotonicCount;
    EFI_STATUS(EFIAPI* Stall)(UINTN Microseconds);
    EFI_STATUS(EFIAPI* SetWatchdogTimer)(UINTN Timeout, UINT64 WatchdogCode, UINTN DataSize, CHAR16* WatchdogData);
    void* ConnectController;
    void* DisconnectController;
    void* OpenProtocol;
    void* CloseProtocol;
    void* OpenProtocolInformation;
    void* ProtocolsPerHandle;
    void* LocateHandleBuffer;
    EFI_STATUS(EFIAPI* LocateProtocol)(const EFI_GUID* Protocol, void* Registration, void** Interface);
};

struct EFI_SYSTEM_TABLE {
    EFI_TABLE_HEADER Hdr;
    CHAR16* FirmwareVendor;
    UINT32 FirmwareRevision;
    EFI_HANDLE ConsoleInHandle;
    EFI_SIMPLE_TEXT_INPUT_PROTOCOL* ConIn;
    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* ConOut;
    EFI_HANDLE StandardErrorHandle;
    void* StdErr;
    void* RuntimeServices;
    EFI_BOOT_SERVICES* BootServices;
};

struct EFI_GRAPHICS_OUTPUT_BLT_PIXEL {
    UINT8 Blue;
    UINT8 Green;
    UINT8 Red;
    UINT8 Reserved;
};

enum EFI_GRAPHICS_OUTPUT_BLT_OPERATION {
    EfiBltVideoFill = 0,
    EfiBltVideoToBltBuffer = 1,
    EfiBltBufferToVideo = 2,
    EfiBltVideoToVideo = 3
};

struct EFI_GRAPHICS_OUTPUT_MODE_INFORMATION {
    UINT32 Version;
    UINT32 HorizontalResolution;
    UINT32 VerticalResolution;
    UINT32 PixelFormat;
    UINT32 PixelInformation[4];
    UINT32 PixelsPerScanLine;
};

struct EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE {
    UINT32 MaxMode;
    UINT32 Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* Info;
    UINTN SizeOfInfo;
    UINT64 FrameBufferBase;
    UINTN FrameBufferSize;
};

struct EFI_GRAPHICS_OUTPUT_PROTOCOL {
    void* QueryMode;
    void* SetMode;
    EFI_STATUS(EFIAPI* Blt)(
        EFI_GRAPHICS_OUTPUT_PROTOCOL* This,
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL* BltBuffer,
        EFI_GRAPHICS_OUTPUT_BLT_OPERATION BltOperation,
        UINTN SourceX,
        UINTN SourceY,
        UINTN DestinationX,
        UINTN DestinationY,
        UINTN Width,
        UINTN Height,
        UINTN Delta
    );
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE* Mode;
};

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
#pragma pack(pop)

// Embedded patchable payload block in .data
extern "C" KadeEfiPayloadBlock g_KadeEfiPayload = {
    "KADE_EFI_STAMP_V2_MAGIC",
    "NIST SP 800-88 Rev.1 / DoD 5220.22-M Certified Sanitization & Hardware Verification",
    "SANITIZED & VERIFIED",
    {
        { "Report / Cert ID  :", "KADE-DEFAULT-STAMP" },
        { "Sanitization Date :", "2026-10-23 00:00:00" },
        { "Software Version  :", "KanoAyu Disk Eraser Suite v1.3.0" },
        { "Erasure Standard  :", "NIST SP 800-88 Rev.1 Purge" },
        { "Verification      :", "PASSED (All Sampled Sectors Verified Clean)" },
        { "Operator / Org    :", "KanoAyu / KanoAyu Tools Lab" },
        { "SHA-256 Signature :", "N/A" }
    },
    {
        { "Manufacturer      :", "Standard PC" },
        { "Chassis Type      :", "Desktop / Notebook" },
        { "System Model      :", "Generic System" },
        { "System Serial     :", "N/A" },
        { "System UUID       :", "N/A" },
        { "Asset Tag         :", "None" },
        { "Processor (CPU)   :", "x86/x64 Processor" },
        { "Total Memory      :", "N/A" },
        { "Sanitized Disk    :", "Internal Storage" },
        { "Disk Geometry     :", "512 B/Sector" },
        { "Graphics Adapter  :", "Standard GOP Display" },
        { "Audio Controller  :", "Standard Audio" },
        { "Network / MAC     :", "Ethernet Adapter" },
        { "Motherboard       :", "System BaseBoard" },
        { "BIOS / Storage    :", "UEFI / Storage Controller" }
    }
};

// Line pixel buffer for Blt text rendering (max width 1600 px * 32 px height)
static EFI_GRAPHICS_OUTPUT_BLT_PIXEL g_LineBuf[1400 * 32];

static EFI_GRAPHICS_OUTPUT_BLT_PIXEL MakeColor(UINT8 r, UINT8 g, UINT8 b)
{
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL p;
    p.Blue = b;
    p.Green = g;
    p.Red = r;
    p.Reserved = 0;
    return p;
}

static void FillRectGop(
    EFI_GRAPHICS_OUTPUT_PROTOCOL* gop,
    UINTN x, UINTN y, UINTN w, UINTN h,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color)
{
    gop->Blt(gop, &color, EfiBltVideoFill, 0, 0, x, y, w, h, 0);
}

static void DrawTextGop(
    EFI_GRAPHICS_OUTPUT_PROTOCOL* gop,
    UINTN x, UINTN y,
    const char* text,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL fg,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL bg,
    UINTN scale)
{
    if (!text || scale == 0 || scale > 2) {
        return;
    }

    UINTN len = 0;
    while (text[len] != '\0' && len < 140) {
        len++;
    }
    if (len == 0) {
        return;
    }

    UINTN charW = 8 * scale;
    UINTN charH = 16 * scale;
    UINTN totalW = len * charW;
    if (totalW > 1400) {
        totalW = 1400;
        len = totalW / charW;
    }

    for (UINTN py = 0; py < charH; ++py) {
        for (UINTN px = 0; px < totalW; ++px) {
            g_LineBuf[py * totalW + px] = bg;
        }
    }

    for (UINTN i = 0; i < len; ++i) {
        unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch < 32 || ch > 126) {
            ch = '?';
        }
        const unsigned char* glyph = g_Font8x16[ch - 32];

        for (UINTN gy = 0; gy < 16; ++gy) {
            unsigned char rowBits = glyph[gy];
            for (UINTN gx = 0; gx < 8; ++gx) {
                bool on = ((rowBits & (1 << (7 - gx))) != 0);
                if (on) {
                    for (UINTN sy = 0; sy < scale; ++sy) {
                        for (UINTN sx = 0; sx < scale; ++sx) {
                            UINTN dstX = i * charW + gx * scale + sx;
                            UINTN dstY = gy * scale + sy;
                            g_LineBuf[dstY * totalW + dstX] = fg;
                        }
                    }
                }
            }
        }
    }

    gop->Blt(
        gop,
        g_LineBuf,
        EfiBltBufferToVideo,
        0, 0,
        x, y,
        totalW, charH,
        totalW * sizeof(EFI_GRAPHICS_OUTPUT_BLT_PIXEL)
    );
}

static void PrintAsciiConOut(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* con, const char* s)
{
    CHAR16 buf[160];
    int idx = 0;
    while (*s && idx < 158) {
        buf[idx++] = static_cast<CHAR16>(static_cast<unsigned char>(*s++));
    }
    buf[idx] = 0;
    con->OutputString(con, buf);
}

extern "C" EFI_STATUS EFIAPI EfiMain(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE* SystemTable)
{
    (void)ImageHandle;
    if (g_KadeEfiPayload.magic[0] == 0) {
        return 0;
    }

    if (SystemTable && SystemTable->BootServices && SystemTable->BootServices->SetWatchdogTimer) {
        SystemTable->BootServices->SetWatchdogTimer(0, 0, 0, nullptr);
    }

    static const EFI_GUID gopGuid = {
        0x9042a9de, 0x23dc, 0x4a38, { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a }
    };

    EFI_GRAPHICS_OUTPUT_PROTOCOL* gop = nullptr;
    if (SystemTable && SystemTable->BootServices && SystemTable->BootServices->LocateProtocol) {
        SystemTable->BootServices->LocateProtocol(&gopGuid, nullptr, reinterpret_cast<void**>(&gop));
    }

    if (gop && gop->Mode && gop->Mode->Info) {
        UINTN scrW = gop->Mode->Info->HorizontalResolution;
        UINTN scrH = gop->Mode->Info->VerticalResolution;

        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colCanvas   = MakeColor(241, 245, 249); // Light Slate White
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colHeader   = MakeColor(15, 23, 42);    // Deep Navy
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colAccent   = MakeColor(14, 165, 233);  // KanoAyu Cyan
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colEmerald  = MakeColor(16, 185, 129);  // Verified Green
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colWhite    = MakeColor(255, 255, 255);
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colSubText  = MakeColor(186, 230, 253);
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colSecTitle = MakeColor(15, 23, 42);
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colLabel    = MakeColor(51, 65, 85);
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colValue    = MakeColor(15, 23, 42);
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL colCardBorder = MakeColor(203, 213, 225);

        FillRectGop(gop, 0, 0, scrW, scrH, colCanvas);

        // Top Header Bar
        FillRectGop(gop, 0, 0, scrW, 68, colHeader);
        FillRectGop(gop, 0, 68, scrW, 4, colAccent);

        // Original KanoAyu Geometric Emblem (Cyan/Emerald Hex-Shield Squares)
        FillRectGop(gop, 24, 14, 40, 40, colAccent);
        FillRectGop(gop, 28, 18, 32, 32, colHeader);
        FillRectGop(gop, 33, 23, 10, 10, colAccent);
        FillRectGop(gop, 45, 23, 10, 10, colEmerald);
        FillRectGop(gop, 33, 35, 10, 10, colEmerald);
        FillRectGop(gop, 45, 35, 10, 10, colWhite);

        DrawTextGop(gop, 78, 12, "KANOAYU DISK ERASER", colWhite, colHeader, 2);
        DrawTextGop(gop, 80, 46, g_KadeEfiPayload.headerSub, colSubText, colHeader, 1);

        if (scrW >= 780) {
            UINTN badgeW = 210;
            UINTN badgeX = scrW - badgeW - 24;
            FillRectGop(gop, badgeX, 18, badgeW, 34, colEmerald);
            DrawTextGop(gop, badgeX + 18, 27, g_KadeEfiPayload.badgeText, colHeader, colEmerald, 1);
        }

        UINTN marginX = 24;
        UINTN cardW = (scrW > 56) ? (scrW - 48) : scrW;

        // Section 1: Erasure & Certification Report Details
        UINTN y = 82;
        DrawTextGop(gop, marginX, y, "Erasure & Certification Report Details", colSecTitle, colCanvas, 1);
        y += 20;

        UINTN sec1H = 7 * 19 + 14;
        FillRectGop(gop, marginX, y, cardW, sec1H, colCardBorder);
        FillRectGop(gop, marginX + 1, y + 1, cardW - 2, sec1H - 2, colWhite);

        UINTN rowY = y + 7;
        for (int i = 0; i < 7; ++i) {
            DrawTextGop(gop, marginX + 14, rowY, g_KadeEfiPayload.reportRows[i].label, colLabel, colWhite, 1);
            DrawTextGop(gop, marginX + 200, rowY, g_KadeEfiPayload.reportRows[i].value, colValue, colWhite, 1);
            rowY += 19;
        }

        // Section 2: Target Machine Hardware Details
        y += sec1H + 10;
        DrawTextGop(gop, marginX, y, "Target Machine Hardware Details", colSecTitle, colCanvas, 1);
        y += 20;

        UINTN sec2H = 15 * 19 + 14;
        FillRectGop(gop, marginX, y, cardW, sec2H, colCardBorder);
        FillRectGop(gop, marginX + 1, y + 1, cardW - 2, sec2H - 2, colWhite);

        rowY = y + 7;
        for (int i = 0; i < 15; ++i) {
            DrawTextGop(gop, marginX + 14, rowY, g_KadeEfiPayload.hwRows[i].label, colLabel, colWhite, 1);
            DrawTextGop(gop, marginX + 200, rowY, g_KadeEfiPayload.hwRows[i].value, colValue, colWhite, 1);
            rowY += 19;
        }

        // Footer Bar
        if (scrH >= y + sec2H + 28) {
            UINTN footY = scrH - 28;
            FillRectGop(gop, 0, footY, scrW, 28, colHeader);
            DrawTextGop(
                gop,
                24,
                footY + 6,
                "Status: Disk Permanently Sanitized (Bootable Report Stamp Active). No OS Installed.",
                colSubText,
                colHeader,
                1
            );
        }
    } else if (SystemTable && SystemTable->ConOut) {
        EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* con = SystemTable->ConOut;
        con->SetAttribute(con, 0x1F); // White on Blue
        con->ClearScreen(con);
        PrintAsciiConOut(con, "==============================================================================\r\n");
        PrintAsciiConOut(con, "  KANOAYU DISK ERASER - SANITIZATION & HARDWARE VERIFICATION REPORT\r\n");
        PrintAsciiConOut(con, "==============================================================================\r\n");
        con->SetAttribute(con, 0x0F);
        PrintAsciiConOut(con, "[Report Details]\r\n");
        for (int i = 0; i < 7; ++i) {
            PrintAsciiConOut(con, "  ");
            PrintAsciiConOut(con, g_KadeEfiPayload.reportRows[i].label);
            PrintAsciiConOut(con, " ");
            PrintAsciiConOut(con, g_KadeEfiPayload.reportRows[i].value);
            PrintAsciiConOut(con, "\r\n");
        }
        PrintAsciiConOut(con, "\r\n[Hardware Details]\r\n");
        for (int i = 0; i < 15; ++i) {
            PrintAsciiConOut(con, "  ");
            PrintAsciiConOut(con, g_KadeEfiPayload.hwRows[i].label);
            PrintAsciiConOut(con, " ");
            PrintAsciiConOut(con, g_KadeEfiPayload.hwRows[i].value);
            PrintAsciiConOut(con, "\r\n");
        }
    }

    while (true) {
        if (SystemTable && SystemTable->BootServices && SystemTable->BootServices->Stall) {
            SystemTable->BootServices->Stall(250000);
        }
    }

    return 0;
}
