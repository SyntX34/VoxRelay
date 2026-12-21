#include "app/URLInfo.hpp"
#include "core/Config.hpp"
#include "core/Json.hpp"
#include "core/Utils.hpp"
#include "game/Sourcemod.hpp"

#include <cassert>
#include <iostream>
#include <string>

using namespace voxrelay;

int main() {
    /* 1. JSON parse & serialize */
    {
        Json j = Json::Parse(R"({"name":"VoxRelay","port":27014,"enabled":true,"tags":["a","b"],"pi":3.14})");
        assert(j.IsObject());
        assert(j.Get("name").AsString() == "VoxRelay");
        assert(j.Get("port").AsInt() == 27014);
        assert(j.Get("enabled").AsBool() == true);
        assert(j.Get("tags").AsArray().size() == 2);
        std::string dumped = j.Dump(-1);
        Json reparsed = Json::Parse(dumped);
        assert(reparsed.Get("name").AsString() == "VoxRelay");
    }

    /* 2. Utils::ParseTime */
    {
        assert(Utils::ParseTime("1h2m3s") == 3723);
        assert(Utils::ParseTime("90") == 90);
        assert(Utils::ParseTime("2m30s") == 150);
        assert(Utils::ParseTime("-1m") == -60);
    }

    /* 3. Utils::HumanSize & FormatDuration */
    {
        assert(Utils::HumanSize(1) == "1 byte");
        assert(Utils::HumanSize(512) == "512bytes");
        assert(Utils::HumanSize(2048) == "2KB");
        assert(Utils::FormatDuration(3661) == "1:01:01");
    }

    /* 4. URLInfo::ParseUrlRealTime & ExtractPageMetadata */
    {
        assert(URLInfo::ParseUrlRealTime("https://youtu.be/abc123?t=1m30s") == 90);
        assert(URLInfo::ParseUrlRealTime("https://youtube.com/watch?v=abc&t=45") == 45);
        std::string html = "<html><head><title>Test Video</title></head></html>";
        assert(URLInfo::ExtractPageMetadata(html, "text/html", static_cast<int64_t>(html.size())) == "[URL] Test Video");
    }

    /* 5. Config + SourcemodConfig */
    {
        Config cfg("config");
        assert(cfg.Load());
        assert(cfg.Get("SMAPIServer").Get("Port").AsInt() == 27014);

        SourcemodConfig smCfg(cfg.Folder(), cfg);
        assert(smCfg.Load());
        auto flags = smCfg.FlagBitsToFlags(1u << 14);
        assert(flags.size() == 1 && flags[0] == "z");
        auto groups = smCfg.GetGroupsByFlags(1u << 14);
        auto highest = smCfg.GetHighestGroupLevel(groups);
        assert(highest.has_value() && highest->level == 6);
    }

    std::cout << "All VoxRelay unit tests passed!\n";
    return 0;
}
