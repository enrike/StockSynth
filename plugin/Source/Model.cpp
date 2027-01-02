// StockSynth — model. SPDX-License-Identifier: GPL-3.0-or-later
#include "Model.h"
#include "BinaryData.h"

#include <cmath>

namespace stocksynth
{

using namespace juce;

static constexpr auto relaxed = std::memory_order_relaxed;
static const char* SESSION_APP_ID = "StockSynth";
static constexpr int SESSION_VERSION = 1;

// ================================================================ parameters
AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : PARAMS)
    {
        const ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case ParamDef::Float:
            {
                const bool isDb = String (d.unit) == "dB";
                layout.add (std::make_unique<AudioParameterFloat> (pid, d.name, NormalisableRange<float> (d.min, d.max, d.step), d.def,
                    AudioParameterFloatAttributes().withLabel (d.unit)
                        .withStringFromValueFunction ([isDb] (float v, int) { return isDb && v <= -60.0f ? String ("-inf") : String (v, 1); })));
                break;
            }
            case ParamDef::Int:
                layout.add (std::make_unique<AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def,
                                                                 AudioParameterIntAttributes().withLabel (d.unit)));
                break;
            case ParamDef::Bool:
                layout.add (std::make_unique<AudioParameterBool> (pid, d.name, d.def > 0.5f));
                break;
            case ParamDef::Choice:
                layout.add (std::make_unique<AudioParameterChoice> (pid, d.name, choiceNames (d.id), (int) d.def));
                break;
        }
    }
    return layout;
}

StringArray choiceNames (const char* paramId)
{
    StringArray names;
    if (String (paramId) == "mode")      for (auto* n : kModeNames) names.add (n);
    if (String (paramId) == "pitchGrid") for (auto* n : kPitchGridNames) names.add (n);
    if (String (paramId) == "scale")     for (const auto& sc : kScales) names.add (sc.name);
    return names;
}

// ================================================================ look and formats
Colour heightColour (float y)
{
    // the original's colorTable (1 x 480, top to bottom), one value every 24 rows + the last one
    static const uint32 table[] = { 0xe8b3e3, 0xe19cc6, 0xe19cb3, 0xe19c9d, 0xe1af9c, 0xe1c39c, 0xe1d89c, 0xd4e19c,
                                    0xc0e19c, 0xace19c, 0x9ce1a1, 0x9ce1b6, 0x9ce1ca, 0x9ce1df, 0x9ccde1, 0x9cb9e1,
                                    0x9ca5e1, 0xa89ce1, 0xbd9ce1, 0xd19ce1, 0xe19cdc };
    constexpr int n = (int) (sizeof (table) / sizeof (table[0]));
    const float pos = jlimit (0.0f, 1.0f, 1.0f - y) * (float) (n - 1);   // y = 1 is the top
    const int i = std::min (n - 2, (int) pos);
    return Colour (0xff000000 | table[i]).interpolatedWith (Colour (0xff000000 | table[i + 1]), pos - (float) i);
}

Point<float> gridPosition (int b, float aspect)
{
    // x = 235, 345, 455, 565 and y = 137, 247, 357, 467 on the original's 800 x 600 stage (sprite locations),
    // kept around the middle of a field of another aspect (same distances in units)
    const float W = FIELD_H * jlimit (0.25f, 8.0f, aspect);
    const float ux = W * 0.5f + (235.0f + 110.0f * (float) (b % 4) - 400.0f);
    const float uy = 137.0f + 110.0f * (float) (b / 4);
    return { jlimit (0.0f, 1.0f, ux / W), jlimit (0.0f, 1.0f, 1.0f - uy / FIELD_H) };
}

String formatDb (float db)
{
    if (db <= MIN_DB) return String::fromUTF8 ("-\xe2\x88\x9e dB");
    return (db > 0 ? "+" : "") + String (db, 1) + " dB";
}

String formatPitch (double st)
{
    const int cents = (int) std::lround (st * 100.0);
    return (st > 0.005 ? "+" : "") + String (st, 2) + " st (" + (cents > 0 ? "+" : "") + String (cents) + " ct)";
}

String formatPan (float pan)
{
    if (std::abs (pan) < 0.02f) return "C";
    const int pct = (int) std::lround (std::abs (pan) * 100.0f);
    return (pan < 0 ? "L " : "R ") + String (pct) + "%";
}

static String colourToHex (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); }
static Colour hexToColour (const String& s, Colour fallback)
{
    auto t = s.trim().toLowerCase();
    if (t.startsWithChar ('#')) t = t.substring (1);
    if (t.length() != 6 || ! t.containsOnly ("0123456789abcdef")) return fallback;
    return Colour::fromString ("ff" + t);
}

static double num (const var& v, double lo, double hi, double fallback)
{
    if (! (v.isDouble() || v.isInt() || v.isInt64() || v.isBool())) return fallback;
    const double n = (double) v;
    return std::isfinite (n) ? jlimit (lo, hi, n) : fallback;
}

// ================================================================ Model
Model::Model (StockEngine& e, AudioProcessorValueTreeState& a) : engine (e), apvts (a)
{
    formats.registerBasicFormats();
    for (int s = MAX_SAMPLES - 1; s >= 0; --s) freeSampleSlots.push_back (s);
    for (int b = 0; b < NUM_BOXES; ++b) { boxes[(size_t) b].index = b; order[(size_t) b] = b; }
    resetBoxes();
    setMic (0.5f, 0.5f);
    // The first start: a sound in every box. A saved state comes after this and has its own library (fromValueTree)
    if (auto* item = addBuiltInSound())
    {
        currentSampleId = item->id;
        for (auto& b : boxes) { b.sampleId = item->id; boxChanged (b); }
    }
    store.snapshot = [this] { return toSessionJson(); };
    store.apply = [this] (const var& data, const File& f) { return applySessionJson (data, f); };
    store.looksValid = [] (const var& v) { return v["boxes"].isArray(); };
    // the presets (guide §5): their file names are the ids in saved states, never rename them
    store.addPreset ("1 Calm.json",    BinaryData::_1_Calm_json,    BinaryData::_1_Calm_jsonSize);
    store.addPreset ("2 Rhythm.json",  BinaryData::_2_Rhythm_json,  BinaryData::_2_Rhythm_jsonSize);
    store.addPreset ("3 Melody.json",  BinaryData::_3_Melody_json,  BinaryData::_3_Melody_jsonSize);
    store.addPreset ("4 Extreme.json", BinaryData::_4_Extreme_json, BinaryData::_4_Extreme_jsonSize);
    startTimerHz (15);
}

Model::~Model()
{
    stopTimer();
    recorder.stop();
    loader.removeAllJobs (true, 5000);
}

SampleItem* Model::getSample (int id)
{
    if (id <= 0) return nullptr;
    for (auto& s : library) if (s->id == id) return s.get();
    return nullptr;
}

const SampleItem* Model::getSample (int id) const
{
    if (id <= 0) return nullptr;
    for (auto& s : library) if (s->id == id) return s.get();
    return nullptr;
}

void Model::resetBoxes()
{
    for (auto& b : boxes)
    {
        const auto p = gridPosition (b.index, aspect.load());
        b.x = p.x; b.y = p.y;
        b.sampleId = 0;
        b.pending.reset();
        b.mute = b.lockPan = b.lockPitch = false;
        b.detune = 0;
        boxChanged (b);
    }
    for (int b = 0; b < NUM_BOXES; ++b) order[(size_t) b] = b;
}

// ---------------------------------------------------------------- parameters
float Model::param (const char* id) const
{
    const float v = apvts.getRawParameterValue (id)->load();
    if (std::isfinite (v)) return v;
    const auto* p = apvts.getParameter (id);          // not a number, from a host: the default, as in the engine
    return p->convertFrom0to1 (p->getDefaultValue());
}

void Model::setParam (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

Params Model::engineParams() const
{
    Params p;
    p.masterDb = param ("masterVolume");
    p.range = param ("range");
    p.aspect = aspect.load();
    p.mode = (Mode) jlimit (0, kNumModes - 1, (int) std::lround (param ("mode")));
    p.pitchMin = param ("pitchMin");
    p.pitchMax = std::max (param ("pitchMax"), p.pitchMin + 1.0f);
    p.pitchGrid = pitchGridFromIndex ((int) std::lround (param ("pitchGrid")));
    p.scale = clampScale ((int) std::lround (param ("scale")));
    p.pitchOn = flag ("pitchOn");
    p.panOn = flag ("panOn");
    p.panFromMic = flag ("panFromMic");
    p.randomStart = flag ("randomStart");
    p.play = flag ("play");
    p.autoMove = flag ("autoMove");
    return p;
}

double Model::pitchOf (const Box& b) const { return StockEngine::pitchFor (b.y, engineParams()); }

float Model::snapY (float y, int centsStep) const
{
    const auto p = engineParams();
    if (! p.pitchOn || p.pitchGrid == PitchGrid::Off) return y;
    const double lo = p.pitchMin, hi = p.pitchMax, st = lo + y * (hi - lo);
    double snapped = st;
    if (p.pitchGrid == PitchGrid::Cents)
        snapped = std::round (st * 100.0 / centsStep) * centsStep / 100.0;
    else snapped = quantisePitch (p.pitchGrid, p.scale, st, lo, hi);
    return (float) jlimit (0.0, 1.0, (snapped - lo) / (hi - lo));
}

float Model::gainOf (const Box& b) const
{
    const auto m = micPosition();
    return StockEngine::gainFor (StockEngine::distance (m.x, m.y, b.x, b.y, aspect.load()), param ("range"));
}

String Model::sampleNameOf (const Box& b) const
{
    if (const auto* s = getSample (b.sampleId)) return s->name;
    if (b.pending) return b.pending->name.upToLastOccurrenceOf (".", false, false) + " (missing)";
    return "no sample";
}

// ---------------------------------------------------------------- engine bridge
void Model::boxChanged (const Box& b)
{
    auto& t = engine.boxes;
    const auto i = (size_t) b.index;
    const auto* item = getSample (b.sampleId);
    t.x[i].store (b.x, relaxed);
    t.y[i].store (b.y, relaxed);
    t.mute[i].store (b.mute ? 1 : 0, relaxed);
    t.detune[i].store (b.detune, relaxed);
    t.sample[i].store (item != nullptr ? item->engineSlot : -1, std::memory_order_release);
}

void Model::pushAll()
{
    for (auto& b : boxes) boxChanged (b);
}

void Model::takePeaks (float& l, float& r)
{
    l = engine.status.peakL.exchange (0.0f, relaxed);
    r = engine.status.peakR.exchange (0.0f, relaxed);
}

void Model::timerCallback()
{
    if (recorder.reachedLimit() && isRecorderActive())
    {
        stopRecorder();
        notifyToast ("Recording stopped at the " + String ((int) kRecMaxSeconds) + " s limit.");
    }
    if (! graveyard.empty())
    {
        const auto frames = engine.status.frames.load (std::memory_order_acquire);
        if (frames > graveyardFrames + 4096 && engine.status.retiredRefs.load (std::memory_order_acquire) == 0)
            graveyard.clear();
    }
}

// ---------------------------------------------------------------- boxes
void Model::selectOnly (int index)
{
    if (getBox (index) == nullptr) return;
    if (selected.size() == 1 && selected.count (index)) return;
    selected = { index };
    if (boxes[(size_t) index].sampleId != 0) currentSampleId = boxes[(size_t) index].sampleId;
    notifySelection();
}

void Model::toggleSelected (int index)
{
    if (getBox (index) == nullptr) return;
    if (selected.count (index)) selected.erase (index);
    else
    {
        selected.insert (index);
        if (boxes[(size_t) index].sampleId != 0) currentSampleId = boxes[(size_t) index].sampleId;
    }
    notifySelection();
}

void Model::setSelection (std::set<int> indices)
{
    std::set<int> valid;
    for (int i : indices) if (getBox (i) != nullptr) valid.insert (i);
    if (valid == selected) return;
    selected = std::move (valid);
    notifySelection();
}

void Model::selectAll()
{
    std::set<int> all;
    for (int b = 0; b < NUM_BOXES; ++b) all.insert (b);
    setSelection (all);
}

void Model::clearSelection() { setSelection ({}); }

void Model::bringToFront (int index)
{
    auto it = std::find (order.begin(), order.end(), index);
    if (it == order.end() || std::next (it) == order.end()) return;
    std::rotate (it, std::next (it), order.end());
    notifyBoxes();
}

void Model::moveBoxes (const std::vector<std::pair<int, Point<float>>>& positions)
{
    for (auto& [index, pt] : positions)
        if (auto* b = getBox (index))
        {
            if (! b->lockPan) b->x = jlimit (0.0f, 1.0f, pt.x);
            if (! b->lockPitch) b->y = jlimit (0.0f, 1.0f, pt.y);
            boxChanged (*b);
        }
    notifyBoxes();
}

void Model::nudgeSelected (float dx, float dy)
{
    std::vector<std::pair<int, Point<float>>> pos;
    for (int i : selected) pos.push_back ({ i, { boxes[(size_t) i].x + dx, boxes[(size_t) i].y + dy } });
    if (! pos.empty()) moveBoxes (pos);
}

std::vector<int> Model::targetBoxes() const
{
    std::vector<int> t;
    for (int i = 0; i < NUM_BOXES; ++i) if (selected.empty() || selected.count (i) > 0) t.push_back (i);
    return t;
}

void Model::setMuteSelected (bool on)
{
    for (int i : targetBoxes()) { boxes[(size_t) i].mute = on; boxChanged (boxes[(size_t) i]); }
    notifyBoxes();
    notifySelection();
}

std::vector<int> Model::soundTargets (int from, int to) const
{
    std::vector<int> t;
    if (to == from || getBox (from) == nullptr || getBox (to) == nullptr) return t;
    if (selected.count (to) == 0) return { to };
    for (int i : selected) if (i != from) t.push_back (i);
    return t;
}

int Model::copySound (int from, int to)
{
    const auto ids = soundTargets (from, to);
    if (ids.empty()) return 0;
    const Box src = *getBox (from);
    const String number (from + 1);
    if (! hasSound (src)) { notifyToast ("Box " + number + " has no sound to copy."); return 0; }
    for (int i : ids)
    {
        auto& b = boxes[(size_t) i];
        b.sampleId = src.sampleId;
        b.pending = src.pending;
        boxChanged (b);
    }
    notifyBoxes();
    notifySelection();
    notifyToast ("Sound of box " + number + " (" + sampleNameOf (src) + ") copied to "
                 + (ids.size() == 1 ? "box " + String (ids[0] + 1) : String ((int) ids.size()) + " boxes") + ".");
    return (int) ids.size();
}

int Model::copyAll (int from, int to)
{
    const auto ids = soundTargets (from, to);
    if (ids.empty()) return 0;
    const Box src = *getBox (from);
    for (int i : ids)
    {
        auto& b = boxes[(size_t) i];
        b.sampleId = src.sampleId;
        b.pending = src.pending;
        b.detune = src.detune;
        boxChanged (b);
    }
    notifyBoxes();
    notifySelection();
    notifyToast ("Box " + String (from + 1) + " copied to " + (ids.size() == 1 ? "box " + String (ids[0] + 1) : String ((int) ids.size()) + " boxes") + ".");
    return (int) ids.size();
}

void Model::setDetuneSelected (float semitones)
{
    for (int i : targetBoxes()) { boxes[(size_t) i].detune = jlimit (0.0f, DETUNE_MAX_ST, semitones); boxChanged (boxes[(size_t) i]); }
    notifyBoxes();
    notifySelection();
}

void Model::setLockSelected (bool pan, bool on)
{
    for (int i : targetBoxes()) (pan ? boxes[(size_t) i].lockPan : boxes[(size_t) i].lockPitch) = on;
    notifyBoxes();
    notifySelection();
}

void Model::toggleMute (int index)
{
    if (auto* b = getBox (index))
    {
        b->mute = ! b->mute;
        boxChanged (*b);
        notifyBoxes();
        notifySelection();
    }
}

void Model::setSampleForSelection (int sampleId)
{
    if (getSample (sampleId) == nullptr) return;
    currentSampleId = sampleId;
    for (int i : targetBoxes()) { boxes[(size_t) i].sampleId = sampleId; boxes[(size_t) i].pending.reset(); boxChanged (boxes[(size_t) i]); }
    notifyBoxes();
    notifySelection();
}

// ---------------------------------------------------------------- microphone
Point<float> Model::micPosition() const
{
    if (flag ("autoMove"))
        return { engine.status.micX.load (relaxed), engine.status.micY.load (relaxed) };
    return { micX, micY };
}

void Model::setMic (float x, float y)
{
    micX = jlimit (0.0f, 1.0f, x);
    micY = jlimit (0.0f, 1.0f, y);
    engine.mic.x.store (micX, relaxed);
    engine.mic.y.store (micY, relaxed);
    engine.mic.version.fetch_add (1, std::memory_order_release);
    notifyMic();
}

void Model::pickUpMic()
{
    if (flag ("autoMove")) return;          // it wanders by itself (as the original)
    micCarried = true;
    notifyMic();
}

void Model::putDownMic (float x, float y)
{
    micCarried = false;
    setMic (x, y);
}

void Model::setAutoMove (bool on)
{
    if (on)
    {
        micCarried = false;
        // start from where it is now
        const auto m = micPosition();
        setMic (m.x, m.y);
    }
    else
    {
        // stay where it wandered to
        setMic (engine.status.micX.load (relaxed), engine.status.micY.load (relaxed));
    }
    setParam ("autoMove", on ? 1.0f : 0.0f);
    notifyMic();
}

// ---------------------------------------------------------------- library
static bool isAudioFile (const File& f) { return f.hasFileExtension ("wav;mp3;ogg;flac;aiff;aif;m4a;aac;opus;webm"); }

void Model::importAudioFiles (const Array<File>& in)
{
    Array<File> files;
    for (auto& f : in) if (f.existsAsFile() && isAudioFile (f)) files.add (f);
    if (files.isEmpty()) { notifyToast ("No valid audio files found.", true); return; }
    struct NaturalSort { static int compareElements (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
    NaturalSort sorter;
    files.sort (sorter);
    loadFilesAsync (files, LoadKind::User);
}

/** The whole of it, in float, with its peaks; no name or path. nullptr: unreadable, or asked to stop. Throws bad_alloc. Any thread. */
static std::unique_ptr<SampleItem> decodeSample (AudioFormatReader& reader, const std::function<bool()>& stop)
{
    const int len = (int) reader.lengthInSamples;
    const int nch = std::min (2, (int) reader.numChannels);
    auto d = std::make_unique<SampleData>();
    d->len = len; d->sr = reader.sampleRate; d->stereo = nch > 1;
    d->c0.resize ((size_t) len);
    if (nch > 1) d->c1.resize ((size_t) len);
    for (int pos = 0; pos < len; pos += kLoadChunk)   // 1M-frame chunks
    {
        if (stop()) return nullptr;
        float* dest[2] = { d->c0.data() + pos, nch > 1 ? d->c1.data() + pos : nullptr };
        if (! reader.read (dest, nch, pos, std::min (kLoadChunk, len - pos))) return nullptr;
    }
    d->findLoud();
    if (! d->makeSlower (stop)) return nullptr;
    auto item = std::make_unique<SampleItem>();
    item->duration = len / reader.sampleRate;
    const int block = std::max (1, len / NUM_PEAKS);
    for (int i = 0; i < NUM_PEAKS; ++i)
    {
        float mx = 0;
        for (int j = i * block, e = std::min (len, j + block); j < e; ++j)
        {
            mx = std::max (mx, std::abs (d->c0[(size_t) j]));
            if (nch > 1) mx = std::max (mx, std::abs (d->c1[(size_t) j]));
        }
        item->peaks[(size_t) i] = mx;
    }
    item->data = std::move (d);
    return item;
}

// ---------------------------------------------------------------- the sound inside the app (ixi guide §4, as in Lauki)
static const char* const BUILT_IN_NAME = "music_box";       // written in the sessions: do not change it after a release
static const char* const BUILT_IN_PREFIX = "builtin:";

bool Model::isBuiltIn (const String& path) { return path == String (BUILT_IN_PREFIX) + BUILT_IN_NAME; }

/** The name kept in the sessions: the file's, or the sound's own when it is inside the app. */
static String fileNameOf (const SampleItem& s) { return Model::isBuiltIn (s.path) ? s.name : File (s.path).getFileName(); }

SampleItem* Model::addBuiltInSound()
{
    for (auto& it : library) if (isBuiltIn (it->path)) return it.get();
    if (freeSampleSlots.empty()) return nullptr;
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (std::make_unique<MemoryInputStream> (BinaryData::music_box_flac, (size_t) BinaryData::music_box_flacSize, false)));
    if (reader == nullptr) return nullptr;
    std::unique_ptr<SampleItem> item;
    try { item = decodeSample (*reader, [] { return false; }); } catch (const std::bad_alloc&) {}
    if (item == nullptr) return nullptr;
    item->name = BUILT_IN_NAME;
    item->path = String (BUILT_IN_PREFIX) + BUILT_IN_NAME;
    item->id = nextSampleId++;
    item->engineSlot = freeSampleSlots.back();
    freeSampleSlots.pop_back();
    engine.samples[(size_t) item->engineSlot].store (item->data.get(), std::memory_order_release);
    library.push_back (std::move (item));
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    return library.back().get();
}

void Model::loadFilesAsync (Array<File> files, LoadKind kind, String activePath)
{
    WeakReference<Model> weak (this);
    auto* fmt = &formats;
    ++loadingJobs;
    loader.addJob ([weak, files, kind, fmt, activePath]
    {
        auto items = std::make_shared<std::vector<std::unique_ptr<SampleItem>>>();
        StringArray tooLong, noMemory;
        // the processor is going away (removeAllJobs): stop between files and chunks
        auto exiting = [] { auto* job = ThreadPoolJob::getCurrentThreadPoolJob(); return job != nullptr && job->shouldExit(); };
        for (auto& f : files)
        {
            if (exiting()) return;
            std::unique_ptr<AudioFormatReader> reader (fmt->createReaderFor (f));
            if (reader == nullptr || reader->lengthInSamples < 2 || reader->sampleRate <= 0) continue;
            // a damaged header can claim hours, and the whole file is decoded to float: refuse it (ixi guide §6)
            if ((double) reader->lengthInSamples > kMaxSampleSeconds * reader->sampleRate)
            {
                tooLong.add (f.getFileName());
                continue;
            }
            std::unique_ptr<SampleItem> item;
            try { item = decodeSample (*reader, exiting); }   // an exception on the loader thread would terminate the app or the host
            catch (const std::bad_alloc&) { noMemory.add (f.getFileName()); continue; }
            if (exiting()) return;
            if (item == nullptr) continue;
            item->name = f.getFileNameWithoutExtension();
            item->path = f.getFullPathName();
            items->push_back (std::move (item));
        }
        MessageManager::callAsync ([weak, items, kind, activePath, tooLong, noMemory]
        {
            auto* m = weak.get();
            if (m == nullptr) return;
            if (! tooLong.isEmpty())
                m->notifyToast ("Not loaded (longer than " + String ((int) kMaxSampleSeconds / 60) + " minutes): " + tooLong.joinIntoString (", "), true);
            if (! noMemory.isEmpty())
                m->notifyToast ("Not loaded (not enough memory): " + noMemory.joinIntoString (", "), true);
            m->onFilesLoaded (std::move (*items), kind, activePath, ! tooLong.isEmpty() || ! noMemory.isEmpty());
        });
    });
}

void Model::onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, const String& activePath, bool someRefused)
{
    const bool cut = kind == LoadKind::Recording && std::exchange (recordingCut, false);
    loadingJobs = std::max (0, loadingJobs - 1);
    if (items.empty())
    {
        if (kind != LoadKind::Restore && ! someRefused) notifyToast ("Could not decode any audio file.", true);
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        return;
    }
    std::vector<SampleItem*> added;
    int full = 0;
    for (auto& it : items)
    {
        // the same file again: replace the old copy (it may have changed on disk, e.g. a recording)
        for (auto& old : library)
            if (old->path == it->path)
            {
                it->id = old->id;
                it->engineSlot = old->engineSlot;
                engine.samples[(size_t) it->engineSlot].store (it->data.get(), std::memory_order_release);
                std::swap (old, it);
                retire (std::move (it));
                added.push_back (old.get());
                break;
            }
        if (it == nullptr) continue;
        if (freeSampleSlots.empty()) { ++full; continue; }
        it->id = nextSampleId++;
        it->engineSlot = freeSampleSlots.back();
        freeSampleSlots.pop_back();
        engine.samples[(size_t) it->engineSlot].store (it->data.get(), std::memory_order_release);
        added.push_back (it.get());
        library.push_back (std::move (it));
    }
    const int relinked = relinkPending();
    if (kind == LoadKind::Restore)
    {
        if (getSample (currentSampleId) == nullptr)
        {
            for (auto& s : library) if (s->path == activePath) currentSampleId = s->id;
            if (getSample (currentSampleId) == nullptr && ! library.empty()) currentSampleId = library.front()->id;
        }
        soundForSilentBoxes();
        pushAll();
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        notifyBoxes();
        notifySelection();
        return;
    }
    if (added.empty()) { notifyToast ("The library is full (" + String (MAX_SAMPLES) + " samples).", true); return; }

    // the first one loaded becomes the current sound and goes to the selected boxes (fixes ORIGINAL.md §6.6), or to
    // every box when none is selected (ixi guide §3, owner, Dec 2026; v0.2 gave it only to the boxes without a sample)
    auto* first = added.front();
    currentSampleId = first->id;
    int given = 0;
    const bool toSelected = ! selected.empty();
    for (auto& b : boxes)
        if (! toSelected || selected.count (b.index) > 0)
        {
            b.sampleId = first->id;
            b.pending.reset();
            ++given;
        }
    given += soundForSilentBoxes();
    pushAll();
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifyBoxes();
    notifySelection();
    const int n = (int) added.size();
    String msg = kind == LoadKind::Recording ? "Recorded \"" + first->name + "\" (" + String (first->duration, 2) + " s)"
                                             : n == 1 ? "Loaded \"" + first->name + "\" (" + String (first->duration, 2) + " s)"
                                                      : "Loaded " + String (n) + " samples";
    const String dot = String::fromUTF8 (" \xc2\xb7 ");
    if (given > 0)
        msg << dot << (toSelected && given < NUM_BOXES ? (given == 1 ? String ("on the selected box") : "on " + String (given) + " selected boxes")
                                  : String ("on every box"));
    else msg << dot << "pick it for the selected boxes in the Sample menu";
    if (relinked > 0) msg << dot << relinked << " box" << (relinked == 1 ? "" : "es") << " linked";
    if (full > 0) msg << dot << "library full, " << full << " not loaded";
    if (cut) msg << dot << "it stopped because the sample rate changed";
    notifyToast (msg + ".", cut);
}

SampleItem* Model::findSample (const SampleRef& ref)
{
    for (auto& s : library) if (ref.path.isNotEmpty() && s->path == ref.path) return s.get();
    // by its name only when the file is not there: another computer's rec-001.wav is not this one's (ixi guide §5)
    if (File::isAbsolutePath (ref.path) && File (ref.path).existsAsFile()) return nullptr;
    const String fileName = ref.name;
    for (auto& s : library)
        if (fileName.isNotEmpty() && (fileNameOf (*s).equalsIgnoreCase (fileName) || s->name.equalsIgnoreCase (fileName)))
            return s.get();
    return nullptr;
}

int Model::soundForSilentBoxes()
{
    if (! lastSessionSilent || getSample (currentSampleId) == nullptr) return 0;
    lastSessionSilent = false;   // only the first one: the toast has just promised it
    int count = 0;
    for (auto& b : boxes)
        if (b.sampleId == 0 && ! b.pending) { b.sampleId = currentSampleId; ++count; }
    return count;
}

int Model::relinkPending()
{
    int count = 0;
    for (auto& b : boxes)
    {
        if (! b.pending) continue;
        if (auto* item = findSample (*b.pending)) { b.sampleId = item->id; b.pending.reset(); boxChanged (b); ++count; }
    }
    return count;
}

void Model::retire (std::unique_ptr<SampleItem> item)
{
    if (item == nullptr) return;
    item->data->retired.store (true, std::memory_order_release);
    graveyard.push_back (std::move (item));
    graveyardFrames = engine.status.frames.load (std::memory_order_acquire);
}

void Model::deleteSample (int sampleId)
{
    auto it = std::find_if (library.begin(), library.end(), [sampleId] (auto& s) { return s->id == sampleId; });
    if (it == library.end()) return;
    const String name = (*it)->name;
    const int users = removeSample (sampleId);
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifyBoxes();
    notifySelection();
    notifyToast ("Deleted \"" + name + "\" from the library"
                 + (users > 0 ? String::fromUTF8 (" \xc2\xb7 ") + String (users) + " box" + (users == 1 ? "" : "es") + " now silent" : String()) + ".");
}

int Model::removeSample (int sampleId)
{
    auto it = std::find_if (library.begin(), library.end(), [sampleId] (auto& s) { return s->id == sampleId; });
    if (it == library.end()) return 0;
    int users = 0;
    for (auto& b : boxes) if (b.sampleId == sampleId) { b.sampleId = 0; ++users; boxChanged (b); }
    engine.samples[(size_t) (*it)->engineSlot].store (nullptr, std::memory_order_release);
    freeSampleSlots.push_back ((*it)->engineSlot);
    retire (std::move (*it));
    library.erase (it);
    if (currentSampleId == sampleId) currentSampleId = library.empty() ? 0 : library.front()->id;
    return users;
}

void Model::deleteAllSamples()
{
    const int count = (int) library.size();
    if (count == 0) return;
    for (auto& b : boxes) { b.sampleId = 0; boxChanged (b); }
    for (auto& it : library)
    {
        engine.samples[(size_t) it->engineSlot].store (nullptr, std::memory_order_release);
        freeSampleSlots.push_back (it->engineSlot);
        retire (std::move (it));
    }
    library.clear();
    currentSampleId = 0;
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifyBoxes();
    notifySelection();
    notifyToast ("Deleted " + String (count) + " sample" + (count == 1 ? "" : "s") + " from the library.");
}

// ---------------------------------------------------------------- SAMPLING card
File Model::recordingsFolder() const
{
    if (recordingsDir != File()) return recordingsDir;
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("StockSynth").getChildFile ("recordings");
}

File Model::nextRecordingFile() const
{
    int highest = 0;
    for (const auto& f : recordingsFolder().findChildFiles (File::findFiles, false, "rec-*.wav"))
        highest = std::max (highest, f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("rec-", false, false).getIntValue());
    return recordingsFolder().getChildFile ("rec-" + String (highest + 1).paddedLeft ('0', 3) + ".wav").getNonexistentSibling();
}

void Model::setRecSource (RecSource s)
{
    if (isRecorderActive()) return;
    recorder.source = jlimit (0, kNumRecSources - 1, (int) s);
    notifyRecorder();
}

void Model::setRecThresholdDb (float db)
{
    recorder.thresholdDb = jlimit (kRecThresholdOff, 0.0f, db);
    notifyRecorder();
}

void Model::setRecGainDb (float db)
{
    recorder.gainDb[(size_t) recSource()] = jlimit (SampleRecorder::kMinGainDb, SampleRecorder::kMaxGainDb, std::round (db * 10.0f) / 10.0f);
    notifyRecorder();
}

void Model::toggleRecorder()
{
    if (isRecorderActive()) stopRecorder(); else startRecorder();
}

void Model::startRecorder()
{
    const auto src = recSource();
    if (src != RecSource::Output && recorder.numInputs() == 0)
    {
        const String msg ("No audio input: enable one in Options > Audio/MIDI Settings (in a plugin, give StockSynth an input in the host)");
        if (src != RecSource::InputPlusOutput) { notifyToast (msg + ", or record the StockSynth output.", true); return; }
        notifyToast (msg + ": recording the StockSynth output only.");
    }
    String error;
    if (! recorder.start (nextRecordingFile(), error)) { notifyToast ("Cannot record: " + error, true); return; }
    notifyRecorder();
}

void Model::stopRecorder()
{
    const bool wasWaiting = recorder.getState() == SampleRecorder::State::Waiting;
    const File f = recorder.stop();
    notifyRecorder();
    if (f.existsAsFile()) loadFilesAsync ({ f }, LoadKind::Recording);
    else if (wasWaiting) notifyToast ("Nothing recorded: the signal never reached the Start at level.");
}

bool Model::stopRecorderIfRateChanged()
{
    if (! recorder.rateChanged()) return false;
    const File f = recorder.stop();
    notifyRecorder();
    notifyToast ("Sampling stopped: the sample rate changed.", true);
    if (f.existsAsFile()) { recordingCut = true; loadFilesAsync ({ f }, LoadKind::Recording); }   // it says so again when it is in the library
    return true;
}

// ---------------------------------------------------------------- sessions
String Model::currentSampleName() const
{
    if (const auto* s = getSample (currentSampleId)) return fileNameOf (*s);
    return library.empty() ? String() : fileNameOf (*library.front());
}

var Model::toSessionJson() const
{
    auto r4 = [] (double v) { return std::round (v * 10000.0) / 10000.0; };
    auto root = std::make_unique<DynamicObject>();
    root->setProperty ("app", SESSION_APP_ID);
    root->setProperty ("version", SESSION_VERSION);
    root->setProperty ("savedAt", Time::getCurrentTime().toISO8601 (true));

    auto settings = std::make_unique<DynamicObject>();
    settings->setProperty ("masterVolumeDb", std::round (param ("masterVolume") * 10.0f) / 10.0f);
    settings->setProperty ("range", std::round (param ("range")));
    settings->setProperty ("mode", kModeIds[jlimit (0, kNumModes - 1, (int) std::lround (param ("mode")))]);
    settings->setProperty ("randomStart", flag ("randomStart"));
    settings->setProperty ("pitchMin", (int) std::lround (param ("pitchMin")));
    settings->setProperty ("pitchMax", (int) std::lround (param ("pitchMax")));
    settings->setProperty ("pitchGrid", kPitchGridIds[(int) pitchGridFromIndex ((int) std::lround (param ("pitchGrid")))]);
    settings->setProperty ("scale", kScales[clampScale ((int) std::lround (param ("scale")))].id);
    settings->setProperty ("pitchOn", flag ("pitchOn"));
    settings->setProperty ("panOn", flag ("panOn"));
    settings->setProperty ("panFromMic", flag ("panFromMic"));
    settings->setProperty ("limiter", flag ("limiter"));
    settings->setProperty ("background", colourToHex (background));
    settings->setProperty ("guides", guidesVisible);
    settings->setProperty ("tooltip", tooltipOn);
    settings->setProperty ("aspect", r4 (aspect.load()));
    if (bgImage.hasLink()) settings->setProperty ("image", imageJson());
    root->setProperty ("settings", var (settings.release()));

    // samples: the whole library (also unused ones) + those of boxes waiting for theirs
    Array<var> samples;
    StringArray paths;
    auto addPath = [&] (const String& path, const String& name)
    {
        if (path.isEmpty() || paths.contains (path)) return;
        paths.add (path);
        auto o = std::make_unique<DynamicObject>();
        o->setProperty ("path", path);
        o->setProperty ("name", name);
        samples.add (var (o.release()));
    };
    for (auto& s : library) addPath (s->path, fileNameOf (*s));
    for (auto& b : boxes) if (b.pending) addPath (b.pending->path, b.pending->name);
    auto indexOf = [&] (const Box& b) -> int
    {
        if (const auto* item = getSample (b.sampleId)) return paths.indexOf (item->path);
        if (b.pending) return paths.indexOf (b.pending->path);
        return -1;
    };
    root->setProperty ("samples", samples);
    int active = 0;
    if (const auto* cur = getSample (currentSampleId)) active = std::max (0, paths.indexOf (cur->path));
    root->setProperty ("activeSample", active);

    Array<var> arr, sel, ord;
    for (auto& b : boxes)
    {
        auto o = std::make_unique<DynamicObject>();
        o->setProperty ("x", r4 (b.x));
        o->setProperty ("y", r4 (b.y));
        o->setProperty ("sample", indexOf (b));
        o->setProperty ("mute", b.mute);
        if (b.lockPan) o->setProperty ("lockPan", true);
        if (b.lockPitch) o->setProperty ("lockPitch", true);
        if (b.detune > 0) o->setProperty ("detune", r4 (b.detune));
        arr.add (var (o.release()));
    }
    for (int i : selected) sel.add (i);
    for (int i : order) ord.add (i);
    root->setProperty ("boxes", arr);
    root->setProperty ("selected", sel);
    root->setProperty ("order", ord);

    auto mic = std::make_unique<DynamicObject>();
    const auto m = micPosition();
    mic->setProperty ("x", r4 (m.x));
    mic->setProperty ("y", r4 (m.y));
    mic->setProperty ("autoMove", flag ("autoMove"));
    root->setProperty ("mic", var (mic.release()));
    return var (root.release());
}

void Model::applyLook (const var& g, bool withImage)
{
    background = hexToColour (g["background"].toString(), DEFAULT_BACKGROUND);
    guidesVisible = (bool) g["guides"];
    tooltipOn = g["tooltip"].isVoid() || (bool) g["tooltip"];
    missingImage = {};
    if (withImage) applyImage (g["image"], lookSessionFile);
}

// ---------------------------------------------------------------- background image (ixi guide §3)
var Model::imageJson() const
{
    auto o = std::make_unique<DynamicObject>();
    if (bgImage.path.isNotEmpty()) o->setProperty ("path", bgImage.path);
    o->setProperty ("name", bgImage.name);
    o->setProperty ("amount", std::round (bgImage.amount * 100.0f) / 100.0f);
    o->setProperty ("fit", bgImage.crop ? "crop" : "stretch");
    if (bgImage.data.isNotEmpty() && bgImage.path.isEmpty()) o->setProperty ("data", bgImage.data);   // an old session's copy
    return var (o.release());
}

/** Changes when the file does, so that a corrected score is read again. */
static String linkId (const File& f) { return f.getFullPathName() + "|" + String (f.getLastModificationTime().toMilliseconds()); }

/** The same for the copy inside an old session. */
static String copyId (const String& data) { return "i" + String::toHexString (data.hashCode64()); }

void Model::setImage (const ixi::BackImage::Picture& p)
{
    bgImage.image = p.image;
    bgImage.brightness = p.brightness;
    bgImage.cover = p.cover;
    notifySettings();
}

void Model::applyImage (const var& v, const File& sessionFile)
{
    ++imageGeneration;   // one still being read does not come back
    missingImage = {};
    String name;
    const File f = ixi::SessionStore::resolveFile (v, sessionFile, name);
    const String path = v["path"].toString(), data = path.isEmpty() ? v["data"].toString() : String();
    if (! v.isObject() || (path.isEmpty() && name.isEmpty() && data.isEmpty())) { bgImage = {}; return; }
    const bool found = data.isNotEmpty() || f != File();
    const String id = data.isNotEmpty() ? copyId (data) : found ? linkId (f) : "missing|" + path + "|" + name;
    if (bgImage.id != id) bgImage.image = {};
    bgImage.id = id;
    bgImage.name = name.isNotEmpty() ? name : String ("image");
    bgImage.path = data.isEmpty() && found ? f.getFullPathName() : path;   // not found: the link stays
    bgImage.data = data;
    bgImage.amount = (float) num (v["amount"], 0, 1, ixi::BackImage::kDefaultAmount);
    bgImage.crop = v["fit"].toString() == "crop";
    if (! found) { missingImage = bgImage.name; return; }
    if (bgImage.image.isValid()) return;
    readImage ([data, f] { return data.isNotEmpty() ? ixi::BackImage::unpack (data) : ixi::BackImage::load (f); },
               [this, shown = bgImage.name] (ixi::BackImage::Picture p)
               {
                   if (p.ok()) setImage (p);
                   else notifyToast ("Could not read the background image \"" + shown + "\".", true);
               });
}

void Model::readImage (std::function<ixi::BackImage::Picture()> read, std::function<void (ixi::BackImage::Picture)> done)
{
    const int gen = ++imageGeneration;
    ++imageLoads;
    std::weak_ptr<int> alive = lifeToken;
    loader.addJob ([this, read, done, gen, alive]
    {
        const auto picture = read();
        MessageManager::callAsync ([this, picture, done, gen, alive]
        {
            if (alive.expired()) return;
            --imageLoads;
            if (gen == imageGeneration) done (picture);
        });
    });
}

void Model::loadBackgroundImage (const File& f)
{
    readImage ([f] { return ixi::BackImage::load (f); },
               [this, f] (ixi::BackImage::Picture p)
               {
                   // the image that there was stays
                   if (! p.ok()) { notifyToast ("Could not read \"" + f.getFileName() + "\" as an image (PNG or JPG).", true); return; }
                   bgImage.path = f.getFullPathName();
                   bgImage.name = f.getFileName();
                   bgImage.data = {};
                   bgImage.id = linkId (f);
                   setImage (p);
                   notifyToast ("Background image: \"" + f.getFileName() + "\". Amount and Fit are in SETTINGS.");
               });
}

void Model::clearBackgroundImage()
{
    bgImage = {};
    ++imageGeneration;
    notifySettings();
}

void Model::setImageAmount (float a)
{
    bgImage.amount = jlimit (0.0f, 1.0f, a);
    notifySettings();
}

void Model::setImageCrop (bool c)
{
    bgImage.crop = c;
    notifySettings();
}

void Model::applySettingsJson (const var& g, bool withImage)
{
    setParam ("masterVolume", (float) num (g["masterVolumeDb"], MIN_DB, MAX_DB, 0));
    setParam ("range", (float) num (g["range"], MIN_RANGE, MAX_RANGE, DEFAULT_RANGE));
    int mode = kDefaultMode;
    for (int i = 0; i < kNumModes; ++i) if (g["mode"].toString() == kModeIds[i]) mode = i;
    setParam ("mode", (float) mode);
    setParam ("randomStart", (bool) g["randomStart"] ? 1.0f : 0.0f);   // older sessions and presets: off
    int lo = (int) std::lround (num (g["pitchMin"], -36, 36, -12)), hi = (int) std::lround (num (g["pitchMax"], -36, 36, 12));
    if (lo >= hi) { lo = -24; hi = 24; }
    setParam ("pitchMin", (float) lo);
    setParam ("pitchMax", (float) hi);
    int grid = 0;
    for (int i = 0; i < kNumPitchGrids; ++i) if (g["pitchGrid"].toString() == kPitchGridIds[i]) grid = i;
    setParam ("pitchGrid", (float) grid);
    int scale = kDefaultScale;
    for (int i = 0; i < kNumScales; ++i) if (g["scale"].toString() == kScales[i].id) scale = i;
    setParam ("scale", (float) scale);
    setParam ("pitchOn", g["pitchOn"].isVoid() || (bool) g["pitchOn"] ? 1.0f : 0.0f);
    setParam ("panOn", g["panOn"].isVoid() || (bool) g["panOn"] ? 1.0f : 0.0f);
    setParam ("panFromMic", (bool) g["panFromMic"] ? 1.0f : 0.0f);   // older sessions and presets: off
    setParam ("limiter", g["limiter"].isVoid() || (bool) g["limiter"] ? 1.0f : 0.0f);   // older sessions: on
    applyLook (g, withImage);
}

bool Model::applySessionJson (const var& data, const File& sessionFile)
{
    if (! data.isObject()) return false;
    if (data["app"].isString() && ! data["app"].toString().equalsIgnoreCase (SESSION_APP_ID)) return false;
    if (! data["boxes"].isArray()) return false;
    lookSessionFile = sessionFile;   // the background image is found like the samples
    // without the `samples` key (a preset; saved sessions always write it) the user's sounds and background image stay
    const bool keepSounds = ! data.hasProperty ("samples");
    const bool withImage = ! keepSounds || data["settings"].hasProperty ("image");
    if (restoringState) applyLook (data["settings"], withImage);   // the parameters come from the APVTS part of the plugin state
    else applySettingsJson (data["settings"], withImage);
    if (keepSounds && getSample (currentSampleId) == nullptr && ! library.empty()) currentSampleId = library.front()->id;
    lastSessionSilent = keepSounds && library.empty();

    // sample index -> a library item, or a file to load, or missing
    Array<File> toLoad;
    StringArray missing;
    std::vector<SampleRef> refs;
    if (const auto* sa = data["samples"].getArray())
        for (const auto& s : *sa)
        {
            SampleRef ref { s["name"].toString(), s["path"].toString() };
            if (ref.name.isEmpty()) ref.name = ref.path.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
            if (isBuiltIn (ref.path) && addBuiltInSound() != nullptr) { refs.push_back (ref); continue; }
            const File f = ixi::SessionStore::resolveFile (s, sessionFile, ref.name);   // there, or moved together with the session file
            if (f != File()) ref.path = f.getFullPathName();
            bool loaded = false;
            for (auto& it : library) loaded |= it->path == ref.path;
            if (! loaded)
            {
                if (f != File()) { if (! toLoad.contains (f)) toLoad.add (f); }
                else if (ref.name.isNotEmpty()) missing.addIfNotAlreadyThere (ref.name);
            }
            refs.push_back (ref);
        }

    // the 16 boxes (missing entries go back to their grid place)
    const auto* arr = data["boxes"].getArray();
    const float asp = (float) num (data["settings"]["aspect"], 0.25, 8.0, aspect.load());
    for (auto& b : boxes)
    {
        const var v = b.index < arr->size() ? (*arr)[b.index] : var();
        const auto g = gridPosition (b.index, asp);
        b.x = (float) num (v["x"], 0, 1, g.x);
        b.y = (float) num (v["y"], 0, 1, g.y);
        b.mute = (bool) v["mute"];
        b.lockPan = (bool) v["lockPan"];
        b.lockPitch = (bool) v["lockPitch"];
        b.detune = (float) num (v["detune"], 0, DETUNE_MAX_ST, 0);
        if (keepSounds)
        {
            // each box keeps its sound (also one still missing); one without any takes the current sound
            if (getSample (b.sampleId) == nullptr && ! b.pending) b.sampleId = getSample (currentSampleId) != nullptr ? currentSampleId : 0;
            boxChanged (b);
            continue;
        }
        b.sampleId = 0;
        b.pending.reset();
        const int idx = (int) num (v["sample"], -1, 1e6, -1);
        if (idx >= 0 && idx < (int) refs.size())
        {
            if (auto* item = findSample (refs[(size_t) idx])) b.sampleId = item->id;
            else b.pending = refs[(size_t) idx];
        }
        boxChanged (b);
    }
    // drawing order: a permutation of 0..15, else the default
    {
        std::array<int, NUM_BOXES> o {};
        std::set<int> seen;
        bool ok = false;
        if (const auto* oa = data["order"].getArray(); oa != nullptr && oa->size() == NUM_BOXES)
        {
            ok = true;
            for (int k = 0; k < NUM_BOXES; ++k)
            {
                const int i = (int) num ((*oa)[k], -1, NUM_BOXES, -1);
                ok = ok && i >= 0 && i < NUM_BOXES && seen.insert (i).second;
                o[(size_t) k] = i;
            }
        }
        if (! ok) for (int k = 0; k < NUM_BOXES; ++k) o[(size_t) k] = k;
        order = o;
    }
    selected.clear();
    if (const auto* sel = data["selected"].getArray())
        for (const auto& v : *sel)
        {
            const int i = (int) num (v, -1, NUM_BOXES, -1);
            if (i >= 0 && i < NUM_BOXES) selected.insert (i);
        }

    // the microphone
    const var& mic = data["mic"];
    micCarried = false;
    const bool autoOn = (bool) mic["autoMove"];
    if (! restoringState) setParam ("autoMove", autoOn ? 1.0f : 0.0f);
    setMic ((float) num (mic["x"], 0, 1, 0.5), (float) num (mic["y"], 0, 1, 0.5));

    String activePath;
    if (const auto* sa = data["samples"].getArray())
    {
        const int a = (int) num (data["activeSample"], 0, sa->size(), 0);
        if (a < sa->size()) activePath = (*sa)[a]["path"].toString();
        if (auto* item = a < (int) refs.size() ? findSample (refs[(size_t) a]) : nullptr) currentSampleId = item->id;
    }
    if (! toLoad.isEmpty()) loadFilesAsync (toLoad, LoadKind::Restore, activePath);
    notifyBoxes();
    notifySelection();
    notifyMic();
    notifySettings();
    String note;
    if (! toLoad.isEmpty()) note << "loading " << toLoad.size() << " sample" << (toLoad.size() == 1 ? "" : "s");
    if (! missing.isEmpty()) note << (note.isEmpty() ? "" : String::fromUTF8 (" \xc2\xb7 ")) << "missing: " << missing.joinIntoString (", ")
                                  << " (load them and the boxes link automatically)";
    if (missingImage.isNotEmpty())
    {
        note << (note.isEmpty() ? "" : String::fromUTF8 (" \xc2\xb7 ")) << "background image not found: " << missingImage;
        if (restoringState) notifyToast ("Background image not found: \"" + missingImage + "\".", true);
    }
    lastSessionNote = note;
    lastSessionMisses = ! missing.isEmpty() || missingImage.isNotEmpty();
    return true;
}

String Model::selectSession (int index)
{
    lastSessionNote = {};
    lastSessionMisses = lastSessionSilent = false;
    bool preset = false;
    {
        const ScopedLock sl (store.lock);
        if (index >= 0 && index < (int) store.sessions.size()) preset = std::next (store.sessions.begin(), index)->second.preset;
    }
    String msg = store.select (index);
    if (lastSessionMisses) store.messageIsError = true;   // told by the note below
    if (preset && msg.startsWith ("Session ")) msg = "Preset " + msg.fromFirstOccurrenceOf (" ", false, false);
    if (lastSessionSilent) msg << (loadingJobs > 0 ? "" : " Load a sample to hear it.");
    if (lastSessionNote.isNotEmpty()) msg = msg.upToLastOccurrenceOf (".", false, false) + String::fromUTF8 (" \xc2\xb7 ") + lastSessionNote + ".";
    notifySessions();
    return msg;
}

void Model::newSession()
{
    // boxes back in the grid with no sample, microphone in the centre, default settings; the library and play stay
    const bool wasPlaying = isPlaying();
    for (const auto& d : PARAMS)
        if (auto* p = apvts.getParameter (d.id); p != nullptr && String (d.id) != "play")
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    setPlaying (wasPlaying);
    resetBoxes();
    selected.clear();
    micCarried = false;
    setMic (0.5f, 0.5f);
    background = DEFAULT_BACKGROUND;
    bgImage = {};
    ++imageGeneration;
    guidesVisible = false;
    tooltipOn = true;
    {
        const ScopedLock sl (store.lock);
        store.selected = {};
    }
    notifyBoxes();
    notifySelection();
    notifySettings();
    notifySessions();
    notifyToast ("New session: boxes in the grid with no sample, default settings (samples kept).");
}

void Model::resetToDefault()
{
    const bool wasPlaying = isPlaying();
    const bool wasAuto = flag ("autoMove");
    for (const auto& d : PARAMS)
        if (auto* p = apvts.getParameter (d.id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    setPlaying (wasPlaying);
    if (wasAuto) setAutoMove (false);
    background = DEFAULT_BACKGROUND;
    bgImage = {};
    ++imageGeneration;
    guidesVisible = false;
    tooltipOn = true;
    foldedCards = kFoldedAtFirst;   // the panel too; `new session` leaves it as it is
    cardOrder.clear();
    notifySettings();
    notifyBoxes();
    notifyToast ("Reset to default: every setting (boxes, samples and sessions kept).");
}

// ---------------------------------------------------------------- plugin state
// The plugin state keeps each background image once, by its id, however many sessions of the list use it
// (ixi guide §3): the sessions in the state carry the image without its data, and "images" holds the data.
namespace
{
using ImageMap = std::map<String, String>;
void takeImageData (const var& session, ImageMap& images)
{
    const var img = session["settings"]["image"];
    if (auto* o = img.getDynamicObject())
        if (img["data"].toString().isNotEmpty())
        {
            // sessions saved again since the images are linked have no id of their own
            if (img["id"].toString().isEmpty()) o->setProperty ("id", copyId (img["data"].toString()));
            images[img["id"].toString()] = img["data"].toString();
            o->setProperty ("data", var());
        }
}
void giveImageData (const var& session, const ImageMap& images)
{
    const var img = session["settings"]["image"];
    if (auto* o = img.getDynamicObject())
        if (img["data"].toString().isEmpty())
            if (auto it = images.find (img["id"].toString()); it != images.end()) o->setProperty ("data", it->second);
}
}

ValueTree Model::toValueTree() const
{
    ValueTree v ("MODEL");
    v.setProperty ("recSource", kRecSourceIds[(int) recSource()], nullptr);
    v.setProperty ("recThreshold", recThresholdDb(), nullptr);
    for (int i = 0; i < kNumRecSources; ++i)   // SAMPLING settings are plugin state, not session data
        v.setProperty ("recGain_" + String (kRecSourceIds[i]), recorder.gainDb[(size_t) i].load(), nullptr);
    ImageMap images;
    const var current = toSessionJson();
    takeImageData (current, images);
    v.setProperty ("session", JSON::toString (current, true), nullptr);
    v.setProperty ("foldedCards", foldedCards, nullptr);
    if (! cardOrder.isEmpty()) v.setProperty ("cardOrder", cardOrder.joinIntoString (","), nullptr);
    store.toState (v);
    if (v["sessions"].toString().contains ("data:image/"))
    {
        const var list = JSON::parse (v["sessions"].toString());
        if (const auto* arr = list.getArray())
            for (const auto& item : *arr) takeImageData (item["data"], images);
        v.setProperty ("sessions", JSON::toString (list, true), nullptr);
    }
    if (! images.empty())
    {
        auto o = std::make_unique<DynamicObject>();
        for (auto& [id, data] : images) o->setProperty (id, data);
        v.setProperty ("images", JSON::toString (var (o.release()), true), nullptr);
    }
    return v;
}

void Model::fromValueTree (const ValueTree& v)
{
    if (! v.hasType ("MODEL")) return;
    if (! isRecorderActive())
    {
        const String id = v.getProperty ("recSource", kRecSourceIds[(int) RecSource::Input12]).toString();
        for (int i = 0; i < kNumRecSources; ++i) if (id == kRecSourceIds[i]) recorder.source = i;
    }
    recorder.thresholdDb = jlimit (kRecThresholdOff, 0.0f, (float) (double) v.getProperty ("recThreshold", kRecThresholdOff));
    foldedCards = jlimit (0, 63, (int) v.getProperty ("foldedCards", kFoldedAtFirst));
    cardOrder = StringArray::fromTokens (v["cardOrder"].toString(), ",", "");
    for (int i = 0; i < kNumRecSources; ++i)
        recorder.gainDb[(size_t) i] = jlimit (SampleRecorder::kMinGainDb, SampleRecorder::kMaxGainDb,
                                              (float) (double) v.getProperty ("recGain_" + String (kRecSourceIds[i]), SampleRecorder::defaultGainDb (i)));
    notifyRecorder();
    ImageMap images;
    const var imageList = JSON::parse (v["images"].toString());   // kept alive while it is read
    if (auto* o = imageList.getDynamicObject())
        for (auto& p : o->getProperties()) images[p.name.toString()] = p.value.toString();
    if (images.empty()) store.fromState (v);
    else
    {
        auto copy = v.createCopy();
        const var list = JSON::parse (v["sessions"].toString());
        if (const auto* arr = list.getArray())
            for (const auto& item : *arr) giveImageData (item["data"], images);
        copy.setProperty ("sessions", JSON::toString (list, true), nullptr);
        store.fromState (copy);
    }
    notifySessions();
    const var data = JSON::parse (v.getProperty ("session").toString());
    giveImageData (data, images);
    if (data.isObject() && data["boxes"].isArray())
    {
        // the sound inside the app is only for the first start: a state without it (deleted, or older) does not get it
        bool hasBuiltIn = false;
        if (const auto* sa = data["samples"].getArray()) for (const auto& e : *sa) hasBuiltIn |= isBuiltIn (e["path"].toString());
        if (! hasBuiltIn)
            for (auto& it : library)
                if (isBuiltIn (it->path)) { removeSample (it->id); listeners.call ([] (Listener& l) { l.libraryChanged(); }); break; }
        restoringState = true;
        applySessionJson (data, {});
        restoringState = false;
    }
}

} // namespace stocksynth
