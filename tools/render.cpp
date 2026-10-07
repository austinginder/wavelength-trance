// wt-render: drives the plugin through its CLAP interface (in-process) and renders presets to WAV
// with a test pattern that suits each category, printing level/CPU metrics. Used for sound design
// and as a smoke test: any NaN, silence or clipping shows up in the table.
//
//   wt-render --all --out DIR            every factory preset
//   wt-render --preset "Name" --out DIR  one preset (--pattern lead|pluck|pad|bass|acid|arp|stab|fx|keys)
//   --set key=text                       override a parameter (e.g. --set filter.cutoff=800Hz)
//   --bpm 140 --bars 4 --sr 48000 --block 256
#include <clap/clap.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "entry_impl.hpp"
#include "presets.hpp"

namespace {

struct Note {
    double start, length;  // beats
    int key;
    float velocity;
};

// Four bars of A minor - F - C - G, the trance progression.
const int kRoots[4] = {45, 41, 48, 43};                                     // A2 F2 C3 G2
const int kChords[4][4] = {{57, 60, 64, 69}, {57, 60, 65, 69}, {55, 60, 64, 67}, {55, 59, 62, 67}};

std::vector<Note> pattern(const std::string& kind, int bars) {
    std::vector<Note> notes;
    for (int bar = 0; bar < bars; ++bar) {
        int b = bar % 4;
        double t0 = bar * 4.0;
        if (kind == "pad" || kind == "gate" || kind == "chord") {
            for (int k : kChords[b]) notes.push_back({t0, 3.9, k, 0.8f});
        } else if (kind == "stab") {
            for (int beat = 0; beat < 4; ++beat)
                for (int k : kChords[b]) notes.push_back({t0 + beat + 0.5, 0.25, k + 12, 0.9f});
        } else if (kind == "keys") {
            for (int beat = 0; beat < 4; beat += 2)
                for (int k : kChords[b]) notes.push_back({t0 + beat, 1.8, k, 0.75f});
        } else if (kind == "bass") {
            for (int beat = 0; beat < 4; ++beat) notes.push_back({t0 + beat + 0.5, 0.4, kRoots[b], 0.9f});
        } else if (kind == "rolling") {
            for (int s = 0; s < 16; ++s)
                if (s % 4 != 0) notes.push_back({t0 + s * 0.25, 0.2, kRoots[b], s % 4 == 2 ? 0.95f : 0.8f});
        } else if (kind == "acid") {
            const int line[16] = {0, 0, 12, 0, 3, 0, 15, 12, 0, 7, 0, 10, 12, 0, 3, 5};
            const bool slide[16] = {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1};
            const bool accent[16] = {1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0};
            for (int s = 0; s < 16; ++s)
                notes.push_back({t0 + s * 0.25, slide[s] ? 0.3 : 0.15, kRoots[b] + 12 + line[s], accent[s] ? 1.0f : 0.7f});
        } else if (kind == "pluck" || kind == "arp16") {
            const int order[8] = {0, 1, 2, 3, 2, 1, 3, 1};
            for (int s = 0; s < 16; ++s) notes.push_back({t0 + s * 0.25, 0.2, kChords[b][order[s % 8]] + 12, 0.85f});
        } else if (kind == "arp") {  // held chords: the preset's own arpeggiator plays them
            for (int k : kChords[b]) notes.push_back({t0, 3.95, k, 0.85f});
        } else if (kind == "fx") {
            if (bar == 0) notes.push_back({0, bars * 4.0 - 0.5, 60, 0.9f});
        } else {  // lead: an anthem hook in A minor scale degrees from each chord's root, so it stays in key
            const int scale[7] = {57, 59, 60, 62, 64, 65, 67};  // A3..G4
            const int rootDegree[4] = {0, 5, 2, 6};              // Am F C G
            const int hook[8] = {7, 4, 2, 4, 7, 9, 8, 6};
            const double len[8] = {0.75, 0.75, 0.5, 0.5, 0.75, 0.75, 0.5, 0.5};
            double t = t0;
            for (int i = 0; i < 8; ++i) {
                int d = rootDegree[b] + hook[i] - (rootDegree[b] >= 5 ? 7 : 0);
                int key = scale[((d % 7) + 7) % 7] + 12 * (d >= 0 ? d / 7 : -((6 - d) / 7));
                notes.push_back({t, len[i] * 0.95, key, 0.9f});
                t += len[i];
            }
        }
    }
    return notes;
}

std::string patternFor(const std::string& category) {
    if (category == "Pad") return "pad";
    if (category == "Gate") return "gate";
    if (category == "Bass") return "bass";
    if (category == "Acid") return "acid";
    if (category == "Pluck") return "pluck";
    if (category == "Arp") return "arp";
    if (category == "Stab") return "stab";
    if (category == "FX") return "fx";
    if (category == "Keys") return "keys";
    return "lead";
}

void writeWav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    uint32_t frames = uint32_t(L.size()), bytes = frames * 2 * 4;
    f.write("RIFF", 4);
    u32(36 + bytes);
    f.write("WAVEfmt ", 8);
    u32(16);
    u16(3);  // IEEE float
    u16(2);
    u32(uint32_t(sr));
    u32(uint32_t(sr) * 8);
    u16(8);
    u16(32);
    f.write("data", 4);
    u32(bytes);
    for (uint32_t i = 0; i < frames; ++i) {
        f.write(reinterpret_cast<const char*>(&L[i]), 4);
        f.write(reinterpret_cast<const char*>(&R[i]), 4);
    }
}

struct EventList {
    std::vector<clap_event_note> events;
    clap_input_events in{this, [](const clap_input_events* l) {
                             return uint32_t(static_cast<const EventList*>(l->ctx)->events.size());
                         },
                         [](const clap_input_events* l, uint32_t i) -> const clap_event_header* {
                             return &static_cast<const EventList*>(l->ctx)->events[i].header;
                         }};
};

clap_output_events gOut{nullptr, [](const clap_output_events*, const clap_event_header*) { return true; }};

const clap_host gHost{CLAP_VERSION_INIT, nullptr, "wt-render", "Wavelength", "https://wavelength.run", WT_VERSION,
                      [](const clap_host*, const char*) -> const void* { return nullptr; },
                      [](const clap_host*) {}, [](const clap_host*) {}, [](const clap_host*) {}};

struct Result {
    double peakDb, rmsDb, dc, correlation, cpuRealtime, tailDb;
    int nans;
};

Result renderPreset(const wt::Preset& preset, const std::string& kind, double bpm, int bars, int sr, int block,
                    const std::string& wavPath) {
    auto* factory = static_cast<const clap_plugin_factory*>(wt_entry_get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin* plugin = factory->create_plugin(factory, &gHost, WT_PLUGIN_ID);
    plugin->init(plugin);
    auto* state = static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    std::string json = wt::presetToJson(preset, false);
    struct Reader { const std::string* s; size_t pos; } reader{&json, 0};
    clap_istream is{&reader, [](const clap_istream* st, void* buf, uint64_t size) -> int64_t {
                        auto* r = static_cast<Reader*>(st->ctx);
                        size_t n = std::min<size_t>(size, r->s->size() - r->pos);
                        std::memcpy(buf, r->s->data() + r->pos, n);
                        r->pos += n;
                        return int64_t(n);
                    }};
    state->load(plugin, &is);
    plugin->activate(plugin, sr, 1, uint32_t(block));
    plugin->start_processing(plugin);

    auto notes = pattern(kind, bars);
    const double samplesPerBeat = sr * 60.0 / bpm;
    const double musicSec = bars * 4 * 60.0 / bpm;
    const int64_t total = int64_t((musicSec + 3.0) * sr);
    std::vector<float> L(static_cast<size_t>(total)), R(static_cast<size_t>(total));

    struct Ev { int64_t time; bool on; int key; float vel; };
    std::vector<Ev> evs;
    for (auto& n : notes) {
        evs.push_back({int64_t(n.start * samplesPerBeat), true, n.key, n.velocity});
        evs.push_back({int64_t((n.start + n.length) * samplesPerBeat), false, n.key, 0});
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) {
        return a.time != b.time ? a.time < b.time : (!a.on && b.on);  // offs before ons
    });

    std::vector<float> bufL(static_cast<size_t>(block)), bufR(static_cast<size_t>(block));
    float* chans[2] = {bufL.data(), bufR.data()};
    size_t evIndex = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int64_t pos = 0; pos < total; pos += block) {
        uint32_t frames = uint32_t(std::min<int64_t>(block, total - pos));
        EventList list;
        while (evIndex < evs.size() && evs[evIndex].time < pos + frames) {
            auto& e = evs[evIndex++];
            clap_event_note n{};
            n.header = {sizeof n, uint32_t(std::max<int64_t>(0, e.time - pos)), CLAP_CORE_EVENT_SPACE_ID,
                        uint16_t(e.on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
            n.note_id = -1;
            n.port_index = 0;
            n.channel = 0;
            n.key = int16_t(e.key);
            n.velocity = e.vel;
            list.events.push_back(n);
        }
        clap_event_transport transport{};
        transport.header = {sizeof transport, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
        transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_IS_PLAYING;
        transport.tempo = bpm;
        transport.song_pos_beats = clap_beattime(double(pos) / samplesPerBeat * double(CLAP_BEATTIME_FACTOR));
        clap_audio_buffer out{};
        out.data32 = chans;
        out.channel_count = 2;
        clap_process proc{};
        proc.steady_time = pos;
        proc.frames_count = frames;
        proc.transport = &transport;
        proc.audio_outputs = &out;
        proc.audio_outputs_count = 1;
        proc.in_events = &list.in;
        proc.out_events = &gOut;
        plugin->process(plugin, &proc);
        std::copy(bufL.begin(), bufL.begin() + frames, L.begin() + pos);
        std::copy(bufR.begin(), bufR.begin() + frames, R.begin() + pos);
    }
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    plugin->stop_processing(plugin);
    plugin->deactivate(plugin);
    plugin->destroy(plugin);

    Result r{};
    double peak = 0, sum = 0, sumL = 0, sumR = 0, sumLR = 0, sumL2 = 0, sumR2 = 0, tail = 0;
    int64_t musicEnd = int64_t(musicSec * sr);
    for (int64_t i = 0; i < total; ++i) {
        float l = L[size_t(i)], rr = R[size_t(i)];
        if (!std::isfinite(l) || !std::isfinite(rr)) {
            ++r.nans;
            continue;
        }
        peak = std::max(peak, double(std::max(std::fabs(l), std::fabs(rr))));
        if (i < musicEnd) {
            sum += 0.5 * (l * l + rr * rr);
            sumL += l;
            sumR += rr;
            sumLR += l * rr;
            sumL2 += l * l;
            sumR2 += rr * rr;
        } else if (i > total - sr / 2) {
            tail = std::max(tail, double(std::max(std::fabs(l), std::fabs(rr))));
        }
    }
    r.peakDb = 20 * std::log10(std::max(peak, 1e-9));
    r.rmsDb = 10 * std::log10(std::max(sum / double(musicEnd), 1e-18));
    r.dc = (sumL + sumR) / (2.0 * double(musicEnd));
    r.correlation = sumLR / std::sqrt(std::max(sumL2 * sumR2, 1e-30));
    r.cpuRealtime = elapsed / (double(total) / sr);
    r.tailDb = 20 * std::log10(std::max(tail, 1e-9));
    if (!wavPath.empty()) writeWav(wavPath, L, R, sr);
    return r;
}

std::string slug(const std::string& s) {
    std::string out;
    for (char c : s) out += std::isalnum(static_cast<unsigned char>(c)) ? char(std::tolower(c)) : '-';
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::string presetName, kindOverride, outDir = ".";
    bool all = false;
    double bpm = 140;
    int bars = 4, sr = 48000, block = 256;
    std::vector<std::pair<std::string, std::string>> sets;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--all") all = true;
        else if (a == "--preset") presetName = next();
        else if (a == "--pattern") kindOverride = next();
        else if (a == "--out") outDir = next();
        else if (a == "--bpm") bpm = std::stod(next());
        else if (a == "--bars") bars = std::stoi(next());
        else if (a == "--sr") sr = std::stoi(next());
        else if (a == "--block") block = std::stoi(next());
        else if (a == "--set") {
            std::string kv = next();
            auto eq = kv.find('=');
            if (eq != std::string::npos) sets.emplace_back(kv.substr(0, eq), kv.substr(eq + 1));
        } else {
            std::fprintf(stderr, "unknown argument %s\n", a.c_str());
            return 2;
        }
    }
    wt_entry_init("");
    std::filesystem::create_directories(outDir);
    auto& presets = wt::factoryPresets();
    std::printf("%-28s %-6s %-8s %8s %8s %7s %6s %8s %5s\n", "preset", "cat", "pattern", "peak dB", "rms dB", "corr",
                "cpu%", "tail dB", "nan");
    int failures = 0;
    for (size_t idx = 0; idx < presets.size(); ++idx) {
        wt::Preset p = presets[idx];
        if (!all && p.name != presetName) continue;
        for (auto& [key, text] : sets) {
            int pi = wt::paramIndexByKey(key);
            double v;
            if (pi < 0 || !wt::textToValue(wt::paramDefs()[pi], text, v)) {
                std::fprintf(stderr, "bad --set %s=%s\n", key.c_str(), text.c_str());
                return 2;
            }
            p.values.emplace_back(pi, v);
        }
        std::string kind = kindOverride.empty() ? patternFor(p.category) : kindOverride;
        if (kindOverride.empty() && p.name == "Rolling Bass") kind = "rolling";
        if (kindOverride.empty() && p.name == "Laser Zap") kind = "stab";
        std::string wav = outDir + "/" + std::to_string(idx) + "-" + slug(p.name) + ".wav";
        auto r = renderPreset(p, kind, bpm, bars, sr, block, wav);
        bool bad = r.nans > 0 || r.peakDb > -0.1 || r.rmsDb < -45;
        failures += bad;
        std::printf("%-28s %-6s %-8s %8.1f %8.1f %7.2f %6.1f %8.1f %5d%s\n", p.name.c_str(), p.category.substr(0, 6).c_str(),
                    kind.c_str(), r.peakDb, r.rmsDb, r.correlation, r.cpuRealtime * 100, r.tailDb, r.nans,
                    bad ? "  <-- check" : "");
    }
    return failures ? 1 : 0;
}
