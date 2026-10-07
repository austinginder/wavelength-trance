#include "presets.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "choc/text/choc_JSON.h"

namespace wt {

namespace fs = std::filesystem;

namespace {

constexpr const char* kFormat = "wavelength-trance";
constexpr int kFormatVersion = 1;

double numberOf(const choc::value::ValueView& v, double fallback) {
    if (v.isInt()) return double(v.getInt64());
    if (v.isFloat()) return v.getFloat64();
    if (v.isBool()) return v.getBool() ? 1.0 : 0.0;
    return fallback;
}

// Resolves a factory value written in real units or as a label.
bool resolve(const ParamDef& d, const PresetValue& pv, double& out) {
    if (pv.label) {
        std::string label = pv.label;
        if (d.kind == Kind::Bool) {
            if (label == "On") return out = 1, true;
            if (label == "Off") return out = 0, true;
            return false;
        }
        for (size_t i = 0; i < d.labels.size(); ++i)
            if (d.labels[i] == label) return out = double(i), true;
        return false;
    }
    out = fromReal(d, pv.number);
    return true;
}

Preset buildFactory(const FactoryPresetDef& def) {
    Preset p;
    p.name = def.name;
    p.category = def.category;
    for (int i = 0; i < kMacros; ++i) p.macroNames[i] = def.macros[i] ? def.macros[i] : "Macro " + std::to_string(i + 1);
    p.factory = true;
    auto& defs = paramDefs();
    for (auto& pv : def.values) {
        int idx = paramIndexByKey(pv.key);
        double v = 0;
        if (idx < 0 || !resolve(defs[idx], pv, v)) {
            std::fprintf(stderr, "wavelength-trance: factory preset '%s': bad value for '%s'\n", def.name, pv.key);
            continue;
        }
        p.values.emplace_back(idx, v);
    }
    return p;
}

// UTF-8 strings <-> paths (C++20's u8 APIs use char8_t).
fs::path toPath(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string fromPath(const fs::path& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

std::string sanitizeFileName(const std::string& name) {
    std::string out;
    for (char c : name) out += (std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos || c < 32) ? '_' : c;
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    if (out.empty()) out = "Untitled";
    return out;
}

}  // namespace

const std::vector<Preset>& factoryPresets() {
    static const std::vector<Preset> presets = [] {
        std::vector<Preset> out;
        out.push_back(initPreset());
        for (auto& def : factoryPresetDefs()) out.push_back(buildFactory(def));
        return out;
    }();
    return presets;
}

Preset initPreset() {
    Preset p;
    p.factory = true;
    return p;
}

Preset capturePreset(const ParamStore& store, std::string name, std::string category,
                     const std::array<std::string, kMacros>& macroNames) {
    Preset p;
    p.name = std::move(name);
    p.category = std::move(category);
    p.macroNames = macroNames;
    auto& defs = paramDefs();
    for (int i = 0; i < int(defs.size()); ++i) p.values.emplace_back(i, store.get(i));
    return p;
}

void applyPreset(const Preset& preset, ParamStore& store) {
    auto& defs = paramDefs();
    std::vector<double> values(defs.size());
    for (size_t i = 0; i < defs.size(); ++i) values[i] = defs[i].def;
    for (auto& [idx, v] : preset.values)
        if (idx >= 0 && idx < int(defs.size())) values[idx] = clampValue(defs[idx], v);
    for (size_t i = 0; i < defs.size(); ++i) store.set(int(i), values[i]);
}

std::string presetToJson(const Preset& preset, bool pretty) {
    auto& defs = paramDefs();
    auto root = choc::value::createObject("");
    root.addMember("format", kFormat);
    root.addMember("version", kFormatVersion);
    root.addMember("name", preset.name);
    root.addMember("category", preset.category);
    auto macros = choc::value::createEmptyArray();
    for (auto& m : preset.macroNames) macros.addArrayElement(m);
    root.addMember("macros", macros);
    // every parameter, defaults included, so the file reads as a complete patch
    std::vector<double> values(defs.size());
    for (size_t i = 0; i < defs.size(); ++i) values[i] = defs[i].def;
    for (auto& [idx, v] : preset.values)
        if (idx >= 0 && idx < int(defs.size())) values[idx] = v;
    auto params = choc::value::createObject("");
    for (size_t i = 0; i < defs.size(); ++i) {
        if (defs[i].kind == Kind::Float) params.addMember(defs[i].key, values[i]);
        else params.addMember(defs[i].key, int64_t(std::llround(values[i])));
    }
    root.addMember("params", params);
    return choc::json::toString(root, pretty);
}

bool presetFromJson(std::string_view json, Preset& out, std::string* error) {
    try {
        auto root = choc::json::parse(json);
        if (!root.isObject()) throw std::runtime_error("not a JSON object");
        if (root.hasObjectMember("format") && root["format"].isString() && root["format"].getString() != kFormat)
            throw std::runtime_error("not a Wavelength Trance preset");
        Preset p;
        if (root.hasObjectMember("name") && root["name"].isString()) p.name = std::string(root["name"].getString());
        if (root.hasObjectMember("category") && root["category"].isString())
            p.category = std::string(root["category"].getString());
        if (root.hasObjectMember("macros") && root["macros"].isArray()) {
            auto m = root["macros"];
            for (uint32_t i = 0; i < std::min<uint32_t>(m.size(), kMacros); ++i)
                if (m[i].isString()) p.macroNames[i] = std::string(m[i].getString());
        }
        if (root.hasObjectMember("params") && root["params"].isObject()) {
            auto params = root["params"];
            auto& defs = paramDefs();
            for (uint32_t i = 0; i < params.size(); ++i) {
                auto member = params.getObjectMemberAt(i);
                int idx = paramIndexByKey(member.name);
                if (idx < 0) continue;  // a parameter from a newer version: ignore
                double v = numberOf(member.value, defs[idx].def);
                p.values.emplace_back(idx, clampValue(defs[idx], v));
            }
        }
        out = std::move(p);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
    } catch (...) {
        if (error) *error = "unreadable preset";
    }
    return false;
}

std::string userPresetDir() {
#if defined(__APPLE__)
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/Library/Application Support/Wavelength Trance/Presets";
#elif defined(_WIN32)
    const char* appData = std::getenv("APPDATA");
    return std::string(appData ? appData : ".") + "\\Wavelength Trance\\Presets";
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && *xdg) return std::string(xdg) + "/wavelength-trance/presets";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.local/share/wavelength-trance/presets";
#endif
}

bool readPresetFile(const std::string& path, Preset& out, std::string* error) {
    std::ifstream in(toPath(path), std::ios::binary);
    if (!in) {
        if (error) *error = "can't open " + path;
        return false;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    if (!presetFromJson(buf.str(), out, error)) return false;
    out.factory = false;
    out.path = path;
    return true;
}

std::vector<Preset> loadUserPresets() {
    std::vector<Preset> out;
    std::error_code ec;
    fs::path dir = toPath(userPresetDir());
    if (!fs::is_directory(dir, ec)) return out;
    for (auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != ".wtpreset") continue;
        Preset p;
        if (readPresetFile(fromPath(entry.path()), p)) out.push_back(std::move(p));
    }
    std::sort(out.begin(), out.end(), [](const Preset& a, const Preset& b) { return a.name < b.name; });
    return out;
}

bool saveUserPreset(Preset& preset, std::string* error) {
    std::error_code ec;
    fs::path dir = toPath(userPresetDir());
    fs::create_directories(dir, ec);
    if (ec) {
        if (error) *error = "can't create " + fromPath(dir) + ": " + ec.message();
        return false;
    }
    fs::path file = dir / toPath(sanitizeFileName(preset.name) + ".wtpreset");
    std::ofstream outFile(file, std::ios::binary | std::ios::trunc);
    if (!outFile) {
        if (error) *error = "can't write " + fromPath(file);
        return false;
    }
    outFile << presetToJson(preset, true);
    if (!outFile.good()) {
        if (error) *error = "write failed: " + fromPath(file);
        return false;
    }
    preset.factory = false;
    preset.path = fromPath(file);
    return true;
}

}  // namespace wt
