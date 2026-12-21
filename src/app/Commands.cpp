#include "app/Commands.hpp"
#include "app/URLInfo.hpp"
#include "app/VoxRelay.hpp"
#include "audio/AudioManager.hpp"
#include "core/Logger.hpp"
#include "core/Process.hpp"
#include "core/Utils.hpp"
#include "net/HttpClient.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <regex>
#include <sstream>
#include <thread>
#include <unordered_set>

namespace voxrelay {

namespace {

const std::unordered_set<std::string>& ValidTtsLanguages() {
    static const std::unordered_set<std::string> kLangs = {
        "af", "ar", "bn", "bs", "ca", "cs", "cy", "da", "de", "el", "en", "eo",
        "es", "et", "fi", "fr", "gu", "hi", "hr", "hu", "hy", "id", "is", "it",
        "ja", "jw", "km", "kn", "ko", "la", "lv", "mk", "ml", "mr", "my", "ne",
        "nl", "no", "pl", "pt", "ro", "ru", "si", "sk", "sq", "sr", "su", "sv",
        "sw", "ta", "te", "th", "tl", "tr", "uk", "ur", "vi", "zh-CN", "zh-TW", "zh"
    };
    return kLangs;
}

std::string MakeTempFilePath(const std::string& ext) {
    static std::mt19937_64 rng{std::random_device{}()};
    uint64_t id = rng();
    auto dir = std::filesystem::temp_directory_path();
    return (dir / ("voxrelay_" + std::to_string(id) + ext)).string();
}

std::string FormatAccess(const Config& config, const std::shared_ptr<Player>& player) {
    std::ostringstream oss;
    oss << "#" << player->userId << " \"" << player->name << "\"(" << player->uniqueId
        << ") is level " << player->admin.level << " as " << player->admin.name << ".";

    std::string lvlKey = std::to_string(player->admin.level);
    const Json& limits = config.Get("AudioLimits");
    if (limits.Contains(lvlKey) && player->audioStorage) {
        int uses = static_cast<int>(limits.Get(lvlKey).Get("Uses").AsInt(-1));
        double totalTime = limits.Get(lvlKey).Get("TotalTime").AsDouble(-1.0);
        if (uses >= 0) {
            oss << " Uses: " << player->audioStorage->uses << "/" << uses;
        }
        if (totalTime >= 0.0) {
            oss << std::fixed << std::setprecision(2)
                << " Time: " << player->audioStorage->timeUsed << "/" << totalTime;
        }
    }
    return oss.str();
}

std::string DegreeToCardinal(double deg) {
    static const char* kDirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int idx = static_cast<int>(std::fmod((deg + 22.5) / 45.0, 8.0));
    if (idx < 0) idx += 8;
    return kDirs[idx];
}

std::string CleanWolfram(std::string text) {
    size_t pos = 0;
    while ((pos = text.find(" | ", pos)) != std::string::npos) {
        text.replace(pos, 3, ": ");
        pos += 2;
    }
    pos = 0;
    while ((pos = text.find('\n', pos)) != std::string::npos) {
        text.replace(pos, 1, " | ");
        pos += 3;
    }
    pos = 0;
    while ((pos = text.find("~~", pos)) != std::string::npos) {
        text.replace(pos, 2, " ~ ");
        pos += 3;
    }
    text = std::regex_replace(text, std::regex("[ ]{2,}"), " ");
    return Utils::Trim(text);
}

std::string ExtractXmlTags(const std::string& xml, const std::string& tag, std::vector<std::string>& out) {
    std::regex re("<" + tag + "[^>]*>([\\s\\S]*?)</" + tag + ">", std::regex::icase);
    auto begin = std::sregex_iterator(xml.begin(), xml.end(), re);
    auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        std::string val = Utils::Trim((*it)[1].str());
        if (!val.empty()) out.push_back(val);
    }
    return out.empty() ? "" : out[0];
}

std::string DownloadGoogleTts(const std::string& text,
                              const std::string& lang,
                              const std::string& tld,
                              const std::string& curlBin) {
    std::string outPath = MakeTempFilePath(".mp3");
    std::string url = "https://translate.google." + tld +
                      "/translate_tts?ie=UTF-8&client=tw-ob&tl=" + Utils::UrlEncode(lang) +
                      "&q=" + Utils::UrlEncode(text);
    if (!HttpClient::DownloadToFile(url, outPath, 10, "", curlBin)) {
        std::error_code ec;
        std::filesystem::remove(outPath, ec);
        return "";
    }
    return outPath;
}

std::string TranslateGoogleText(const std::string& text,
                                const std::string& targetLang,
                                const std::string& curlBin) {
    std::string url = "https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&tl=" +
                      Utils::UrlEncode(targetLang) + "&dt=t&q=" + Utils::UrlEncode(text);
    HttpResponse resp = HttpClient::Get(url, 8, "", 0, curlBin);
    if (!resp.ok || resp.body.empty()) return "";
    try {
        Json parsed = Json::Parse(resp.body);
        if (parsed.IsArray() && !parsed.Empty() && parsed.AsArray()[0].IsArray()) {
            std::string result;
            for (const auto& seg : parsed.AsArray()[0].AsArray()) {
                if (seg.IsArray() && !seg.Empty()) {
                    result += seg.AsArray()[0].AsString();
                }
            }
            return result;
        }
    } catch (...) {}
    return "";
}

const std::regex& YoutubeRegex() {
    static const std::regex kRe(
        R"(.*?(?:youtube\.com/\S*(?:(?:/e(?:mbed))?/|watch\?(?:\S*?&?v=))|youtu\.be/)([a-zA-Z0-9_-]{6,11}).*?)",
        std::regex::icase);
    return kRe;
}

/* Command implementations */

class URLFilterCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "URLFilter"; }
    int Order() const override { return 1; }

    void Init() override {
        level_ = -1;
        TriggerSpec spec;
        spec.kind = TriggerSpec::Kind::Regex;
        spec.pattern = std::regex(R"((https?://[^\s<>]+|www\.[^\s<>]+))", std::regex::icase);
        triggers_.push_back(std::move(spec));
    }

    int ExecuteRegex(const std::string& line, const std::smatch& match,
                     const std::shared_ptr<Player>&, std::string& rewrittenLine) override {
        std::string url = match[1].str();
        if (url.rfind("http", 0) != 0 && url.rfind("ftp", 0) != 0) {
            url = "http://" + url;
        }

        if (line.rfind("!yts ", 0) == 0 || line.rfind("!yt ", 0) == 0) {
            rewrittenLine = line;
            return 0;
        }

        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        int timeoutSec = static_cast<int>(app_.GetConfig().Get("Network").Get("HttpTimeoutSec").AsInt(5));

        if (line.rfind("!dec ", 0) == 0) {
            std::string txt = URLInfo::FetchUrlText(url, timeoutSec, curlBin);
            app_.SetLastUrl(url);
            if (!txt.empty()) {
                rewrittenLine = "!dec " + txt;
                return 0;
            }
        }

        std::thread([this, url, timeoutSec, curlBin]() {
            std::string meta = URLInfo::FetchUrlMetadata(url, timeoutSec, curlBin);
            if (!meta.empty()) {
                app_.SayChat(meta);
            }
            app_.SetLastUrl(url);
        }).detach();

        return -1;
    }
};

class AccessCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Access"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckChatCooldown(player)) return -1;
        if (Utils::ToLower(cmd) == "!access") {
            if (!args.empty()) return -1;
            app_.SayChat(FormatAccess(app_.GetConfig(), player), player);
        }
        return 0;
    }
};

class WhoCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Who"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>&) override {
        int count = 0;
        std::string cmdLow = Utils::ToLower(cmd);
        std::string queryLow = Utils::ToLower(args);

        if (cmdLow == "!who") {
            for (const auto& p : playerManager_.AllPlayers()) {
                if (Utils::ToLower(p->name).find(queryLow) != std::string::npos) {
                    app_.SayChat(FormatAccess(app_.GetConfig(), p));
                    if (++count >= 3) break;
                }
            }
        } else if (cmdLow == "!whois") {
            for (const auto& adm : accessManager_.Admins()) {
                if (Utils::ToLower(adm.name).find(queryLow) != std::string::npos) {
                    auto online = playerManager_.FindUniqueId(adm.uniqueId);
                    if (online) {
                        app_.SayChat(FormatAccess(app_.GetConfig(), online));
                    } else {
                        app_.SayChat("#? \"" + adm.name + "\"(" + adm.uniqueId +
                                     ") is level " + std::to_string(adm.level) + " is currently offline.");
                    }
                    if (++count >= 3) break;
                }
            }
        }
        return 0;
    }
};

class WolframAlphaCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "WolframAlpha"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        std::string apiKey = app_.GetConfig().Get("WolframAPIKey").AsString();
        if (apiKey.empty()) {
            app_.SayPrivate(player, "WolframAlpha is not configured (API key missing)");
            return 1;
        }
        if (CheckChatCooldown(player) || CheckDisabled(player)) return -1;

        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        std::string url = "http://api.wolframalpha.com/v2/query?input=" +
                          Utils::UrlEncode(args) + "&appid=" + Utils::UrlEncode(apiKey);
        HttpResponse resp = HttpClient::Get(url, 10, "", 0, curlBin);
        if (!resp.ok || resp.body.empty()) return 1;

        std::vector<std::string> pods;
        ExtractXmlTags(resp.body, "plaintext", pods);
        if (pods.empty()) {
            std::vector<std::string> dym;
            ExtractXmlTags(resp.body, "didyoumean", dym);
            if (dym.empty()) {
                app_.SayChat("Sorry, couldn't understand the question.", player);
                return 3;
            }
            std::string opts;
            for (size_t i = 0; i < dym.size(); ++i) {
                if (i > 0) opts += " or ";
                opts += "\"" + dym[i] + "\"";
            }
            app_.SayChat("Did you mean " + opts + "?", player);
            return 0;
        }
        if (pods.size() == 1) {
            app_.SayChat(CleanWolfram(pods[0]), player);
        } else {
            app_.SayChat(CleanWolfram(pods[0]) + " = " + CleanWolfram(pods[1]), player);
        }
        return 0;
    }
};

class UrbanDictionaryCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "UrbanDictionary"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckChatCooldown(player) || CheckDisabled(player)) return -1;
        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        std::string url = "https://api.urbandictionary.com/v0/define?term=" + Utils::UrlEncode(args);
        HttpResponse resp = HttpClient::Get(url, 5, "", 0, curlBin);
        if (!resp.ok || resp.body.empty()) return 1;

        try {
            Json data = Json::Parse(resp.body);
            const Json& list = data.Get("list");
            if (!list.IsArray() || list.Empty()) {
                app_.SayChat("[UB] No definition found for: " + args, player);
                return 4;
            }
            const Json& item = list.AsArray()[0];
            std::ostringstream oss;
            oss << "[UD] " << item.Get("word").AsString()
                << " (" << item.Get("thumbs_up").AsInt(0) << "/" << item.Get("thumbs_down").AsInt(0) << "): "
                << item.Get("definition").AsString() << "\n" << item.Get("example").AsString();
            app_.SayChat(oss.str(), player);
        } catch (...) {
            return 3;
        }
        return 0;
    }
};

class OpenWeatherCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "OpenWeather"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckChatCooldown(player) || CheckDisabled(player)) return -1;
        std::string apiKey = app_.GetConfig().Get("OpenWeatherAPIKey").AsString();
        if (apiKey.empty()) {
            app_.SayPrivate(player, "OpenWeather is not configured (API key missing)");
            return 1;
        }

        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        std::string search;
        if (args.empty()) {
            std::string ip = player->address;
            size_t colon = ip.find(':');
            if (colon != std::string::npos) ip.resize(colon);
            std::string fallbackApi = app_.GetConfig().Get("GeoIP").Get("FallbackApi").AsString("http://ip-api.com/json/");
            HttpResponse geo = HttpClient::Get(fallbackApi + ip, 5, "", 0, curlBin);
            if (!geo.ok) return 2;
            try {
                Json gj = Json::Parse(geo.body);
                search = "lat=" + std::to_string(gj.Get("lat").AsDouble(0.0)) +
                         "&lon=" + std::to_string(gj.Get("lon").AsDouble(0.0));
            } catch (...) {
                return 2;
            }
        } else {
            search = "q=" + Utils::UrlEncode(args);
        }

        std::string url = "https://api.openweathermap.org/data/2.5/weather?APPID=" +
                          Utils::UrlEncode(apiKey) + "&units=metric&" + search;
        HttpResponse resp = HttpClient::Get(url, 5, "", 0, curlBin);
        if (!resp.ok || resp.body.empty()) return 2;

        try {
            Json data = Json::Parse(resp.body);
            if (data.Get("cod").AsInt(0) != 200) {
                app_.SayPrivate(player, "[OW] " + data.Get("message").AsString("Error"));
                return 5;
            }
            std::string windDir = data.Get("wind").Contains("deg")
                ? DegreeToCardinal(data.Get("wind").Get("deg").AsDouble(0.0))
                : "?";
            int64_t tz = data.Get("timezone").AsInt(0);
            std::string tzStr = (tz > 0 ? "+" : "") + std::to_string(tz / 3600);
            if (tz % 3600 != 0) tzStr += ":" + std::to_string(std::abs(tz % 3600) / 60);

            std::string wMain = data.Get("weather").IsArray() && !data.Get("weather").Empty()
                ? data.Get("weather").AsArray()[0].Get("main").AsString() : "";
            std::string wDesc = data.Get("weather").IsArray() && !data.Get("weather").Empty()
                ? data.Get("weather").AsArray()[0].Get("description").AsString() : "";

            std::ostringstream oss;
            oss << "[" << data.Get("name").AsString() << ", " << data.Get("sys").Get("country").AsString()
                << "](UTC" << tzStr << ") " << data.Get("main").Get("temp").AsDouble(0.0) << "C ("
                << data.Get("main").Get("temp_min").AsDouble(0.0) << "/"
                << data.Get("main").Get("temp_max").AsDouble(0.0) << ") "
                << wMain << ": " << wDesc << " | Wind " << windDir << " "
                << data.Get("wind").Get("speed").AsDouble(0.0) << "kph | Clouds: "
                << data.Get("clouds").Get("all").AsInt(0) << "% | Humidity: "
                << data.Get("main").Get("humidity").AsInt(0) << "%";
            app_.SayChat(oss.str(), player);
        } catch (...) {
            return 3;
        }
        return 0;
    }
};

class WUndergroundCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "WUnderground"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        std::string apiKey = app_.GetConfig().Get("WundergroundAPIKey").AsString();
        if (apiKey.empty()) {
            app_.SayPrivate(player, "Wunderground is not configured (API key missing)");
            return 1;
        }
        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        std::string search;
        std::string additional;
        if (args.empty()) {
            std::string ip = player->address;
            size_t colon = ip.find(':');
            if (colon != std::string::npos) ip.resize(colon);
            search = "autoip";
            additional = "?geo_ip=" + ip;
        } else {
            search = Utils::UrlEncode(args);
        }

        std::string url = "http://api.wunderground.com/api/" + apiKey + "/conditions/q/" + search + ".json" + additional;
        HttpResponse resp = HttpClient::Get(url, 5, "", 0, curlBin);
        if (!resp.ok || resp.body.empty()) {
            app_.SayPrivate(player, "Failed to retrieve data from the wunderground api");
            return 2;
        }
        try {
            Json data = Json::Parse(resp.body);
            if (data.Get("response").Contains("error")) {
                app_.SayPrivate(player, "[WU] " + data.Get("response").Get("error").Get("description").AsString() + ".");
                return 5;
            }
            const Json& obs = data.Get("current_observation");
            if (!obs.IsObject()) return 6;
            const Json& loc = obs.Get("display_location");
            std::string region = loc.Get("state").AsString();
            if (region.empty()) region = loc.Get("country_iso3166").AsString();
            std::ostringstream oss;
            oss << "[" << loc.Get("city").AsString() << ", " << region << "] "
                << obs.Get("temp_c").AsDouble(0.0) << "C (" << obs.Get("temp_f").AsDouble(0.0) << "F) "
                << obs.Get("weather").AsString() << " | Wind " << obs.Get("wind_dir").AsString()
                << " " << obs.Get("wind_kph").AsDouble(0.0) << "kph (" << obs.Get("wind_mph").AsDouble(0.0)
                << "mph) | Humidity: " << obs.Get("relative_humidity").AsString();
            app_.SayChat(oss.str());
        } catch (...) {
            app_.SayPrivate(player, "Failed to retrieve data from the wunderground api");
            return 1;
        }
        return 0;
    }
};

class VoteDisableCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "VoteDisable"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        if (app_.DisabledLevel() > 0) {
            app_.SayPrivate(player, "VoxRelay is already disabled for the duration of this map.");
            return -1;
        }
        size_t have = app_.AddDisableVote(player->uniqueId);
        int ratio = static_cast<int>(GetCommandConfig().Get("parameters").Get("vote_ratio").AsInt(5));
        if (ratio <= 0) ratio = 5;
        int needed = playerManager_.PlayerCount() / ratio;
        if (static_cast<int>(have) >= needed) {
            app_.SayChat("VoxRelay has been disabled for the duration of this map.");
            app_.SetDisabledLevel(6);
        } else {
            app_.SayPrivate(player, "VoxRelay needs " + std::to_string(needed - static_cast<int>(have)) +
                            " more disable votes to be disabled.");
        }
        return 0;
    }
};

class VoiceTriggerCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "VoiceTrigger"; }

    void Setup() override {
        for (const auto& kv : triggerManager_.VoiceTriggers()) {
            TriggerSpec spec;
            spec.kind = TriggerSpec::Kind::Exact;
            spec.text = kv.first;
            triggers_.push_back(std::move(spec));
        }
    }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;
        std::string sound = ResolveSoundPath(player, Utils::ToLower(cmd), Utils::ToLower(args));
        if (sound.empty()) return 1;

        std::string fullPath = std::filesystem::absolute(
            std::filesystem::path(triggerManager_.SoundPath()) / sound).string();
        auto clip = audioManager_.CreateClip(player, fullPath);
        if (!clip) return 1;
        return clip->Play() ? 0 : 1;
    }

protected:
    virtual std::string ResolveSoundPath(const std::shared_ptr<Player>& player,
                                         const std::string& trigger,
                                         const std::string& input) {
        if (!triggerManager_.HasTrigger(trigger)) return "";
        int playerLevel = player->admin.level;
        int reservedLevel = static_cast<int>(app_.GetConfig().Get("Command").Get("VoiceTriggerReserved").Get("level").AsInt(2));
        if (!trigger.empty() && (trigger[0] == '_' || trigger[0] == '#')) {
            if (playerLevel < reservedLevel) {
                app_.SayPrivate(player, "Trigger '" + trigger + "' requires level " +
                                std::to_string(reservedLevel) + " or higher. Your current level is " +
                                std::to_string(playerLevel) + ".");
                return "";
            }
        }
        int vtLevel = static_cast<int>(app_.GetConfig().Get("Command").Get("VoiceTrigger").Get("level").AsInt(2));
        if (playerLevel < vtLevel) {
            app_.SayPrivate(player, "Voice triggers require level " + std::to_string(vtLevel) +
                            " or higher. Your current level is " + std::to_string(playerLevel) + ".");
            return "";
        }

        auto sounds = triggerManager_.GetSounds(trigger);
        if (sounds.empty()) return "";
        if (sounds.size() == 1) return sounds[0];

        if (!input.empty()) {
            try {
                size_t idx = 0;
                int num = std::stoi(input, &idx);
                if (idx == input.size()) {
                    if (num >= 1 && num <= static_cast<int>(sounds.size())) {
                        return sounds[static_cast<size_t>(num - 1)];
                    }
                    app_.SayPrivate(player, "Number " + std::to_string(num) +
                                    " is out of range. Choose 1-" + std::to_string(sounds.size()) +
                                    " for '" + trigger + "'.");
                    return "";
                }
            } catch (...) {}

            bool searchOnly = !input.empty() && input[0] == '?';
            std::string term = searchOnly ? input.substr(1) : input;
            std::vector<std::pair<std::string, std::string>> matches;
            std::vector<std::string> allNames;
            for (const auto& s : sounds) {
                std::string stem = std::filesystem::path(s).stem().string();
                allNames.push_back(stem);
                if (!term.empty() && Utils::ToLower(stem).find(term) != std::string::npos) {
                    matches.emplace_back(stem, s);
                }
            }
            if (!matches.empty()) {
                std::sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) {
                    return a.first.size() < b.first.size();
                });
                if (searchOnly) {
                    std::string joined;
                    for (size_t i = 0; i < matches.size() && i < 10; ++i) {
                        if (i > 0) joined += ", ";
                        joined += matches[i].first;
                    }
                    app_.SayPrivate(player, "Found " + std::to_string(matches.size()) +
                                    " matches for '" + term + "' in '" + trigger + "': " + joined);
                    return "";
                }
                if (matches.size() > 1) {
                    std::string joined;
                    for (size_t i = 0; i < matches.size() && i < 5; ++i) {
                        if (i > 0) joined += ", ";
                        joined += matches[i].first;
                    }
                    app_.SayPrivate(player, "Multiple matches found for '" + term + "': " + joined +
                                    ". Using '" + matches[0].first + "'.");
                }
                return matches[0].second;
            }
            if (!searchOnly) {
                app_.SayPrivate(player, "No matches found for '" + term + "' in '" + trigger + "'.");
            }
            std::string avail;
            for (size_t i = 0; i < allNames.size() && i < 15; ++i) {
                if (i > 0) avail += ", ";
                avail += allNames[i];
            }
            if (allNames.size() > 15) avail += "...";
            app_.SayPrivate(player, "Available sounds for '" + trigger + "': " + avail);
            return "";
        }

        static std::mt19937 rng{std::random_device{}()};
        std::uniform_int_distribution<size_t> dist(0, sounds.size() - 1);
        return sounds[dist(rng)];
    }
};

class RandomCommand : public VoiceTriggerCommand {
public:
    using VoiceTriggerCommand::VoiceTriggerCommand;
    std::string Name() const override { return "Random"; }
    void Setup() override {}

protected:
    std::string ResolveSoundPath(const std::shared_ptr<Player>&,
                                 const std::string&,
                                 const std::string&) override {
        auto all = triggerManager_.VoiceTriggers();
        if (all.empty()) return "";
        static std::mt19937 rng{std::random_device{}()};
        std::uniform_int_distribution<size_t> dist(0, all.size() - 1);
        auto it = all.begin();
        std::advance(it, static_cast<ptrdiff_t>(dist(rng)));
        const auto& sounds = it->second;
        if (sounds.empty()) return "";
        std::uniform_int_distribution<size_t> sdist(0, sounds.size() - 1);
        return sounds[sdist(rng)];
    }
};

class SearchCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Search"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        std::string query = Utils::ToLower(args);
        std::vector<std::string> res;
        for (const auto& kv : triggerManager_.VoiceTriggers()) {
            if (Utils::ToLower(kv.first).find(query) != std::string::npos) {
                res.push_back(kv.first);
            }
        }
        std::string joined;
        for (size_t i = 0; i < res.size(); ++i) {
            if (i > 0) joined += ", ";
            joined += res[i];
        }
        app_.SayPrivate(player, std::to_string(res.size()) + " results: " + joined);
        return 0;
    }
};

class PlayMusicCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "PlayMusic"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;
        std::string url = Utils::Trim(args);
        if (url.empty()) return 1;

        int realTime = URLInfo::ParseUrlRealTime(url);
        if (std::regex_search(url, YoutubeRegex())) {
            const Json& ytCfg = app_.GetConfig().Get("Command").Get("YouTubeSearch").Get("parameters");
            std::string proxy = ytCfg.Get("proxy").AsString();
            std::string cookies = ytCfg.Get("cookies").AsString();
            std::string ytDlpBin = app_.GetConfig().Get("Tools").Get("YtDlpPath").AsString("yt-dlp");

            auto info = URLInfo::GetYoutubeInfo(url, proxy, cookies, ytDlpBin);
            if (info.has_value()) {
                if ((info->Get("extractor_key").AsString() == "YoutubeSearch" || info->Contains("entries")) &&
                    info->Get("entries").IsArray()) {
                    info = URLInfo::GetFirstValidEntry(info->Get("entries").AsArray(), proxy, cookies, ytDlpBin);
                }
                if (info.has_value()) {
                    std::string streamUrl = URLInfo::GetAudioStreamUrl(*info, proxy, cookies, ytDlpBin);
                    if (!streamUrl.empty()) {
                        app_.SayChat("Found: " + info->Get("title").AsString("Unknown"));
                        url = streamUrl;
                    }
                }
            }
        }

        auto clip = audioManager_.CreateClip(player, url);
        if (!clip) return 1;
        return clip->Play(realTime) ? 0 : 1;
    }
};

class YouTubeSearchCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "YouTubeSearch"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;

        const Json& params = GetCommandConfig().Get("parameters");
        double cooldown = params.Get("cooldown").AsDouble(5.0);
        double now = Utils::MonotonicSeconds();
        std::string userKey = !player->uniqueId.empty() ? player->uniqueId : std::to_string(player->userId);

        {
            std::lock_guard<std::mutex> lock(cdMutex_);
            auto it = lastUsed_.find(userKey);
            if (it != lastUsed_.end()) {
                double elapsed = now - it->second;
                if (elapsed < cooldown && player->admin.level < 5) {
                    std::ostringstream oss;
                    oss << std::fixed << std::setprecision(1)
                        << "Please wait " << (cooldown - elapsed) << "s before searching YouTube again.";
                    app_.SayPrivate(player, oss.str());
                    return 1;
                }
            }
            lastUsed_[userKey] = now;
        }

        std::string proxy = params.Get("proxy").AsString();
        std::string cookies = params.Get("cookies").AsString();
        std::string ytDlpBin = app_.GetConfig().Get("Tools").Get("YtDlpPath").AsString("yt-dlp");

        std::string input = Utils::Trim(args);
        if (input.empty()) return 1;

        std::string inputUrl;
        std::string inputLow = Utils::ToLower(input);
        if (std::regex_search(input, YoutubeRegex()) ||
            inputLow.find("youtube.com") != std::string::npos ||
            inputLow.find("youtu.be") != std::string::npos) {
            inputUrl = input;
        } else if (inputLow.rfind("ytsearch:", 0) == 0 || inputLow.rfind("ytsearch1:", 0) == 0) {
            inputUrl = input;
        } else {
            inputUrl = "ytsearch1:" + input;
        }

        int realTime = URLInfo::ParseUrlRealTime(inputUrl);
        auto info = URLInfo::GetYoutubeInfo(inputUrl, proxy, cookies, ytDlpBin);
        if (!info.has_value()) {
            app_.SayPrivate(player, "Error retrieving YouTube metadata.");
            return 1;
        }

        if (!info->Contains("title") && info->Contains("url")) {
            info = URLInfo::GetYoutubeInfo(info->Get("url").AsString(), proxy, cookies, ytDlpBin);
            if (!info.has_value()) {
                app_.SayPrivate(player, "Error retrieving YouTube metadata.");
                return 1;
            }
        }
        if ((info->Get("extractor_key").AsString() == "YoutubeSearch" || info->Contains("entries")) &&
            info->Get("entries").IsArray() && !info->Get("entries").Empty()) {
            info = URLInfo::GetFirstValidEntry(info->Get("entries").AsArray(), proxy, cookies, ytDlpBin);
            if (!info.has_value()) {
                app_.SayPrivate(player, "No compatible youtube video found, try something else.");
                return 1;
            }
        }

        std::string title = info->Get("title").AsString("Unknown Title");
        std::string streamUrl = URLInfo::GetAudioStreamUrl(*info, proxy, cookies, ytDlpBin);
        if (streamUrl.empty()) {
            app_.SayPrivate(player, "Error resolving direct audio stream.");
            return 1;
        }

        const Json& banned = params.Get("keywords_banned");
        if (banned.IsArray()) {
            std::string titleLow = Utils::ToLower(title);
            for (const auto& kw : banned.AsArray()) {
                std::string kwLow = Utils::ToLower(kw.AsString());
                if (!kwLow.empty() && titleLow.find(kwLow) != std::string::npos) {
                    app_.SayChat("{orange}[YouTube]{default} " + title + " has been flagged as inappropriate content, skipping");
                    return 1;
                }
            }
        }

        std::string dur = Utils::FormatDuration(info->Get("duration").AsInt(0));
        int64_t views = info->Get("view_count").AsInt(0);
        app_.SayChat("{lime}[YouTube]{default} " + title + " | " + dur + " | " + std::to_string(views));

        auto clip = audioManager_.CreateClip(player, streamUrl);
        if (!clip) {
            app_.SayPrivate(player, "Failed to create audio clip for playback.");
            return 1;
        }
        app_.SetLastUrl(streamUrl);
        return clip->Play(realTime) ? 0 : 1;
    }

private:
    std::mutex cdMutex_;
    std::unordered_map<std::string, double> lastUsed_;
};

class SayCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Say"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;
        if (args.empty()) return 1;

        const Json& def = GetCommandConfig().Get("parameters").Get("default");
        std::string lang = def.Get("language").AsString("en");
        std::string tld = def.Get("tld").AsString("com");
        if (cmd.size() > 4) {
            lang = cmd.substr(4);
        }
        if (ValidTtsLanguages().find(lang) == ValidTtsLanguages().end()) return 1;

        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        std::thread([this, player, lang, tld, args, curlBin]() {
            std::string tmpFile = DownloadGoogleTts(args, lang, tld, curlBin);
            if (tmpFile.empty()) return;
            auto clip = audioManager_.CreateClip(player, tmpFile);
            if (!clip || !clip->Play()) {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
                return;
            }
            clip->GetAudioPlayer()->AddStopCallback([tmpFile]() {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
            });
        }).detach();
        return 0;
    }
};

class TranslateSayCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "TranslateSay"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;
        if (args.empty()) return 1;
        if (Utils::ToLower(cmd).rfind("!tsay", 0) != 0) return 1;

        std::string targetLang = cmd.substr(5);
        std::string tld = GetCommandConfig().Get("parameters").Get("default").Get("tld").AsString("com");
        if (ValidTtsLanguages().find(targetLang) == ValidTtsLanguages().end()) {
            app_.SayPrivate(player, "{darkred}[TranslateSay]{default} Language '" + targetLang + "' not supported.");
            return 1;
        }

        std::string curlBin = app_.GetConfig().Get("Tools").Get("CurlPath").AsString("curl");
        std::thread([this, player, targetLang, tld, args, curlBin]() {
            std::string translated = TranslateGoogleText(args, targetLang, curlBin);
            if (translated.empty()) {
                app_.SayPrivate(player, "Translation failed.");
                return;
            }
            std::string tmpFile = DownloadGoogleTts(translated, targetLang, tld, curlBin);
            if (tmpFile.empty()) {
                app_.SayPrivate(player, "TTS failed.");
                return;
            }
            auto clip = audioManager_.CreateClip(player, tmpFile);
            if (!clip || !clip->Play()) {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
                return;
            }
            clip->GetAudioPlayer()->AddStopCallback([tmpFile]() {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
            });
        }).detach();
        return 0;
    }
};

class DECTalkCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "DECTalk"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;
        if (args.empty()) return 1;

        std::string decDir = app_.GetConfig().Get("DECTalk").Get("Path").AsString("dectalk");
        std::string sayFile = app_.GetConfig().Get("DECTalk").Get("SayFilename").AsString("say");
        std::string decExe = (std::filesystem::absolute(decDir) / sayFile).string();

        std::thread([this, player, decDir, decExe, args]() {
            std::string tmpFile = MakeTempFilePath(".wav");
            std::string payload = "[:phoneme on]" + args;
            ProcessResult pr = ChildProcess::RunCapture({decExe, "-fo", tmpFile}, payload, decDir);
            if (pr.exitCode != 0) {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
                return;
            }
            auto clip = audioManager_.CreateClip(player, tmpFile);
            if (!clip || !clip->Play(std::nullopt, {"-af", "volume=10dB"})) {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
                return;
            }
            clip->GetAudioPlayer()->AddStopCallback([tmpFile]() {
                std::error_code ec;
                std::filesystem::remove(tmpFile, ec);
            });
        }).detach();
        return 0;
    }
};

class StopCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Stop"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        audioManager_.Stop(player, args);
        return 0;
    }
};

class StopAllCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "StopAll"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        int requiredLevel = static_cast<int>(GetCommandConfig().Get("level").AsInt(10));
        if (player->admin.level < requiredLevel) {
            app_.SayPrivate(player, "{darkred}[VoxRelay]{default} This command requires level " +
                            std::to_string(requiredLevel) + " or higher. Your level is " +
                            std::to_string(player->admin.level) + ".");
            return 1;
        }
        size_t count = audioManager_.StopAll();
        app_.GetActivityLogger().LogAdminAction(app_.CurrentMap(), player->name, player->uniqueId,
                                                "stopall", "Stopped " + std::to_string(count) + " clips");
        app_.SayChat("{cyan}[VoxRelay]{default} All audio (" + std::to_string(count) +
                     " clips) stopped by " + player->name + ".");
        return 0;
    }
};

class EnableCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Enable"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        int disabled = app_.DisabledLevel();
        if (disabled > 0) {
            if (disabled > player->admin.level) {
                app_.SayPrivate(player, "You don't have access to enable VoxRelay, since it was disabled by a higher level user.");
                return 1;
            }
            app_.SayChat("VoxRelay has been enabled for the duration of this map - Type !disable to disable it again.");
            app_.SetDisabledLevel(0);
        } else {
            app_.SayChat("VoxRelay is already enabled.");
        }
        return 0;
    }
};

class DisableCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Disable"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        int disabled = app_.DisabledLevel();
        if (disabled == 0) {
            app_.SayChat("VoxRelay has been disabled for the duration of this map - Type !enable to enable it again.");
            app_.SetDisabledLevel(player->admin.level);
        } else {
            app_.SayChat("VoxRelay is already disabled.");
        }
        return 0;
    }
};

class AdminAccessCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "AdminAccess"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& adminPlayer) override {
        if (args.empty()) return -1;
        std::string low = Utils::ToLower(args);

        if (low == "reload") {
            accessManager_.Load();
            for (auto& p : playerManager_.AllPlayers()) {
                auto adm = accessManager_.GetAdmin(p->uniqueId);
                if (adm.has_value()) p->admin = *adm;
            }
            app_.SayChat("Loaded access list with " + std::to_string(accessManager_.Admins().size()) + " users");
            return 0;
        }
        if (low == "save") {
            accessManager_.Save();
            app_.SayChat("Saved access list with " + std::to_string(accessManager_.Admins().size()) + " users");
            return 0;
        }

        std::string buffer = args;
        std::string regName;
        bool hasRegName = false;
        std::string levelParsed;

        size_t asPos = buffer.find(" as ");
        if (asPos != std::string::npos) {
            std::string right = buffer.substr(asPos + 4);
            size_t lastSp = right.rfind(' ');
            if (lastSp == std::string::npos) return 1;
            regName = Utils::Trim(right.substr(0, lastSp));
            levelParsed = Utils::Trim(right.substr(lastSp + 1));
            buffer = Utils::Trim(buffer.substr(0, asPos));
            hasRegName = true;
        } else {
            size_t lastSp = buffer.rfind(' ');
            if (lastSp == std::string::npos) return 2;
            levelParsed = Utils::Trim(buffer.substr(lastSp + 1));
            buffer = Utils::Trim(buffer.substr(0, lastSp));
        }

        std::shared_ptr<Player> target;
        if (!buffer.empty() && buffer[0] == '#') {
            try {
                target = playerManager_.FindUserId(std::stoi(buffer.substr(1)));
            } catch (...) {}
        } else {
            std::string qLow = Utils::ToLower(buffer);
            for (const auto& p : playerManager_.AllPlayers()) {
                if (Utils::ToLower(p->name).find(qLow) != std::string::npos) {
                    target = p;
                    break;
                }
            }
        }

        if (!target) {
            app_.SayChat("Couldn't find user: " + buffer);
            return 3;
        }

        if (Utils::ToLower(levelParsed) == "revoke") {
            if (target->admin.level >= adminPlayer->admin.level) {
                app_.SayChat("Trying to revoke level " + std::to_string(target->admin.level) +
                             ", which is higher or equal than your level (" + std::to_string(adminPlayer->admin.level) + ")");
                return 6;
            }
            app_.SayChat("Removed \"" + target->name + "\"(" + target->uniqueId + ") from access list (was " +
                         target->admin.name + " with level " + std::to_string(target->admin.level) + ")");
            target->admin.name = "Revoked";
            target->admin.level = 0;
            target->admin.uniqueId = target->uniqueId;
            accessManager_.SetAdmin(target->uniqueId, target->admin);
            return 0;
        }

        int newLevel = 0;
        try {
            newLevel = std::stoi(levelParsed);
        } catch (...) {
            return 2;
        }

        if (newLevel >= adminPlayer->admin.level) {
            app_.SayChat("Trying to assign level " + std::to_string(newLevel) +
                         ", which is higher or equal than your level (" + std::to_string(adminPlayer->admin.level) + ")");
            return 4;
        }
        if (target->admin.level >= adminPlayer->admin.level && adminPlayer->userId != target->userId) {
            app_.SayChat("Trying to modify level " + std::to_string(target->admin.level) +
                         ", which is higher or equal than your level (" + std::to_string(adminPlayer->admin.level) + ")");
            return 5;
        }

        if (hasRegName) {
            app_.SayChat("Changed \"" + target->name + "\"(" + target->uniqueId + ") as " + target->admin.name +
                         " level/name from " + std::to_string(target->admin.level) + " to " +
                         std::to_string(newLevel) + " as " + regName);
            target->admin.name = regName;
        } else {
            app_.SayChat("Changed \"" + target->name + "\"(" + target->uniqueId + ") as " + target->admin.name +
                         " level from " + std::to_string(target->admin.level) + " to " + std::to_string(newLevel));
        }

        target->admin.level = newLevel;
        accessManager_.SetAdmin(target->uniqueId, target->admin);
        return 0;
    }
};

class ReloadCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Reload"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        int requiredLevel = static_cast<int>(GetCommandConfig().Get("level").AsInt(3));
        if (player->admin.level < requiredLevel) {
            app_.SayPrivate(player, "This command requires level " + std::to_string(requiredLevel) +
                            " or higher. Your level is " + std::to_string(player->admin.level) + ".");
            return 1;
        }
        app_.Reload();
        app_.GetActivityLogger().LogAdminAction(app_.CurrentMap(), player->name, player->uniqueId,
                                                "reload", "Full config and cache reload");
        app_.SayPrivate(player, "VoxRelay configuration and cache have been reloaded (config, triggers, admins, bans, queue, history).");
        return 0;
    }
};

class ExecCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Exec"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>&) override {
        try {
            Json val = Json::Parse(args);
            app_.SayChat(val.Dump(-1));
        } catch (const std::exception& ex) {
            app_.SayChat(std::string("Error: ") + ex.what());
            return 1;
        }
        return 0;
    }
};

class QueueCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Queue"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (CheckDisabled(player)) return -1;
        std::string trimmed = Utils::Trim(args);
        if (trimmed.empty()) {
            auto q = audioManager_.QueueSnapshot();
            if (q.empty()) {
                app_.SayPrivate(player, "Audio queue is empty.");
                return 0;
            }
            std::ostringstream oss;
            oss << "Queue (" << q.size() << "): ";
            for (size_t i = 0; i < q.size() && i < 5; ++i) {
                if (i > 0) oss << " | ";
                oss << (i + 1) << ". " << q[i].title;
            }
            app_.SayPrivate(player, oss.str());
            return 0;
        }

        int realTime = URLInfo::ParseUrlRealTime(trimmed);
        std::string url = trimmed;
        std::string title = trimmed;

        if (std::regex_search(url, YoutubeRegex())) {
            const Json& ytCfg = app_.GetConfig().Get("Command").Get("YouTubeSearch").Get("parameters");
            std::string proxy = ytCfg.Get("proxy").AsString();
            std::string cookies = ytCfg.Get("cookies").AsString();
            std::string ytDlpBin = app_.GetConfig().Get("Tools").Get("YtDlpPath").AsString("yt-dlp");

            auto info = URLInfo::GetYoutubeInfo(url, proxy, cookies, ytDlpBin);
            if (info.has_value()) {
                title = info->Get("title").AsString(trimmed);
                std::string streamUrl = URLInfo::GetAudioStreamUrl(*info, proxy, cookies, ytDlpBin);
                if (!streamUrl.empty()) url = streamUrl;
            }
        }

        size_t pos = audioManager_.Enqueue(player, url, title, realTime);
        if (pos == 0) {
            app_.SayChat("Playing now: " + title);
        } else {
            app_.SayChat("Queued #" + std::to_string(pos) + ": " + title);
        }
        return 0;
    }
};

class SkipCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Skip"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        if (audioManager_.SkipCurrent()) {
            app_.SayChat("Skipped current audio track (by " + player->name + ").");
        } else {
            app_.SayPrivate(player, "Nothing is currently playing.");
        }
        return 0;
    }
};

class ClearQueueCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "ClearQueue"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        size_t cleared = audioManager_.ClearQueue();
        app_.SayChat("Cleared " + std::to_string(cleared) + " queued track(s) (by " + player->name + ").");
        return 0;
    }
};

class AudioFxCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "AudioFx"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player) override {
        std::string cmdLow = Utils::ToLower(cmd);
        AudioFxSettings fx = audioManager_.GetFx();

        if (cmdLow == "!fxreset") {
            audioManager_.SetFx(AudioFxSettings{});
            app_.SayChat("Audio FX reset to defaults (volume=1.0, pitch=1.0, speed=1.0, bass=0dB).");
            return 0;
        }

        if (args.empty()) {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2)
                << "Current Audio FX: volume=" << fx.volume
                << " | pitch=" << fx.pitch
                << " | speed=" << fx.speed
                << " | bass=" << fx.bassBoostDb << "dB";
            app_.SayPrivate(player, oss.str());
            return 0;
        }

        double val = 1.0;
        try {
            val = std::stod(args);
        } catch (...) {
            app_.SayPrivate(player, "Invalid numeric value: " + args);
            return 1;
        }

        if (cmdLow == "!volume") {
            fx.volume = std::clamp(val, 0.1, 2.0);
        } else if (cmdLow == "!pitch") {
            fx.pitch = std::clamp(val, 0.5, 2.0);
        } else if (cmdLow == "!speed") {
            fx.speed = std::clamp(val, 0.5, 2.0);
        } else if (cmdLow == "!bass") {
            fx.bassBoostDb = std::clamp(val, 0.0, 25.0);
        }
        audioManager_.SetFx(fx);
        app_.SayChat("Updated " + cmdLow.substr(1) + " to " + args + " (applies to next clip).");
        return 0;
    }
};

class HistoryCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "History"; }

    int Execute(const std::string& cmd, const std::string&, const std::shared_ptr<Player>& player) override {
        if (Utils::ToLower(cmd) == "!replay") {
            if (CheckDisabled(player)) return -1;
            auto last = audioManager_.LastPlayed();
            if (!last.has_value()) {
                app_.SayPrivate(player, "No playback history yet.");
                return 1;
            }
            auto clip = audioManager_.CreateClip(player, last->uri, last->title);
            if (!clip) return 1;
            app_.SayChat("Replaying: " + last->title);
            return clip->Play() ? 0 : 1;
        }

        auto hist = audioManager_.RecentHistory(5);
        if (hist.empty()) {
            app_.SayPrivate(player, "No playback history yet.");
            return 0;
        }
        std::ostringstream oss;
        oss << "Recent tracks: ";
        for (size_t i = 0; i < hist.size(); ++i) {
            if (i > 0) oss << " | ";
            oss << (i + 1) << ". " << hist[i].title << " (" << hist[i].playerName << ")";
        }
        app_.SayPrivate(player, oss.str());
        return 0;
    }
};

class ServerCmdCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "ServerCmd"; }

    int Execute(const std::string&, const std::string& args, const std::shared_ptr<Player>& player) override {
        if (args.empty()) return 1;
        app_.GetSourceModAPI().ServerCommand(args);
        app_.SayPrivate(player, "Executed server command: " + args);
        return 0;
    }
};

class PlayersCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "Players"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        auto all = playerManager_.AllPlayers();
        std::ostringstream oss;
        oss << "Online players (" << all.size() << "): ";
        for (size_t i = 0; i < all.size() && i < 15; ++i) {
            if (i > 0) oss << ", ";
            oss << "#" << all[i]->userId << " " << all[i]->name << " (lvl " << all[i]->admin.level << ")";
        }
        if (all.size() > 15) oss << "...";
        app_.SayPrivate(player, oss.str());
        return 0;
    }
};

class VoxBanCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "VoxBan"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& admin) override {
        std::string cmdLow = Utils::ToLower(cmd);
        if (cmdLow == "!voxbans") {
            auto bans = banManager_.ActiveBans();
            if (bans.empty()) {
                app_.SayPrivate(admin, "No active VoxRelay bans.");
                return 0;
            }
            std::ostringstream oss;
            oss << "Active bans (" << bans.size() << "): ";
            for (size_t i = 0; i < bans.size() && i < 10; ++i) {
                if (i > 0) oss << " | ";
                oss << bans[i].name << " (" << bans[i].uniqueId << ")";
            }
            app_.SayPrivate(admin, oss.str());
            return 0;
        }

        if (cmdLow == "!voxunban") {
            if (args.empty()) {
                app_.SayPrivate(admin, "Usage: !voxunban <steamid|name>");
                return 1;
            }
            if (banManager_.RemoveBan(args, admin->name)) {
                app_.GetActivityLogger().LogAdminAction(app_.CurrentMap(), admin->name, admin->uniqueId,
                                                        "unban", "Unbanned " + args);
                app_.SayChat("{lime}[Unban]{default} Unblocked '" + args + "' from VoxRelay (by " + admin->name + ").");
            } else {
                app_.SayPrivate(admin, "No matching ban found for: " + args);
            }
            return 0;
        }

        /* !voxban <target|#userid|steamid> [minutes] [reason] */
        if (args.empty()) {
            app_.SayPrivate(admin, "Usage: !voxban <player|#userid|steamid> [minutes=0(perm)] [reason]");
            return 1;
        }

        std::istringstream iss(args);
        std::string targetToken;
        iss >> targetToken;

        int64_t minutes = 0;
        std::string reason;
        std::string nextTok;
        if (iss >> nextTok) {
            try {
                size_t idx = 0;
                minutes = std::stoll(nextTok, &idx);
                if (idx != nextTok.size()) {
                    minutes = 0;
                    reason = nextTok;
                }
            } catch (...) {
                minutes = 0;
                reason = nextTok;
            }
            std::string rest;
            std::getline(iss, rest);
            if (!rest.empty()) {
                reason = reason.empty() ? Utils::Trim(rest) : (reason + " " + Utils::Trim(rest));
            }
        }

        std::shared_ptr<Player> target;
        if (!targetToken.empty() && targetToken[0] == '#') {
            try {
                target = playerManager_.FindUserId(std::stoi(targetToken.substr(1)));
            } catch (...) {}
        } else {
            std::string qLow = Utils::ToLower(targetToken);
            for (const auto& p : playerManager_.AllPlayers()) {
                if (Utils::ToLower(p->name).find(qLow) != std::string::npos || p->uniqueId == targetToken) {
                    target = p;
                    break;
                }
            }
        }

        BanEntry entry;
        if (target) {
            if (target->admin.level >= admin->admin.level && admin->index != 0) {
                app_.SayPrivate(admin, "Cannot block a user with equal or higher level.");
                return 1;
            }
            entry.uniqueId = target->uniqueId;
            entry.name = target->name;
            audioManager_.OnDisconnect(target);
        } else {
            entry.uniqueId = targetToken;
            entry.name = targetToken;
        }
        entry.reason = reason.empty() ? "Blocked by admin" : reason;
        entry.bannedBy = admin->name;
        entry.expiresAtEpoch = minutes > 0 ? (static_cast<int64_t>(std::time(nullptr)) + minutes * 60) : 0;

        banManager_.AddBan(entry);
        std::string durStr = minutes > 0 ? (std::to_string(minutes) + " min") : "Permanent";
        app_.GetActivityLogger().LogAdminAction(app_.CurrentMap(), admin->name, admin->uniqueId,
                                                "ban", entry.name + " (" + entry.uniqueId + ") " + durStr + " - " + entry.reason);
        app_.SayChat("{orange}[Ban]{default} Blocked " + entry.name + " from VoxRelay (" + durStr + " | " + entry.reason + ").");
        return 0;
    }
};

class VoxHelpCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "VoxHelp"; }

    int Execute(const std::string&, const std::string&, const std::shared_ptr<Player>& player) override {
        app_.SayPrivate(player, "{cyan}Public:{default} !search, !players, !votedisable, !w, !ud, !access, !banstatus, !banhistory | {lime}Audio:{default} !yt/!yts, !tplay, !queue, !say, !tsay, !random, !history, !replay");
        if (player->admin.level >= 3) {
            app_.SayPrivate(player, "{orange}Admin:{default} !stop, !stopall, !skip, !clearqueue, !volume/!pitch/!speed/!bass/!fxreset, !voxban, !voxunban, !voxbans, !enable, !disable, !reload");
        }
        return 0;
    }
};

class BanStatusCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "BanStatus"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player) override {
        std::string cmdLow = Utils::ToLower(cmd);
        std::string targetId = player->uniqueId;
        std::string targetName = player->name;

        if (!args.empty()) {
            std::shared_ptr<Player> found;
            if (args[0] == '#') {
                try { found = playerManager_.FindUserId(std::stoi(args.substr(1))); } catch (...) {}
            } else {
                std::string qLow = Utils::ToLower(args);
                for (const auto& p : playerManager_.AllPlayers()) {
                    if (Utils::ToLower(p->name).find(qLow) != std::string::npos || p->uniqueId == args) {
                        found = p;
                        break;
                    }
                }
            }
            if (found) {
                targetId = found->uniqueId;
                targetName = found->name;
            } else {
                targetId = args;
                targetName = args;
            }
        }

        if (cmdLow == "!banhistory") {
            auto hist = banManager_.GetHistory(targetId, 5);
            if (hist.empty()) {
                app_.SayPrivate(player, "No ban history found for " + targetName + ".");
                return 0;
            }
            std::ostringstream oss;
            oss << "Ban history for " << targetName << " (" << hist.size() << "): ";
            for (size_t i = 0; i < hist.size(); ++i) {
                if (i > 0) oss << " | ";
                oss << "#" << hist[i].id << " [" << (hist[i].active ? "ACTIVE" : "EXPIRED/UNBANNED")
                    << "] " << hist[i].reason << " (by " << hist[i].bannedBy << ")";
            }
            app_.SayPrivate(player, oss.str());
            return 0;
        }

        auto activeBan = banManager_.CheckBan(targetId);
        auto hist = banManager_.GetHistory(targetId, 50);
        if (!activeBan.has_value()) {
            app_.SayPrivate(player, "{lime}[BanStatus]{default} " + targetName +
                            " is NOT banned. (Total past bans: " + std::to_string(hist.size()) + ")");
            return 0;
        }

        std::string durStr = "Permanent";
        if (activeBan->expiresAtEpoch > 0) {
            int64_t rem = activeBan->expiresAtEpoch - static_cast<int64_t>(std::time(nullptr));
            durStr = std::to_string(std::max<int64_t>(1, (rem + 59) / 60)) + " min left";
        }
        app_.SayPrivate(player, "{orange}[BanStatus]{default} " + targetName + " IS BANNED (#" +
                        std::to_string(activeBan->id) + ") | " + durStr +
                        " | By: " + activeBan->bannedBy + " | Reason: " + activeBan->reason +
                        " (Total bans: " + std::to_string(hist.size()) + ")");
        return 0;
    }
};

class VoxAdminCommand : public BaseCommand {
public:
    using BaseCommand::BaseCommand;
    std::string Name() const override { return "VoxAdmin"; }

    int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& admin) override {
        std::string cmdLow = Utils::ToLower(cmd);

        if (cmdLow == "!vox_admins") {
            auto admins = accessManager_.Admins();
            if (admins.empty()) {
                app_.SayPrivate(admin, "No admins configured in admins.json.");
                return 0;
            }
            std::ostringstream oss;
            oss << "Admins (" << admins.size() << "): ";
            for (size_t i = 0; i < admins.size() && i < 12; ++i) {
                if (i > 0) oss << " | ";
                bool online = (playerManager_.FindUniqueId(admins[i].uniqueId) != nullptr);
                oss << admins[i].name << " [" << admins[i].uniqueId << "] lvl " << admins[i].level
                    << (online ? " (ON)" : " (OFF)");
            }
            if (admins.size() > 12) oss << "...";
            app_.SayPrivate(admin, oss.str());
            return 0;
        }

        if (cmdLow == "!vox_removeadmin") {
            if (args.empty()) {
                app_.SayPrivate(admin, "Usage: !vox_removeadmin <steamid|name|#userid>");
                return 1;
            }
            std::string lookup = args;
            if (args[0] == '#') {
                try {
                    auto p = playerManager_.FindUserId(std::stoi(args.substr(1)));
                    if (p) lookup = p->uniqueId;
                } catch (...) {}
            }
            auto removed = accessManager_.RemoveAdmin(lookup);
            if (!removed.has_value()) {
                app_.SayPrivate(admin, "Admin not found: " + args);
                return 1;
            }
            accessManager_.Save();
            if (auto online = playerManager_.FindUniqueId(removed->uniqueId)) {
                online->admin.level = 0;
                online->admin.name = online->name;
            }
            app_.GetActivityLogger().LogAdminAction(app_.CurrentMap(), admin->name, admin->uniqueId,
                                                    "remove_admin", removed->name + " (" + removed->uniqueId + ")");
            app_.SayChat("{orange}[Admin]{default} Removed admin " + removed->name +
                         " (" + removed->uniqueId + ") and saved admins.json.");
            return 0;
        }

        /* !vox_addadmin <name> <steamid> <level> OR !vox_addadmin <#userid> <level> */
        std::istringstream iss(args);
        std::vector<std::string> tokens;
        std::string tok;
        while (iss >> tok) tokens.push_back(tok);

        std::string targetName;
        std::string targetSteamId;
        int newLevel = 0;

        if (tokens.size() == 2 && !tokens[0].empty() && tokens[0][0] == '#') {
            try {
                auto p = playerManager_.FindUserId(std::stoi(tokens[0].substr(1)));
                if (!p) {
                    app_.SayPrivate(admin, "Player not found: " + tokens[0]);
                    return 1;
                }
                targetName = p->name;
                targetSteamId = p->uniqueId;
                newLevel = std::stoi(tokens[1]);
            } catch (...) {
                app_.SayPrivate(admin, "Usage: !vox_addadmin <#userid> <level> OR !vox_addadmin <name> <steamid> <level>");
                return 1;
            }
        } else if (tokens.size() >= 3) {
            try {
                newLevel = std::stoi(tokens.back());
                targetSteamId = tokens[tokens.size() - 2];
                for (size_t i = 0; i + 2 < tokens.size(); ++i) {
                    if (i > 0) targetName += " ";
                    targetName += tokens[i];
                }
            } catch (...) {
                app_.SayPrivate(admin, "Usage: !vox_addadmin <name> <steamid> <level>");
                return 1;
            }
        } else {
            app_.SayPrivate(admin, "Usage: !vox_addadmin <name> <steamid> <level> OR !vox_addadmin <#userid> <level>");
            return 1;
        }

        if (admin->index != 0 && newLevel >= admin->admin.level) {
            app_.SayPrivate(admin, "Cannot assign level " + std::to_string(newLevel) +
                            " >= your level (" + std::to_string(admin->admin.level) + ").");
            return 1;
        }

        SourcemodAdmin entry;
        entry.name = targetName;
        entry.uniqueId = targetSteamId;
        entry.level = newLevel;
        accessManager_.SetAdmin(targetSteamId, entry);
        accessManager_.Save();

        if (auto online = playerManager_.FindUniqueId(targetSteamId)) {
            online->admin.name = targetName;
            online->admin.level = newLevel;
        }

        app_.GetActivityLogger().LogAdminAction(app_.CurrentMap(), admin->name, admin->uniqueId,
                                                "add_admin", targetName + " (" + targetSteamId + ") level " + std::to_string(newLevel));
        app_.SayChat("{lime}[Admin]{default} Added/Updated admin " + targetName +
                     " (" + targetSteamId + ") at level " + std::to_string(newLevel) + " and saved admins.json.");
        return 0;
    }
};

}

BaseCommand::BaseCommand(VoxRelay& app,
                         AccessManager& accessManager,
                         BanManager& banManager,
                         PlayerManager& playerManager,
                         AudioManager& audioManager,
                         TriggerManager& triggerManager)
    : app_(app),
      accessManager_(accessManager),
      banManager_(banManager),
      playerManager_(playerManager),
      audioManager_(audioManager),
      triggerManager_(triggerManager) {}

const Json& BaseCommand::GetCommandConfig() const {
    return app_.GetConfig().Get("Command").Get(Name());
}

void BaseCommand::Init() {
    const Json& cfg = GetCommandConfig();
    level_ = static_cast<int>(cfg.Get("level").AsInt(0));
    const Json& trigs = cfg.Get("triggers");
    if (trigs.IsArray()) {
        for (const auto& t : trigs.AsArray()) {
            TriggerSpec spec;
            spec.text = t.Get("command").AsString();
            spec.kind = t.Get("starts_with").AsBool(false) ? TriggerSpec::Kind::StartsWith : TriggerSpec::Kind::Exact;
            triggers_.push_back(std::move(spec));
        }
    }
}

bool BaseCommand::CheckChatCooldown(const std::shared_ptr<Player>& player) const {
    double now = Utils::MonotonicSeconds();
    if (player->chatCooldown > now) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1)
            << "You're on cooldown for the next " << (player->chatCooldown - now) << " seconds.";
        app_.SayPrivate(player, oss.str());
        return true;
    }
    return false;
}

bool BaseCommand::CheckDisabled(const std::shared_ptr<Player>& player) const {
    int level = player->admin.level;
    int disabled = app_.DisabledLevel();
    int immunity = static_cast<int>(app_.GetConfig().Get("AntiSpam").Get("ImmunityLevel").AsInt(4));
    if (disabled > 0 && (disabled > level || (disabled == level && level < immunity))) {
        app_.SayPrivate(player, "VoxRelay is currently disabled!");
        return true;
    }
    return false;
}

int BaseCommand::Execute(const std::string&, const std::string&, const std::shared_ptr<Player>&) {
    return 0;
}

int BaseCommand::ExecuteRegex(const std::string&, const std::smatch&,
                              const std::shared_ptr<Player>&, std::string&) {
    return 0;
}

std::vector<std::unique_ptr<BaseCommand>> CreateAllCommands(VoxRelay& app,
                                                            AccessManager& accessManager,
                                                            BanManager& banManager,
                                                            PlayerManager& playerManager,
                                                            AudioManager& audioManager,
                                                            TriggerManager& triggerManager) {
    std::vector<std::unique_ptr<BaseCommand>> cmds;
    cmds.push_back(std::make_unique<URLFilterCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<AccessCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<WhoCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<WolframAlphaCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<UrbanDictionaryCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<OpenWeatherCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<WUndergroundCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<VoteDisableCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<VoiceTriggerCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<RandomCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<SearchCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<PlayMusicCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<YouTubeSearchCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<SayCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<TranslateSayCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<DECTalkCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<StopCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<StopAllCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<EnableCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<DisableCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<AdminAccessCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<ReloadCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<ExecCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<QueueCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<SkipCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<ClearQueueCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<AudioFxCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<HistoryCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<ServerCmdCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<PlayersCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<VoxBanCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<VoxHelpCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<BanStatusCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    cmds.push_back(std::make_unique<VoxAdminCommand>(app, accessManager, banManager, playerManager, audioManager, triggerManager));
    return cmds;
}

}
