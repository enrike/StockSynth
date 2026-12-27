// SPDX-License-Identifier: GPL-3.0-or-later
// ixi audio template — Standalone on Linux with JACK (jackd, or PipeWire's pipewire-jack): the sound card of the system, until the user chooses one.
#pragma once

#include <JuceHeader.h>

#if JUCE_LINUX && JUCE_JACK
namespace ixi
{
/** Call it after making the StandalonePluginHolder, at every start.

    The first time on a machine (also over a setup saved by an older version), if a JACK server answers, the app moves to it: it is one client in qpwgraph,
    Helvum or Carla. PipeWire gives the default device of the system first in the list, and JUCE takes the first one. That one was saved as if the user had
    chosen it, so the app stayed for ever with the card that was the default that day (found by the owner in StockSynth, Dec 2026). Now what the app sets by
    itself is saved apart too: while the setup is still that one, each start takes the default of that moment. Another device or other channels in
    Audio/MIDI Settings make it the user's, and it is not touched any more. No server: ALSA, as JUCE does. */
inline void useSystemSoundCard (juce::AudioDeviceManager& dm, juce::PropertiesFile& settings)
{
    const bool first = ! settings.getBoolValue ("jackChecked", false);
    const auto saved = settings.getXmlValue ("audioSetup"), ours = settings.getXmlValue ("audioSetupByApp");
    auto sameCard = [] (const juce::XmlElement* a, const juce::XmlElement* b)   // the rest (MIDI, the server's rate and buffer) may change by itself
    {
        if (a == nullptr || b == nullptr) return false;
        for (auto* k : { "deviceType", "audioOutputDeviceName", "audioInputDeviceName", "audioDeviceInChans", "audioDeviceOutChans" })
            if (a->getStringAttribute (k) != b->getStringAttribute (k)) return false;
        return true;
    };
    if (! first && ! sameCard (saved.get(), ours.get())) return;   // the user's
    settings.setValue ("jackChecked", true);

    for (auto* type : dm.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != "JACK") continue;
        type->scanForDevices();   // never starts a server
        const auto outs = type->getDeviceNames (false), ins = type->getDeviceNames (true);
        if (outs.isEmpty()) break;
        const bool already = dm.getCurrentAudioDeviceType() == "JACK";
        if (! already) dm.setCurrentAudioDeviceType ("JACK", true);
        auto setup = dm.getAudioDeviceSetup();
        const auto in = setup.inputDeviceName.isEmpty() || ins.isEmpty() ? juce::String() : ins[0];   // empty: an app without inputs
        if (! first && already && dm.getCurrentAudioDevice() != nullptr && setup.outputDeviceName == outs[0] && setup.inputDeviceName == in) break;
        setup.outputDeviceName = outs[0];
        setup.inputDeviceName = in;
        setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
        dm.setAudioDeviceSetup (setup, true);
        const auto now = dm.createStateXml();   // at once, in case this run does not quit cleanly
        settings.setValue ("audioSetup", now.get());
        settings.setValue ("audioSetupByApp", now.get());
        break;
    }
    settings.saveIfNeeded();
}
} // namespace ixi
#endif
