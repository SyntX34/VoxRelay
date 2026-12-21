#include "net/HttpClient.hpp"
#include "core/Process.hpp"
#include "core/Utils.hpp"

#include <sstream>

namespace voxrelay {

HttpResponse HttpClient::Get(const std::string& url,
                             int timeoutSec,
                             const std::string& proxy,
                             size_t maxBytes,
                             const std::string& curlBinary) {
    HttpResponse resp;
    std::vector<std::string> args = {
        curlBinary,
        "-s",
        "-L",
        "-i",
        "--max-time", std::to_string(timeoutSec),
        "-A", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"
    };
    if (!proxy.empty()) {
        args.push_back("--proxy");
        args.push_back(proxy);
    }
    if (maxBytes > 0) {
        args.push_back("--range");
        args.push_back("0-" + std::to_string(maxBytes - 1));
    }
    args.push_back(url);

    ProcessResult pr = ChildProcess::RunCapture(args);
    if (pr.exitCode != 0 && pr.stdoutData.empty()) {
        return resp;
    }

    /* Handle multiple header blocks when redirects occur. */
    size_t headerEnd = pr.stdoutData.find("\r\n\r\n");
    size_t bodyStart = 0;
    std::string headers;

    while (headerEnd != std::string::npos) {
        headers = pr.stdoutData.substr(bodyStart, headerEnd - bodyStart);
        bodyStart = headerEnd + 4;
        if (headers.rfind("HTTP/", 0) == 0 && headers.find(" 30") != std::string::npos) {
            size_t nextEnd = pr.stdoutData.find("\r\n\r\n", bodyStart);
            if (nextEnd == std::string::npos) break;
            headerEnd = nextEnd;
        } else {
            break;
        }
    }

    if (headers.empty()) {
        resp.body = std::move(pr.stdoutData);
        resp.ok = (pr.exitCode == 0);
        return resp;
    }

    std::istringstream iss(headers);
    std::string line;
    if (std::getline(iss, line)) {
        size_t sp1 = line.find(' ');
        if (sp1 != std::string::npos) {
            try {
                resp.statusCode = std::stoi(line.substr(sp1 + 1, 3));
            } catch (...) {}
        }
    }

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = Utils::ToLower(Utils::Trim(line.substr(0, colon)));
        std::string val = Utils::Trim(line.substr(colon + 1));
        if (key == "content-type") {
            resp.contentType = val;
        } else if (key == "content-length") {
            try {
                resp.contentLength = std::stoll(val);
            } catch (...) {}
        }
    }

    resp.body = pr.stdoutData.substr(bodyStart);
    resp.ok = (resp.statusCode >= 200 && resp.statusCode < 400);
    return resp;
}

bool HttpClient::DownloadToFile(const std::string& url,
                                const std::string& outFile,
                                int timeoutSec,
                                const std::string& proxy,
                                const std::string& curlBinary) {
    std::vector<std::string> args = {
        curlBinary,
        "-s",
        "-L",
        "--max-time", std::to_string(timeoutSec),
        "-A", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36",
        "-o", outFile
    };
    if (!proxy.empty()) {
        args.push_back("--proxy");
        args.push_back(proxy);
    }
    args.push_back(url);

    ProcessResult pr = ChildProcess::RunCapture(args);
    return pr.exitCode == 0;
}

}
