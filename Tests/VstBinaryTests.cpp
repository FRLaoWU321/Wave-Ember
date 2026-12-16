#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <utility>

int main(int argc, char** argv)
{
    if (argc != 2 && argc != 3) return 1;
    juce::ScopedJuceInitialiser_GUI initialise;
    const juce::File bundle(juce::String::fromUTF8(argv[1]));
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    format.findAllTypesForFile(descriptions, bundle.getFullPathName());
    if (descriptions.size() != 1 || descriptions[0]->name != "Wave Ember") {
        std::cerr << "VST3 scan failed: " << descriptions.size() << " descriptions\n";
        return 2;
    }
    const auto categories = juce::StringArray::fromTokens(descriptions[0]->category, "|", "");
    if (categories.size() != 2 || categories[0] != "Fx" || categories[1] != "Modulation") {
        std::cerr << "Unexpected VST3 categories: " << descriptions[0]->category << '\n';
        return 18;
    }

    juce::AudioPluginFormatManager manager;
    manager.addFormat(new juce::VST3PluginFormat());
    const auto findParameter = [](juce::AudioPluginInstance& plugin, const juce::String& name) {
        for (auto* parameter : plugin.getParameters())
            if (parameter->getName(128) == name) return parameter;
        return static_cast<juce::AudioProcessorParameter*>(nullptr);
    };
    if (argc == 3) {
        juce::OwnedArray<juce::PluginDescription> oldDescriptions;
        format.findAllTypesForFile(oldDescriptions, juce::File(juce::String::fromUTF8(argv[2])).getFullPathName());
        if (oldDescriptions.size() != 1) return 19;
        juce::String error;
        auto old = manager.createPluginInstance(*oldDescriptions[0], 48000.0, 128, error);
        auto current = manager.createPluginInstance(*descriptions[0], 48000.0, 128, error);
        if (!old || !current) { std::cerr << "Cross-version plugin load failed: " << error << '\n'; return 20; }
        for (const auto& change : {std::pair<const char*,float>{"Carrier Source",.25f}, {"Waveform",1.0f}, {"Noise Rate Compensation",1.0f}, {"Freeze Modulator",1.0f}}) {
            auto* parameter=findParameter(*old,change.first);if(!parameter)return 21;
            parameter->setValueNotifyingHost(change.second);
        }
        juce::MemoryBlock state;old->getStateInformation(state);if(state.isEmpty())return 22;
        current->setStateInformation(state.getData(),int(state.getSize()));
        for (const auto* name : {"Carrier Source","Waveform","Noise Rate Compensation","Freeze Modulator"}) {
            auto* a=findParameter(*old,name);auto* b=findParameter(*current,name);
            if(!a || !b || std::abs(a->getValue()-b->getValue())>.001f){std::cerr<<"Cross-version state mismatch: "<<name<<'\n';return 23;}
        }
        findParameter(*old,"Freeze Modulator")->setValueNotifyingHost(0);
        findParameter(*current,"Freeze Modulator")->setValueNotifyingHost(0);
        old->prepareToPlay(48000,128);current->prepareToPlay(48000,128);
        double difference=0,energy=0;juce::MidiBuffer midi;
        for(int start=0;start<48000;start+=128){const int n=std::min(128,48000-start);juce::AudioBuffer<float>a(2,n),b(2,n);for(int i=0;i<n;++i){const float x=float(.2*std::sin(2.0*juce::MathConstants<double>::pi*220.0*(start+i)/48000));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}old->processBlock(a,midi);current->processBlock(b,midi);for(int i=0;i<n;++i){const double x=a.getSample(0,i),y=b.getSample(0,i);if(!std::isfinite(x)||!std::isfinite(y))return 24;difference+=(x-y)*(x-y);energy+=x*x+y*y;}}
        old->releaseResources();current->releaseResources();
        if(energy<1e-6 || difference>energy*1e-10){std::cerr<<"Cross-version render changed, error="<<difference<<" energy="<<energy<<'\n';return 25;}
        std::cout<<"Cross-version noise carrier audio matched; error="<<difference<<'\n';
        for (const auto& change : {std::pair<const char*,float>{"Carrier Source",1.0f}, {"Mix",.5f}, {"Low Frequency Preserve",.83f}, {"Low Auto Polarity",1.0f}, {"Direct Dynamics Guard",.65f}}) {
            auto* parameter=findParameter(*old,change.first);if(!parameter)return 26;
            parameter->setValueNotifyingHost(change.second);
        }
        juce::MemoryBlock directState;old->getStateInformation(directState);if(directState.isEmpty())return 27;
        current->setStateInformation(directState.getData(),int(directState.getSize()));
        for (const auto* name : {"Carrier Source","Mix","Low Frequency Preserve","Low Auto Polarity","Direct Dynamics Guard"}) {
            auto* a=findParameter(*old,name);auto* b=findParameter(*current,name);
            if(!a || !b || std::abs(a->getValue()-b->getValue())>.001f){std::cerr<<"Cross-version Direct state mismatch: "<<name<<'\n';return 28;}
        }
        old->prepareToPlay(48000,128);current->prepareToPlay(48000,128);difference=energy=0;
        for(int start=0;start<48000;start+=128){const int n=std::min(128,48000-start);juce::AudioBuffer<float>a(2,n),b(2,n);for(int i=0;i<n;++i){const double t=(start+i)/48000.0;const float x=float(.15*std::sin(2.0*juce::MathConstants<double>::pi*55*t)+.1*std::sin(2.0*juce::MathConstants<double>::pi*220*t));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}old->processBlock(a,midi);current->processBlock(b,midi);for(int i=0;i<n;++i){const double x=a.getSample(0,i),y=b.getSample(0,i);if(!std::isfinite(x)||!std::isfinite(y))return 29;difference+=(x-y)*(x-y);energy+=x*x+y*y;}}
        old->releaseResources();current->releaseResources();
        if(energy<1e-6 || difference>energy*1e-10){std::cerr<<"Cross-version Direct render changed, error="<<difference<<" energy="<<energy<<'\n';return 30;}
        std::cout<<"Cross-version Direct audio matched; error="<<difference<<'\n';
        std::cout<<"VST3 state restored from "<<oldDescriptions[0]->version<<" to "<<descriptions[0]->version<<'\n';
    }
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        juce::String error;
        auto plugin = manager.createPluginInstance(*descriptions[0], rate, 128, error);
        if (!plugin) {
            std::cerr << "VST3 load failed at " << rate << " Hz: " << error << '\n';
            return 3;
        }
        auto layout = plugin->getBusesLayout();
        if (layout.inputBuses.isEmpty() || layout.outputBuses.isEmpty()) return 4;
        for (int i = 0; i < layout.inputBuses.size(); ++i)
            layout.inputBuses.getReference(i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
        for (int i = 0; i < layout.outputBuses.size(); ++i)
            layout.outputBuses.getReference(i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
        if (!plugin->setBusesLayout(layout) || plugin->getLatencySamples() > int(rate * 0.05)) return 5;
        plugin->prepareToPlay(rate, 128);
        if (rate == 48000.0) {
            auto* waveform = findParameter(*plugin, "Waveform");
            if (waveform == nullptr || !waveform->getText(0.0f, 128).contains("Triangle")
                || !waveform->getText(0.0f, 128).contains("Pulse")) return 17;
        }
        if (!plugin->hasEditor()) return 6;
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
        if (!editor || editor->getWidth() <= 0 || editor->getHeight() <= 0) return 7;
        editor.reset();

        double inputProjection = 0, unrelatedProjection = 0, outputPower = 0;
        juce::MidiBuffer midi;
        for (int start = 0; start < int(rate); start += 128) {
            const int count = std::min(128, int(rate) - start);
            juce::AudioBuffer<float> audio(2, count);
            for (int i = 0; i < count; ++i) {
                const float x = float(0.2 * std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * (start + i) / rate));
                audio.setSample(0, i, x);
                audio.setSample(1, i, x);
            }
            plugin->processBlock(audio, midi);
            if (start < int(rate / 2)) continue;
            for (int i = 0; i < count; ++i) {
                const double y = audio.getSample(0, i);
                if (!std::isfinite(y)) return 8;
                const double t = (start + i) / rate;
                inputProjection += y * std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * t);
                unrelatedProjection += y * std::sin(2.0 * juce::MathConstants<double>::pi * 130.81278265 * t);
                outputPower += y * y;
            }
        }
        plugin->releaseResources();
        std::cout << rate << " Hz: output power=" << outputPower
                  << " input-pitch projection=" << inputProjection
                  << " unrelated projection=" << unrelatedProjection << '\n';
        if (outputPower < 1.0 || std::abs(inputProjection) < 4.0 * std::abs(unrelatedProjection)) return 9;
        if (rate == 48000.0) {
            auto* source = findParameter(*plugin, "Carrier Source");
            auto* detector = findParameter(*plugin, "Envelope Detector");
            auto* release = findParameter(*plugin, "Release (ms)");
            if (source == nullptr || detector == nullptr || release == nullptr || source->getValue() < 0.99f) return 10;
            source->setValueNotifyingHost(0.25f); // Internal Auto
            detector->setValueNotifyingHost(1.0f); // RMS
            const float fastRelease = release->getValueForText("15.0");
            release->setValueNotifyingHost(fastRelease);
            const auto releaseText = release->getText(release->getValue(), 128);
            if (std::abs(releaseText.getFloatValue() - 15.0f) > 0.2f) {
                std::cerr << "VST3 Release automation did not reach 15 ms: " << releaseText << '\n';
                return 16;
            }
            juce::MemoryBlock state;
            plugin->getStateInformation(state);
            if (state.isEmpty()) return 11;
            juce::String restoreError;
            auto restored = manager.createPluginInstance(*descriptions[0], rate, 128, restoreError);
            if (!restored) return 12;
            restored->setStateInformation(state.getData(), int(state.getSize()));
            auto* restoredSource = findParameter(*restored, "Carrier Source");
            auto* restoredDetector = findParameter(*restored, "Envelope Detector");
            auto* restoredRelease = findParameter(*restored, "Release (ms)");
            if (restoredSource == nullptr || restoredDetector == nullptr || restoredRelease == nullptr
                || std::abs(restoredSource->getValue() - 0.25f) > 0.01f
                || restoredDetector->getValue() < 0.99f
                || std::abs(restoredRelease->getValue() - fastRelease) > 0.001f) return 13;
            restored->prepareToPlay(rate, 128);
            double restoredPower = 0;
            for (int start = 0; start < int(rate / 2); start += 128) {
                juce::AudioBuffer<float> audio(2, 128);
                for (int i = 0; i < 128; ++i) {
                    const double t = (start + i) / rate;
                    const float x = float(0.2 * std::sin(2.0 * juce::MathConstants<double>::pi * 130.81278265 * t)
                                        + 0.2 * std::sin(2.0 * juce::MathConstants<double>::pi * 261.6255653 * t));
                    audio.setSample(0, i, x);
                    audio.setSample(1, i, x);
                }
                restored->processBlock(audio, midi);
                for (int i = 0; i < 128; ++i) {
                    const double y = audio.getSample(0, i);
                    if (!std::isfinite(y)) return 14;
                    if (start >= int(rate / 4)) restoredPower += y * y;
                }
            }
            restored->releaseResources();
            if (restoredPower < 0.01) return 15;
            std::cout << "VST3 state restored: Internal Auto + RMS detector + 15 ms Release\n";
        }
    }
    return 0;
}
