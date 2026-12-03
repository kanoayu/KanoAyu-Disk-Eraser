#pragma once

#include "Common.h"

class CertificateGen {
public:
    static std::wstring GenerateCertificateId();
    static std::wstring GetCurrentIsoTimestamp();
    static std::wstring ComputeReportSha256(const EraseResultReport& report);
    static bool SaveAllReports(EraseResultReport& report);

private:
    static std::string WideToUtf8(const std::wstring& wstr);
    static std::wstring ComputeSha256Hex(const std::string& data);
    static std::wstring BuildHtmlCertificate(const EraseResultReport& report);
    static std::wstring BuildTextLog(const EraseResultReport& report);
    static std::wstring BuildJsonReport(const EraseResultReport& report);
    static bool WriteUtf8File(const std::wstring& path, const std::wstring& content);
};
