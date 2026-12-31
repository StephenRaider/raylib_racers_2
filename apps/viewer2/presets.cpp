#include "presets.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "mini_json.hpp"

namespace fs = std::filesystem;

namespace {

mjson::Value read(const std::string& path) {
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return mjson::parse(ss.str());
}

bool vec(const mjson::Value& v, Vector3* out) {
    if (v.type != mjson::Value::Array || v.size() < 3) return false;
    *out = {(float)v[0].num(), (float)v[1].num(), (float)v[2].num()};
    return true;
}

std::string slug(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c)) out += (char)std::tolower(c);
        else if (!out.empty() && out.back() != '_') out += '_';
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

}  // namespace

std::vector<Preset> loadPresets(const std::string& assetsDir) {
    static const char* const order[] = {"clear", "partly_cloudy", "overcast", "damp", "rain", "heavy_rain", "dusk", "night"};
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(assetsDir + "/presets", ec))
        if (e.path().extension() == ".json" && e.path().stem() != "tracks") names.push_back(e.path().stem().string());
    auto rank = [&](const std::string& n) { return std::find(std::begin(order), std::end(order), n) - std::begin(order); };
    std::sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) {
        const auto ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : a < b;
    });
    std::vector<Preset> out;
    for (const std::string& n : names) {
        const mjson::Value j = read(assetsDir + "/presets/" + n + ".json");
        if (j.type != mjson::Value::Object) {
            std::fprintf(stderr, "presets: cannot read %s.json\n", n.c_str());
            continue;
        }
        Preset p;
        p.name = n;
        p.title = j["title"].str().empty() ? n : j["title"].str();
        auto num = [](const mjson::Value& v, float& f) { f = (float)v.num(f); };
        for (size_t i = 0; i < j["sky"].size(); ++i) p.skies.push_back(j["sky"][i].str());
        num(j["sky_intensity"], p.skyIntensity);
        num(j["exposure"], p.exposure);
        num(j["shadow_deepen"], p.shadowDeepen);
        const auto& s = j["sun"];
        p.ownSun = vec(s["color"], &p.sunColor);
        num(s["intensity"], p.sunIntensity);
        num(s["elevation"], p.sunElevation);
        p.hasAzimuth = s["azimuth"].type == mjson::Value::Number;
        num(s["azimuth"], p.sunAzimuth);
        if (s["disc"].type == mjson::Value::Bool) p.sunDisc = s["disc"].b;
        const auto& f = j["fog"];
        num(f["density"], p.fogDensity);
        num(f["mist"], p.mist);
        p.hasFogColor = vec(f["color"], &p.fogColor);
        const auto& g = j["grade"];
        num(g["amount"], p.grade);
        num(g["neutral"], p.neutral);
        num(g["tv"], p.tv);
        num(g["vignette"], p.vignette);
        num(g["bloom"], p.bloom);
        num(g["saturation"], p.saturation);
        num(g["contrast"], p.contrast);
        num(g["bloom_threshold"], p.bloomThreshold);
        num(j["blur"]["lens"], p.lensBlur);
        num(j["blur"]["haze"], p.hazeBlur);
        const auto& w = j["wet"];
        num(w["wetness"], p.wetness);
        num(w["dry_line"], p.dryLine);
        num(w["puddles"], p.puddles);
        num(j["rain"], p.rain);
        num(j["spray"], p.spray);
        const auto& l = j["lamps"];
        p.lamps = l.type == mjson::Value::Object;
        num(l["key"], p.floodKey);
        vec(l["fill"], &p.floodFill);
        num(l["power"], p.lampPower);
        out.push_back(p);
    }
    return out;
}

std::string trackPreset(const std::string& assetsDir, const std::string& trackName) {
    const std::string path = assetsDir + "/presets/tracks.json";
    std::error_code ec;
    if (!fs::exists(path, ec)) return "";
    return read(path)[slug(trackName)].str();
}
