#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "SpectrumAnalyzer.h"
#include <complex>
#include <vector>

class WaveEmberEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
 explicit WaveEmberEditor(WaveEmberProcessor&);
 ~WaveEmberEditor() override;
 void paint(juce::Graphics&) override;
 void resized() override;
private:
 class BandMap final : public juce::Component
 {
 public:
  explicit BandMap(WaveEmberProcessor& p) : processor(p) {}
  ~BandMap() override { endGesture(); }
  void paint(juce::Graphics&) override;
  void mouseDown(const juce::MouseEvent&) override;
  void mouseDrag(const juce::MouseEvent&) override;
  void mouseDoubleClick(const juce::MouseEvent&) override;
  void mouseUp(const juce::MouseEvent&) override { endGesture(); }
  void setCurve(int);
  void cancelGesture() { endGesture(); }
  void poll();
  void setSelectedBand(int band) { selectedBand=band; repaint(); }
  std::function<void(int)> onSelect;
 private:
  enum class Stroke { none, curve, solo };
  WaveEmberProcessor& processor;
  juce::RangedAudioParameter* active=nullptr;
  std::vector<ControlEditHistory::Change> strokeChanges;
  unsigned strokeRevision=0;
  Stroke stroke=Stroke::none;
  int curve=0, selectedBand=1, lastBand=-1;
  std::array<float,48> envelopes {};
  int envelopeCount=0;
  float lastY=0.0f;
  int bandCount() const;
  float xForBand(int, int) const;
  juce::Rectangle<float> plotBounds() const;
  void closeParameterGesture();
  void endGesture();
  juce::RangedAudioParameter* bandParameter(int);
  void writeStrokeValue(juce::RangedAudioParameter&,float);
  void setBandValue(int, float);
  void setSoloFromX(float);
  void apply(const juce::MouseEvent&, bool);
 };
 class InputSpectrum final : public juce::Component
 {
 public:
  explicit InputSpectrum(WaveEmberProcessor&);
  ~InputSpectrum() override;
  void poll();
  void paint(juce::Graphics&) override;
 private:
  static constexpr int size=SpectrumAnalyzer::size, fifoCapacity=8192;
  WaveEmberProcessor& processor;
  std::array<float,fifoCapacity> incoming{}, incomingRight{};
  SpectrumAnalyzer analyzer, analyzerRight;
  double spectrumSampleRate=0.0;
  juce::uint32 lastSamplesTime=0;
  bool ownsConsumer=false, interfaceAvailable=false, hasFrame=false;
 };
 class FilterResponse final : public juce::Component
 {
 public:
  explicit FilterResponse(WaveEmberProcessor& p) : processor(p) {}
  void setBandLayout(bool enabled) { bandLayout=enabled; poll(); }
  void poll();
  void paint(juce::Graphics&) override;
 private:
  static constexpr int points=256;
  WaveEmberProcessor& processor;
  std::array<float,Evolution::maxBands*5> coefficients{};
  std::array<float,points> response{};
  int validPoints=0;
  bool available=false;
  bool bandLayout=false;
 };
 struct OptionalControl
 {
  juce::String id;
  juce::Label label;
  ParameterSlider slider;
  juce::ComboBox combo;
  std::unique_ptr<ParameterChoiceAttachment> comboAttachment;
  bool isChoice=false, lowMirror=false;
 };
 class EditorTooltip final : public juce::TooltipWindow
 {
 public:
  explicit EditorTooltip(juce::Component& ownerIn) : juce::TooltipWindow(&ownerIn,700), owner(ownerIn) {}
  juce::String getTipFor(juce::Component& component) override
  { return (&component==&owner || owner.isParentOf(&component)) ? juce::TooltipWindow::getTipFor(component) : juce::String(); }
 private:
  juce::Component& owner;
 };
 WaveEmberProcessor& processor;
 std::unique_ptr<juce::LookAndFeel> appearance;
 juce::Component panel;
 EditorTooltip tooltipWindow{*this};
 BandMap bandMap;
 InputSpectrum inputSpectrum;
 FilterResponse filterResponse;
 void timerCallback() override;
 std::array<ParameterSlider,7> globals;
 std::array<juce::Label,7> labels;
 std::array<ParameterSlider,3> bandControls;
 std::array<juce::Label,3> bandLabels;
 std::vector<std::unique_ptr<OptionalControl>> optionalControls;
 juce::ComboBox modeBox,lengthBox,bandBox,curveBox,viewBox,bankBox;
 CommandMenu presetBox,mapTools;
 juce::Label modeLabel,lengthLabel,bandLabel,curveLabel,presetLabel,bankLabel;
 juce::Label lowStatus,guardStatus,undoConflictNote;
 ControlButton<juce::TextButton> variationButton{"NEW VARIATION"}, resetCurveButton{"RESET CURVE"}, carrierSetupButton{"CARRIER"}, carrierTextureButton{"TEXTURE"}, carrierEnvelopeButton{"ENV"}, carrierMidiButton{"MIDI MAP"}, carrierMixButton{"CONTOUR / MIX"};
 ControlButton<juce::TextButton> analysisSetupButton{"ANALYSIS"};
 ControlButton<juce::TextButton> analysisDetailButton{"DETAIL"};
 ControlButton<juce::TextButton> carrierShapeButton{"SHAPE"};
 ControlButton<juce::TextButton> outputSetupButton{"STAB+"}, outputLowButton{"LOW"};
 ControlButton<juce::TextButton> compareButton{"A/B: A"}, undoButton{"UNDO"}, skipUndoButton{"SKIP"};
 std::vector<juce::RangedAudioParameter*> compareParameters;
 std::array<std::vector<float>,2> compareValues;
 struct PresetState
 {
  juce::String name;
  std::vector<float> appliedValues;
 };
 std::array<PresetState,2> comparePresets;
 int compareActive=0; bool compareInitialized=false;
 unsigned observedStateRevision=0;
 ControlButton<juce::ToggleButton> freezeButton{"FREEZE MOD"};
 std::unique_ptr<juce::ParameterAttachment> freezeAttachment;
 std::unique_ptr<ParameterChoiceAttachment> modeAttachment,lengthAttachment,bankAttachment;
 int displayedBank=-1, displayedMapCount=-1;
 std::array<float,Evolution::maxBands> mapClipboard {};
 int mapClipboardCount=0;
 float inputPeak=0.0f, outputPeak=0.0f;
 std::uint64_t lastMeterSequence=0, lastInputOverSequence=0, lastOutputOverSequence=0, lastSidechainSignalSequence=0;
 juce::uint32 inputOverUntil=0, outputOverUntil=0, sidechainSignalUntil=0;
 bool inputOverActive=false, outputOverActive=false, sidechainSignalActive=false;
 bool metersAvailable=false;
 void applyFactoryPreset(int,const juce::String&);
 void updateCompareSlot(int);
 void updatePresetLabel();
 void finishSoundEdits();
 void syncRestoredState();
 void updateUndoButton();
 void refreshPage(juce::Button&);
 void attachBand();
 void addOptional(const char*, const char*);
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveEmberEditor)
};










