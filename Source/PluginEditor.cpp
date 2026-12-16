#include "PluginEditor.h"
#include "CurveTools.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>

namespace
{
constexpr juce::uint32 accent = 0xfff7aa71;
constexpr juce::uint32 signal = 0xff79d7cd;
constexpr juce::uint32 textInk = 0xffeee8df;
constexpr juce::uint32 muted = 0xffb4aeb0;
constexpr juce::uint32 background = 0xff151419;
constexpr juce::uint32 surface = 0xff201e25;
constexpr juce::uint32 field = 0xff27252d;
constexpr juce::uint32 edge = 0xff48434c;
constexpr juce::uint32 screen = 0xff181c23;
constexpr juce::uint32 grid = 0xff353a45;

class EmberLookAndFeel final : public juce::LookAndFeel_V4
{
public:
 EmberLookAndFeel()
 {
  setColour(juce::TextButton::buttonColourId,juce::Colour(field));
  setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff52372e));
  setColour(juce::TextButton::textColourOffId,juce::Colour(textInk));
  setColour(juce::TextButton::textColourOnId,juce::Colour(0xffffd0a6));
  setColour(juce::ToggleButton::textColourId,juce::Colour(textInk));
  setColour(juce::ToggleButton::tickColourId,juce::Colour(accent));
  setColour(juce::ToggleButton::tickDisabledColourId,juce::Colour(edge));
  setColour(juce::ComboBox::backgroundColourId,juce::Colour(field));
  setColour(juce::ComboBox::textColourId,juce::Colour(textInk));
  setColour(juce::ComboBox::outlineColourId,juce::Colour(edge));
  setColour(juce::ComboBox::arrowColourId,juce::Colour(muted));
  setColour(juce::PopupMenu::backgroundColourId,juce::Colour(surface));
  setColour(juce::PopupMenu::textColourId,juce::Colour(textInk));
  setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff52372e));
  setColour(juce::PopupMenu::highlightedTextColourId,juce::Colour(0xffffd0a6));
  setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff19181e));
  setColour(juce::Slider::textBoxTextColourId,juce::Colour(textInk));
  setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xff403a45));
  setColour(juce::TooltipWindow::backgroundColourId,juce::Colour(field));
  setColour(juce::TooltipWindow::textColourId,juce::Colour(textInk));
  setColour(juce::TooltipWindow::outlineColourId,juce::Colour(edge));
 }

 juce::Font getTextButtonFont(juce::TextButton&,int height) override
 {
  return juce::Font(juce::FontOptions(juce::jlimit(11.0f,13.0f,float(height)*0.55f),juce::Font::bold));
 }

 juce::Font getComboBoxFont(juce::ComboBox& box) override
 {
  return juce::Font(juce::FontOptions(juce::jlimit(12.0f,14.0f,float(box.getHeight())*0.56f)));
 }

 void drawButtonBackground(juce::Graphics& g,juce::Button& button,const juce::Colour& colour,
                           bool hover,bool down) override
 {
  const auto bounds=button.getLocalBounds().toFloat().reduced(0.5f);
  const bool selected=button.getToggleState();
  const auto fill=down ? colour.darker(0.24f) : hover ? colour.brighter(0.17f) : colour;
  g.setColour(fill.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.55f));
  g.fillRoundedRectangle(bounds,4.0f);
  g.setColour(juce::Colour(selected ? accent : edge).withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f));
  g.drawRoundedRectangle(bounds,4.0f,1.0f);
 }

 void drawComboBox(juce::Graphics& g,int width,int height,bool down,int,int,int,int,juce::ComboBox& box) override
 {
  const auto bounds=juce::Rectangle<float>(float(width),float(height)).reduced(0.5f);
  const bool focused=box.isEnabled() && (box.hasKeyboardFocus(true) || box.isPopupActive());
  g.setColour(juce::Colour(down ? edge : field).withMultipliedAlpha(box.isEnabled() ? 1.0f : 0.55f));
  g.fillRoundedRectangle(bounds,4.0f);
  g.setColour(juce::Colour(focused ? accent : edge));
  g.drawRoundedRectangle(bounds,4.0f,1.0f);
  const float cx=bounds.getRight()-13.0f, cy=bounds.getCentreY();
  juce::Path chevron;
  chevron.startNewSubPath(cx-3.5f,cy-1.5f);
  chevron.lineTo(cx,cy+2.0f);
  chevron.lineTo(cx+3.5f,cy-1.5f);
  g.setColour(juce::Colour(muted).withMultipliedAlpha(box.isEnabled() ? 1.0f : 0.4f));
  g.strokePath(chevron,juce::PathStrokeType(1.35f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
 }

 void drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float value,
                       float start,float end,juce::Slider& slider) override
 {
  const auto centre=juce::Rectangle<float>(float(x),float(y),float(width),float(height)).getCentre();
  const float radius=0.5f*float(std::min(width,height))-3.4f;
  if(radius<=5.0f) return;
  const auto disk=juce::Rectangle<float>(radius*1.48f,radius*1.48f).withCentre(centre);
  const auto active=juce::Colour(slider.getName()=="WET MIX" ? signal : accent);
  juce::Path ring;
  ring.addCentredArc(centre.x,centre.y,radius,radius,0.0f,start,end,true);
  const juce::PathStrokeType stroke(2.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded);
  g.setColour(juce::Colour(edge));
  g.strokePath(ring,stroke);
  const float angle=start+value*(end-start);
  if(value>0.0f) {
   juce::Path sweep;
   sweep.addCentredArc(centre.x,centre.y,radius,radius,0.0f,start,angle,true);
   g.setColour(active.withMultipliedAlpha(slider.isEnabled() ? 1.0f : 0.35f));
   g.strokePath(sweep,stroke);
  }
  g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3540),disk.getTopLeft(),
                                          juce::Colour(0xff24212a),disk.getBottomLeft(),false));
  g.fillEllipse(disk);
  g.setColour(juce::Colour(0xff514a56));
  g.drawEllipse(disk,1.0f);
  const auto direction=juce::Point<float>(std::sin(angle),-std::cos(angle));
  g.setColour(slider.isEnabled() ? juce::Colour(textInk) : juce::Colour(muted).withAlpha(0.45f));
  g.drawLine(juce::Line<float>(centre+direction*(radius*0.31f),centre+direction*(radius*0.61f)),1.8f);
 }

 void drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,float position,
                       float low,float high,juce::Slider::SliderStyle style,juce::Slider& slider) override
 {
  if(style!=juce::Slider::LinearHorizontal) {
   juce::LookAndFeel_V4::drawLinearSlider(g,x,y,width,height,position,low,high,style,slider);
   return;
  }
  const float cy=float(y)+float(height)*0.5f;
  const auto rail=juce::Rectangle<float>(float(x),cy-1.5f,float(width),3.0f);
  const auto fill=rail.withWidth(juce::jlimit(0.0f,rail.getWidth(),position-rail.getX()));
  const auto amount=juce::Colour(accent).withMultipliedAlpha(slider.isEnabled() ? 1.0f : 0.35f);
  g.setColour(juce::Colour(edge));
  g.fillRoundedRectangle(rail,1.5f);
  g.setColour(amount);
  g.fillRoundedRectangle(fill,1.5f);
  g.fillRoundedRectangle(position-2.5f,cy-5.5f,5.0f,11.0f,1.6f);
 }
};

constexpr float minFreq = 80.0f, maxFreq = 12000.0f;
float frequencyX(float frequency, juce::Rectangle<float> plot)
{
 return plot.getX()+plot.getWidth()*std::log(frequency/minFreq)/std::log(maxFreq/minFreq);
}
template<typename T, typename = void> struct HasFilterResponse : std::false_type {};
template<typename T> struct HasFilterResponse<T, std::void_t<decltype(std::declval<const T&>().readFilterCoefficients(static_cast<float*>(nullptr)))>> : std::true_type {};
template<typename T> bool readFilterResponse(const T& processor, float* destination)
{
 if constexpr (HasFilterResponse<T>::value) { processor.readFilterCoefficients(destination); return true; }
 else { return false; }
}
// Each section is (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2).
double filterResponseDb(const float* coefficients, int sections, double frequency, double sampleRate)
{
 const double omega=juce::MathConstants<double>::twoPi*frequency/sampleRate;
 const std::complex<double> z1(std::cos(omega),-std::sin(omega)), z2=z1*z1;
 double db=0.0;
 for(int i=0;i<sections;++i) {
  const auto* c=coefficients+5*i;
  const auto numerator=double(c[0])+double(c[1])*z1+double(c[2])*z2;
  const auto denominator=1.0+double(c[3])*z1+double(c[4])*z2;
  const double numeratorMagnitude=std::abs(numerator), denominatorMagnitude=std::abs(denominator);
  if(!std::isfinite(numeratorMagnitude) || !std::isfinite(denominatorMagnitude) || denominatorMagnitude<1.0e-20)
   return std::numeric_limits<double>::quiet_NaN();
  db+=20.0*std::log10(std::max(numeratorMagnitude,1.0e-20)/denominatorMagnitude);
 }
 return db;
}
template<typename T, typename = void> struct HasSpectrum : std::false_type {};
template<typename T> struct HasSpectrum<T, std::void_t<decltype(std::declval<T&>().readSpectrumSamples(static_cast<float*>(nullptr),static_cast<float*>(nullptr),0))>> : std::true_type {};
template<typename T> int readSpectrum(T& processor, float* left, float* right, int maximum, bool& available)
{
 if constexpr (HasSpectrum<T>::value) { available=true; return processor.readSpectrumSamples(left,right,maximum); }
 else { available=false; return 0; }
}
// The FIFO has one consumer. Editors are constructed and destroyed on the message thread.
std::vector<WaveEmberProcessor*>& spectrumConsumers()
{
 static std::vector<WaveEmberProcessor*> consumers;
 return consumers;
}
template<typename T, typename = void> struct HasPeakMeters : std::false_type {};
template<typename T> struct HasPeakMeters<T, std::void_t<decltype(std::declval<const T&>().getInputPeak()),
                                                          decltype(std::declval<const T&>().getOutputPeak())>> : std::true_type {};
template<typename T> void readPeaks(const T& processor, float& input, float& output, bool& available)
{
 if constexpr (HasPeakMeters<T>::value) {
  input=processor.getInputPeak(); output=processor.getOutputPeak(); available=true;
 } else { input=output=0.0f; available=false; }
}
void setupLabel(juce::Label& label, const juce::String& text)
{
 label.setText(text,juce::dontSendNotification);
 label.setColour(juce::Label::textColourId,juce::Colour(muted));
 label.setFont(juce::FontOptions(12.0f));
}
void drawMeter(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& name, float peak, bool available, bool overHeld)
{
 g.setColour(juce::Colour(muted)); g.setFont(juce::FontOptions(11.0f));
 g.drawText(name,bounds.removeFromLeft(50),juce::Justification::centredLeft);
 auto text=bounds.removeFromRight(84);
 auto bar=bounds.reduced(2,5).toFloat();
 g.setColour(juce::Colour(field)); g.fillRoundedRectangle(bar,2.0f);
 if(available) {
  const auto db=juce::Decibels::gainToDecibels(std::isfinite(peak) ? juce::jmax(0.0f,peak) : 0.0f,-60.0f);
  auto fill=bar.withWidth(bar.getWidth()*juce::jlimit(0.0f,1.0f,(db+60.0f)/60.0f));
  const bool over=overHeld || peak>=1.0f;
  g.setColour(juce::Colour(over ? 0xffff6b6b : name=="IN" ? signal : accent)); g.fillRoundedRectangle(fill,2.0f);
  g.setColour(juce::Colour(over ? 0xffff6b6b : muted));
  g.drawText(db <= -60.0f ? "-inf dBFS" : juce::String(db,1)+" dBFS",text,juce::Justification::centredRight);
 } else { g.setColour(juce::Colour(muted)); g.drawText("N/A",text,juce::Justification::centredRight); }
}
}

WaveEmberEditor::WaveEmberEditor(WaveEmberProcessor& p)
 : AudioProcessorEditor(p),processor(p),appearance(std::make_unique<EmberLookAndFeel>()),
   bandMap(p),inputSpectrum(p),filterResponse(p)
{
 panel.setLookAndFeel(appearance.get());
 observedStateRevision=processor.editHistory().stateRevision();
 lastInputOverSequence=processor.getInputOverSequence();
 lastOutputOverSequence=processor.getOutputOverSequence();
 lastSidechainSignalSequence=processor.getSidechainSignalSequence();
 addAndMakeVisible(panel);
 panel.setInterceptsMouseClicks(false,true);
 for(auto* parameter:p.getParameters()) if(auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(parameter)) compareParameters.push_back(ranged);
 for(auto& values:compareValues) values.resize(compareParameters.size());
 compareButton.setTooltip("Switch between two temporary parameter snapshots. To compare a preset, switch to B first, apply the preset, then switch back to A. The first switch copies the current sound. Loading state from the host or closing the editor clears both snapshots.");
 compareButton.onClick=[this] {
  syncRestoredState();
  finishSoundEdits();
  presetBox.hidePopup();
  presetBox.setSelectedId(0,juce::dontSendNotification);
  const int previous=compareActive;
  auto& current=compareValues[size_t(compareActive)];
  for(size_t i=0;i<compareParameters.size();++i) current[i]=compareParameters[i]->getValue();
  const int next=1-compareActive;
  if(!compareInitialized) {
   compareValues[size_t(next)]=current;
   comparePresets[size_t(next)]=comparePresets[size_t(compareActive)];
   compareInitialized=true;
   updateCompareSlot(next);
   updateUndoButton();
   return;
  }
  ControlEditHistory::Batch batch(processor.editHistory());
  for(size_t i=0;i<compareParameters.size();++i) {
   auto* parameter=compareParameters[i];const float value=compareValues[size_t(next)][i];
   batch.set(*parameter,value);
  }
  updateCompareSlot(next);
  const auto editor=juce::Component::SafePointer<WaveEmberEditor>(this);
  batch.commit([editor,previous] {
   if(editor) editor->updateCompareSlot(previous);
  },ControlEditHistory::UndoBoundary::comparisonSwitch);
  updatePresetLabel();
  updateUndoButton();
 };
 panel.addAndMakeVisible(compareButton);
 undoButton.onClick=[this] {
  bandMap.cancelGesture();
  auto& edits=processor.editHistory();
  if(!edits.conflictingParameter()) edits.undo();
  updateUndoButton(); updatePresetLabel(); bandMap.repaint();
 };
 panel.addAndMakeVisible(undoButton);
 skipUndoButton.setTitle("Skip conflicting undo entry");
 skipUndoButton.onClick=[this] {
  const bool hadFocus=skipUndoButton.hasKeyboardFocus(false);
  processor.editHistory().skipConflictedEdit();
  updateUndoButton();
  if(hadFocus && undoButton.isEnabled() && undoButton.isShowing()) undoButton.grabKeyboardFocus();
 };
 panel.addChildComponent(skipUndoButton);
 setupLabel(undoConflictNote,{});
 undoConflictNote.setName("Undo conflict");
 undoConflictNote.setColour(juce::Label::textColourId,juce::Colour(accent));
 panel.addChildComponent(undoConflictNote);
 updateUndoButton();
 const char* ids[]={"vocBands","vocWidth","vocAttack","vocRelease","depth","rate","mix"};
 const char* names[]={"VOCODER BANDS","BANDWIDTH x","ATTACK (ms)","RELEASE (ms)","EVOLVE DEPTH","EVOLVE RATE (Hz)","WET MIX"};
 for(size_t i=0;i<globals.size();++i) {
  auto& slider=globals[i]; slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  slider.setTextBoxStyle(juce::Slider::TextBoxBelow,true,72,22);
  slider.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(accent));
  slider.setColour(juce::Slider::thumbColourId,juce::Colour(0xffffc18b));
  panel.addAndMakeVisible(slider); setupLabel(labels[i],names[i]);
  labels[i].setJustificationType(juce::Justification::centred); panel.addAndMakeVisible(labels[i]);
  const int decimals=i==0 ? 0 : (i==2 || i==3) ? 1 : i==5 ? 3 : 2;
  slider.bind(*p.parameters().getParameter(ids[i]),p.editHistory(),names[i],decimals);
 }
 const char* releaseHelp="Short Release follows fast note changes but can increase level movement. Internal Auto/MIDI gently trims extra short-term peaks below 40 ms. STABILIZE is a separate, slower loudness control.";
 globals[3].setTooltip(releaseHelp); labels[3].setTooltip(releaseHelp);
 const char* widthHelp="Base band width. Even Coverage doubles the synthesis width in Input / Direct while the input detector keeps this base width. Increasing BANDWIDTH can reduce gaps, especially at high frequencies, and also changes level and selectivity. Internal carriers and sidechain use the base width. Open Vocoder band layout to see the effective synthesis spans.";
 globals[1].setTooltip(widthHelp); labels[1].setTooltip(widthHelp);
 const char* bnames[]={"DEPTH x","MOTION x","RATE x"};
 for(size_t i=0;i<bandControls.size();++i) {
  auto& slider=bandControls[i]; slider.setSliderStyle(juce::Slider::LinearHorizontal);
  slider.setTextBoxStyle(juce::Slider::TextBoxRight,true,62,22);
  slider.setColour(juce::Slider::trackColourId,juce::Colour(accent)); panel.addAndMakeVisible(slider);
  setupLabel(bandLabels[i],bnames[i]); panel.addAndMakeVisible(bandLabels[i]);
 }
 const auto setUpPages=[this](const std::vector<ControlButton<juce::TextButton>*>& pages) {
  for(auto* page : pages) {
   page->setClickingTogglesState(true);
   page->onClick=[this,pages,page] {
    for(auto* peer : pages)
     if(peer!=page) peer->setToggleState(false,juce::dontSendNotification);
    refreshPage(*page);
   };
   page->moveFocus=[pages,page](int key) {
    const int direction=key==juce::KeyPress::leftKey || key==juce::KeyPress::upKey ? -1
                      : key==juce::KeyPress::rightKey || key==juce::KeyPress::downKey ? 1 : 0;
    if(direction==0) return false;
    const auto count=int(pages.size());
    const auto index=int(std::find(pages.begin(),pages.end(),page)-pages.begin());
    for(int step=1;step<count;++step)
     if(auto* next=pages[size_t((index+count+direction*step)%count)];next->isEnabled() && next->isShowing()) {
      next->grabKeyboardFocus();
      break;
     }
    return true;
   };
   panel.addAndMakeVisible(*page);
  }
 };
 carrierMixButton.setTooltip("Show carrier pass and contour settings.");
 carrierShapeButton.setTooltip("Show carrier distortion, sample reduction and ring modulation.");
 carrierMidiButton.setTooltip("Show MIDI pedals and expression routing.");
 carrierEnvelopeButton.setTooltip("Show MIDI carrier envelope, velocity and bend controls.");
 carrierTextureButton.setTooltip("Show unison and sub-oscillator controls.");
 setUpPages({&carrierEnvelopeButton,&carrierMidiButton,&carrierTextureButton,&carrierMixButton,&carrierShapeButton});
 carrierSetupButton.setClickingTogglesState(true); carrierSetupButton.setTooltip("Show internal carrier pitch, filter, gain and stereo controls.");
 carrierSetupButton.onClick=[this] { refreshPage(carrierSetupButton); }; panel.addAndMakeVisible(carrierSetupButton);
 analysisSetupButton.setClickingTogglesState(true); analysisSetupButton.setTooltip("Show vocoder analysis filters, drive, transient detail and wet stereo width.");
 analysisSetupButton.onClick=[this] { refreshPage(analysisSetupButton); }; panel.addAndMakeVisible(analysisSetupButton);
 analysisDetailButton.setClickingTogglesState(true); analysisDetailButton.setTooltip("Show unvoiced detail and transient detector settings."); analysisDetailButton.onClick=[this] {refreshPage(analysisDetailButton);}; panel.addAndMakeVisible(analysisDetailButton);
 outputSetupButton.setTooltip("Show stabilizer, Direct transient guard and output soft clipping. GUARD and SMTH indicate active controls; SET indicates saved settings inactive without Direct dynamics.");
 outputLowButton.setTooltip("Show low preservation and Direct dynamics. AUT means automatic bass polarity; INV means inverted polarity; DYN means Direct dynamics is active. SET means a saved setting is inactive outside Direct.");
 setUpPages({&outputLowButton,&outputSetupButton});
 lowStatus.setName("LOW status");
 guardStatus.setName("STAB status");
 for(auto* status : {&lowStatus,&guardStatus}) {
  setupLabel(*status,{});
  status->setJustificationType(juce::Justification::centred);
  status->setInterceptsMouseClicks(false,false);
  status->setColour(juce::Label::textColourId,juce::Colour(accent));
  panel.addAndMakeVisible(*status);
 }
 bankBox.addItemList({"Classic","Warm","Digital"},1); panel.addAndMakeVisible(bankBox);
 setupLabel(bankLabel,"CARRIER BANK"); panel.addAndMakeVisible(bankLabel);
 bankAttachment=std::make_unique<ParameterChoiceAttachment>(*p.parameters().getParameter("sourceBank"),p.editHistory(),bankBox);
 modeBox.addItemList({"Free","Host Loop"},1);
 lengthBox.addItemList({"1 Beat","2 Beats","4 Beats","8 Beats","16 Beats"},1);
 for(int i=1;i<=Evolution::maxBands;++i) bandBox.addItem("Point "+juce::String(i),i);
 bandBox.setTooltip("Points above MAP POINTS are inactive but retain their settings; they can still be edited.");
 bandBox.setSelectedId(1,juce::dontSendNotification);
 bandBox.onChange=[this] { attachBand(); bandMap.setSelectedBand(bandBox.getSelectedId()); };
  mapTools.addItemList({"Smooth active points","Flip vertically","Copy curve","Paste curve","Rotate left","Rotate right","Randomize points","Quantize to 8 steps","Mirror low / high","Soften toward neutral","Exaggerate from neutral","Humanize gently","Connect first and last","Flatten to selected point"},1);
 mapTools.setItemEnabled(4,false);
 mapTools.setTextWhenNothingSelected("MAP TOOLS..."); panel.addAndMakeVisible(mapTools);
 mapTools.onChange=[this] {
  bandMap.cancelGesture();
  const int action=mapTools.getSelectedId(), selected=juce::jlimit(0,11,curveBox.getSelectedId()-1);
  if(action==0) return;
  ControlEditHistory::Batch batch(processor.editHistory());
  const char* ids[]={"bandDepth","bandMotion","bandRate","bandEq","bandGate","bandBalance","bandAttack","bandRelease","bandHold","bandWidth","bandShift","bandSaturation"};
  const int count=juce::jlimit(2,Evolution::maxBands,int(processor.parameters().getRawParameterValue("bands")->load()));
  std::array<juce::RangedAudioParameter*,Evolution::maxBands> parameters {};
  std::array<float,Evolution::maxBands> values {};
  for(int i=0;i<count;++i) { parameters[size_t(i)]=processor.parameters().getParameter(juce::String(ids[selected])+juce::String(i+1)); if(parameters[size_t(i)]!=nullptr) values[size_t(i)]=parameters[size_t(i)]->getValue(); }
  CurveTools::Points transformed=values;
  if(action>=9 && action<=14) {
   CurveTools::Points random{};
   if(action==12) for(int i=0;i<count;++i) random[size_t(i)]=juce::Random::getSystemRandom().nextFloat();
   const float neutral=parameters[0]!=nullptr ? parameters[0]->getDefaultValue() : 0.5f;
   transformed=CurveTools::apply(static_cast<CurveTools::Action>(action-9),values,count,neutral,bandBox.getSelectedId()-1,random);
   // The selector can point outside the active range; use that point's stored
   // value as the source while still modifying only currently active points.
   if(action==14) if(auto* chosen=processor.parameters().getParameter(juce::String(ids[selected])+juce::String(juce::jlimit(1,Evolution::maxBands,bandBox.getSelectedId()))))
    for(int i=0;i<count;++i) transformed[size_t(i)]=chosen->getValue();
  }
  if(action==3) {
   mapClipboard=values; mapClipboardCount=count; mapTools.setItemEnabled(4,true);
  } else if(action!=4 || mapClipboardCount>=2) {
   for(int i=0;i<count;++i) if(auto* param=parameters[size_t(i)]) {
    float value=values[size_t(i)];
    switch(action) {
     case 1: if(i>0 && i<count-1) value=(values[size_t(i-1)]+2.0f*value+values[size_t(i+1)])/4.0f; break;
     case 2: value=1.0f-value; break;
     case 4: {
      const float x=float(i)*float(mapClipboardCount-1)/float(count-1);
      const int a=juce::jlimit(0,mapClipboardCount-1,int(x)), b=juce::jmin(mapClipboardCount-1,a+1);
      value=mapClipboard[size_t(a)]+(x-float(a))*(mapClipboard[size_t(b)]-mapClipboard[size_t(a)]); break;
     }
     case 5: value=values[size_t((i+1)%count)]; break;
     case 6: value=values[size_t((i+count-1)%count)]; break;
     case 7: value=juce::Random::getSystemRandom().nextFloat(); break;
     case 8: value=std::round(value*7.0f)/7.0f; break;
     case 9: case 10: case 11: case 12: case 13: case 14: value=transformed[size_t(i)]; break;
     default: continue;
    }
    batch.set(*param,juce::jlimit(0.0f,1.0f,value));
   }
  }
   batch.commit();
   mapTools.setSelectedId(0,juce::dontSendNotification); bandMap.repaint();
 };
 curveBox.addItemList({"Depth","Motion","Rate","Band Gain","Gate Offset","Band Balance","Attack Scale","Release Scale","Hold Scale","Band Width","Mod Shift","Env Saturation"},1); curveBox.setSelectedId(1,juce::dontSendNotification);
 curveBox.onChange=[this] { bandMap.setCurve(curveBox.getSelectedId()-1); attachBand(); };
 presetBox.addItemList({"Warm Drift","Digital Motion","Carrier Breath","Cross Current","Clear Speech","Auto Robot","Drum Sparks","Wide Pad","Bass Anchor","Fast Carrier","Air Coverage","Air Gentle","Balanced Carrier","Chord Carrier","Noise Veil","Bass Blend"},1);
 presetBox.setTextWhenNothingSelected("Choose a preset...");
 presetBox.setTooltip("Selecting a factory preset replaces the parameters and curves in the active slot. Switch to B first for a temporary comparison. An asterisk marks changes to the factory sound. Save the project to keep the current parameters.");
 presetBox.onChange=[this] {
  const int selected=presetBox.getSelectedId();
  if(selected<=0) return;
  applyFactoryPreset(selected,presetBox.getText());
  if(selected==11 || selected==12) {
   viewBox.setSelectedId(1,juce::sendNotificationSync);
   curveBox.setSelectedId(10,juce::sendNotificationSync);
  }
  presetBox.setSelectedId(0,juce::dontSendNotification);
  updatePresetLabel();
 };
 for(auto* box : {&modeBox,&lengthBox,&bandBox,&curveBox}) panel.addAndMakeVisible(box);
 panel.addAndMakeVisible(presetBox);
 viewBox.addItemList({"Envelope + edit map","Input spectrum","Evolution filter model","Vocoder band layout"},1);
 viewBox.setSelectedId(1,juce::dontSendNotification); panel.addAndMakeVisible(viewBox);
 viewBox.onChange=[this] {
  if(viewBox.getSelectedId()!=1)bandMap.cancelGesture();
  bandMap.setVisible(viewBox.getSelectedId()==1);
  inputSpectrum.setVisible(viewBox.getSelectedId()==2);
  filterResponse.setBandLayout(viewBox.getSelectedId()==4);
  filterResponse.setVisible(viewBox.getSelectedId()==3 || viewBox.getSelectedId()==4);
  inputSpectrum.poll(); // Transfer ownership immediately when changing views.
 };
 setupLabel(modeLabel,"MOTION MODE"); setupLabel(lengthLabel,"LOOP LENGTH");
 setupLabel(bandLabel,"MAP POINT"); setupLabel(curveLabel,"CURVE"); setupLabel(presetLabel,"FACTORY");
 for(auto* label : {&modeLabel,&lengthLabel,&bandLabel,&curveLabel,&presetLabel}) panel.addAndMakeVisible(label);
 modeAttachment=std::make_unique<ParameterChoiceAttachment>(*p.parameters().getParameter("mode"),p.editHistory(),modeBox);
 lengthAttachment=std::make_unique<ParameterChoiceAttachment>(*p.parameters().getParameter("loopBeats"),p.editHistory(),lengthBox);
 panel.addAndMakeVisible(freezeButton);
 auto* freeze=p.parameters().getParameter("vocFreeze");
 freezeAttachment=std::make_unique<juce::ParameterAttachment>(*freeze,[this](float value) {
  freezeButton.setToggleState(value>=0.5f,juce::dontSendNotification);
 },nullptr);
 freezeAttachment->sendInitialUpdate();
 freezeButton.onClick=[this,freeze] {
  ControlEditHistory::Batch batch(processor.editHistory());
  batch.set(*freeze,freezeButton.getToggleState() ? 1.0f : 0.0f);
  batch.commit();
 };
 panel.addAndMakeVisible(resetCurveButton);
 resetCurveButton.setTooltip("Reset only the active map points of the selected curve; inactive points and other curves are preserved.");
 resetCurveButton.onClick=[this] {
  bandMap.cancelGesture();
  const char* ids[]={"bandDepth","bandMotion","bandRate","bandEq","bandGate","bandBalance","bandAttack","bandRelease","bandHold","bandWidth","bandShift","bandSaturation"};
  const int selected=juce::jlimit(0,11,curveBox.getSelectedId()-1);
  const int count=juce::jlimit(2,Evolution::maxBands,int(processor.parameters().getRawParameterValue("bands")->load()));
  ControlEditHistory::Batch batch(processor.editHistory());
  for(int i=1;i<=count;++i) if(auto* param=processor.parameters().getParameter(juce::String(ids[selected])+juce::String(i))) {
   batch.set(*param,param->getDefaultValue());
  }
  batch.commit();
  bandMap.repaint();
 };
 panel.addAndMakeVisible(variationButton);
 variationButton.onClick=[this] {
  if(auto* param=processor.parameters().getParameter("variation")) {
   const auto current=juce::roundToInt(param->convertFrom0to1(param->getValue()));
   auto next=1+juce::Random::getSystemRandom().nextInt(999);
   if(next>=current) ++next;
   ControlEditHistory::Batch batch(processor.editHistory());
   batch.set(*param,param->convertTo0to1(float(next)));
   batch.commit();
  }
 };
 addOptional("carrierPass","CARRIER PASS"); addOptional("carrierPassLP","PASS LP (Hz)"); addOptional("passContour","MOD CONTOUR");
 addOptional("carrierDrive","DRIVE"); addOptional("carrierFold","FOLD"); addOptional("carrierCrush","BITCRUSH"); addOptional("carrierRate","DOWNSAMPLE"); addOptional("carrierRing","RING MIX"); addOptional("carrierRingHz","RING Hz"); addOptional("synthesisShift","CARR GRID st");
 addOptional("passContourDepth","MOD DEPTH"); addOptional("noiseContour","NOISE CONTOUR"); addOptional("noiseCutoff","NOISE HP (Hz)"); addOptional("noiseRateComp","NOISE RATE");
 addOptional("sustainPedal","SUSTAIN CC64"); addOptional("sostenutoPedal","SOSTENUTO CC66"); addOptional("softDepth","SOFT CC67");
 addOptional("wheelToUnison","WHEEL > UNI"); addOptional("pressureDepth","PRESSURE"); addOptional("bendSlew","BEND SLEW ms");
 addOptional("voiceAttack","ATTACK (ms)"); addOptional("voiceDecay","DECAY (ms)"); addOptional("voiceSustain","SUSTAIN");
 addOptional("voiceRelease","RELEASE (ms)"); addOptional("velocitySensitivity","VELOCITY"); addOptional("bendRange","BEND (st)");
 addOptional("carrierUnison","UNISON"); addOptional("carrierDetune","DETUNE (ct)"); addOptional("carrierBlend","BLEND");
 addOptional("carrierSpread","SPREAD"); addOptional("carrierSub","SUB LEVEL"); addOptional("carrierSubOct","SUB OCTAVE");
 addOptional("carrierOctave","OCTAVE"); addOptional("carrierFine","FINE (cents)"); addOptional("carrierGain","GAIN (dB)");
 addOptional("carrierHP","HP (Hz)"); addOptional("carrierLP","LP (Hz)"); addOptional("carrierPhase","PHASE (deg)");
 addOptional("analysisGain","ANALYSIS dB"); addOptional("analysisHP","ANALYSIS HP"); addOptional("analysisLP","ANALYSIS LP");
 addOptional("analysisDrive","ANALYSIS DRIVE"); addOptional("transientMix","TRANSIENT"); addOptional("wetWidth","WET WIDTH"); addOptional("envelopeLink","ENV LINK"); addOptional("monitorMode","MONITOR");
 addOptional("unvoicedMix","UNVOICED"); addOptional("unvoicedCutoff","UNVOICED HP"); addOptional("unvoicedThreshold","UV THRESHOLD");
 addOptional("transientCutoff","TRANSIENT HP"); addOptional("transientRelease","TRANSIENT ms"); addOptional("transientSensitivity","TRANSIENT SENS");
 addOptional("sidechainRole","SIDE ROLE");
 addOptional("soloFrequency","BAND SOLO");
 addOptional("gateDb","MOD GATE dB"); addOptional("analysisWidth","MOD WIDTH x");
 addOptional("modPass","MOD PASS"); addOptional("modHighpass","MOD HP (Hz)");
 addOptional("envelopeMode","DETECTOR"); addOptional("filterOrder","FILTER DETAIL");
 addOptional("formant","FORMANT (st)"); addOptional("carrierNoise","NOISE");
 addOptional("bands","MAP POINTS"); addOptional("vocHold","HOLD (ms)"); addOptional("motion","MAPPING MOTION"); addOptional("link","EVOLVE LINK");
 addOptional("directGuard","DYN GUARD"); addOptional("directSmooth","DYN SMOOTH");
 addOptional("lowPreserve","LOW KEEP"); addOptional("lowCutoff","LOW FREQ (Hz)"); addOptional("lowPolarity","LOW POLARITY"); addOptional("lowAuto","LOW AUTO"); addOptional("lowAware","AUTO MODE"); addOptional("directDynamics","DIRECT DYN"); addOptional("transientMix","TRANSIENT"); optionalControls.back()->lowMirror=true;
 addOptional("stabilizeRange","MAX BOOST"); addOptional("stabilizeTime","STAB RESPONSE");
 addOptional("stabilize","STABILIZE"); addOptional("output","OUTPUT (dB)");
 addOptional("outputClip","SOFT CLIP"); addOptional("clipCeiling","CLIP CEIL dB"); addOptional("clipQuality","CLIP MODE");
 addOptional("sourceMode","SOURCE MODE"); addOptional("sourceWave","SOURCE WAVE");
 addOptional("sourcePitch","AUTO MIDI NOTE"); addOptional("fusionMode","FUSION MODE");
 addOptional("fusionBlend","CARRIER > VOCODE"); addOptional("color","COLOR"); addOptional("evolveStyle","EVOLVE STYLE");
 attachBand(); panel.addAndMakeVisible(bandMap); panel.addAndMakeVisible(inputSpectrum); panel.addAndMakeVisible(filterResponse);
 bandMap.setName("Envelope edit map");
 inputSpectrum.setName("Input spectrum");
 filterResponse.setName("Filter response");
 bandMap.onSelect=[this](int band) { bandBox.setSelectedId(band,juce::sendNotificationSync); };
 lastMeterSequence=processor.getMeterSequence();
 readPeaks(processor,inputPeak,outputPeak,metersAvailable);
 inputSpectrum.setVisible(false); filterResponse.setVisible(false);
 if(processor.parameters().getRawParameterValue("sourceMode")->load()>3.5f &&
    processor.parameters().getRawParameterValue("lowPreserve")->load()>0.005f)
  outputLowButton.setToggleState(true,juce::dontSendNotification);
 setResizable(true,false); setResizeLimits(864,738,1440,1230);
 if(auto* constrainer=getConstrainer()) constrainer->setFixedAspectRatio(960.0/820.0);
 int order=1;
 const auto setTabOrder=[&order](std::initializer_list<juce::Component*> controls) {
  for(auto* control : controls) control->setExplicitFocusOrder(order++);
 };
 setTabOrder({&presetBox,&compareButton,&undoButton,&skipUndoButton});
 // Source mode is created with the other parameter choices but lives in the signal strip.
 for(auto& item : optionalControls)
  if(item->id=="sourceMode") item->combo.setExplicitFocusOrder(order++);
 bankBox.setExplicitFocusOrder(order++);
 for(auto& slider : globals) slider.setExplicitFocusOrder(order++);
 setTabOrder({&viewBox,&freezeButton,&curveBox,&mapTools,&resetCurveButton,&bandBox});
 for(auto& slider : bandControls) slider.setExplicitFocusOrder(order++);
 setTabOrder({&modeBox,&lengthBox,&variationButton});
 order=100;
 setTabOrder({&carrierSetupButton,&carrierMixButton,&carrierShapeButton,&carrierMidiButton,
              &carrierEnvelopeButton,&carrierTextureButton});
 order=132;
 setTabOrder({&analysisSetupButton,&analysisDetailButton});
 order=164;
 setTabOrder({&outputLowButton,&outputSetupButton});
 startTimerHz(30); setSize(960,820);
}
WaveEmberEditor::~WaveEmberEditor()
{
 stopTimer();
 panel.setLookAndFeel(nullptr);
}
void WaveEmberEditor::addOptional(const char* id, const char* name)
{
 auto* param=processor.parameters().getParameter(id);
 if(param==nullptr) return;
 auto item=std::make_unique<OptionalControl>(); item->id=id; setupLabel(item->label,name); panel.addAndMakeVisible(item->label);
 if(auto* choice=dynamic_cast<juce::AudioParameterChoice*>(param)) {
  item->isChoice=true; item->combo.addItemList(choice->choices,1); panel.addAndMakeVisible(item->combo);
  item->combo.setName(name);
  item->combo.setTitle(name);
  item->comboAttachment=std::make_unique<ParameterChoiceAttachment>(*choice,processor.editHistory(),item->combo);
 } else {
  item->slider.setSliderStyle(juce::Slider::LinearHorizontal);
  item->slider.setTextBoxStyle(juce::Slider::TextBoxRight,true,62,22);
  item->slider.setColour(juce::Slider::trackColourId,juce::Colour(accent)); panel.addAndMakeVisible(item->slider);
  const int decimals=dynamic_cast<juce::AudioParameterInt*>(param)!=nullptr ? 0 :
                      (item->id=="output" || item->id=="vocHold" || item->id=="formant" || item->id=="gateDb" || item->id=="carrierGain" || item->id=="analysisGain" || item->id=="transientSensitivity" || item->id=="synthesisShift" || item->id=="clipCeiling") ? 1 : (item->id=="modHighpass" || item->id=="carrierHP" || item->id=="carrierLP" || item->id=="carrierFine" || item->id=="carrierPhase" || item->id=="carrierPassLP" || item->id=="noiseCutoff" || item->id=="analysisHP" || item->id=="analysisLP" || item->id=="unvoicedCutoff" || item->id=="transientCutoff" || item->id=="transientRelease" || item->id=="soloFrequency" || item->id=="carrierRingHz" || item->id=="lowCutoff") ? 0 : 2;
  item->slider.bind(*param,processor.editHistory(),name,decimals);
 }
 if(item->id=="sourceMode") {const char* help="Evolution Only keeps evolution and optional MOD PASS active. Use the host bypass for dry audio. Input / Direct: no MIDI needed. Internal Auto and MIDI use the synth as carrier; Sidechain uses the external bus.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="sustainPedal") {const char* help="MIDI sustain pedal (CC64). When On in Internal MIDI mode, notes released while the pedal is down continue until the pedal is raised. Chord Carrier enables this by default.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="sostenutoPedal") {const char* help="MIDI sostenuto pedal (CC66). When On in Internal MIDI mode, notes held when the pedal is pressed continue until it is raised; later notes are not latched.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="envelopeMode") {const char* help="Peak follows band attacks closely but short Release can produce stronger level movement. RMS averages band energy for a smoother sustained texture. With short Release, RMS tracks rising mid/high bands faster while bass bands stay steadier.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="fusionMode") {const char* help="Vocode: modulator envelopes shape the carrier. Fusion: blend forward and reverse spectral shaping using CARRIER > VOCODE.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="fusionBlend") {const char* help="In Vocode, 0 is the carrier and 1 is the vocoded carrier. In Fusion, 0 is forward shaping and 1 is reverse shaping. MIX controls the complete wet path.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="sourcePitch") {const char* help="Pitch of the internal automatic carrier only; Input / Direct keeps the input pitch and needs no MIDI notes. Noise itself is unpitched, though an enabled sub oscillator follows this note.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="gateDb") item->slider.setTooltip("Subtract a level threshold from each modulator envelope. -90 dB disables it. Does not affect MOD PASS or reverse fusion.");
 if(item->id=="modPass") item->slider.setTooltip("Add the high-passed original input to the wet signal, independently of carrier notes. MIX still controls the complete wet path.");
 if(item->id=="modHighpass") item->slider.setTooltip("High-pass cutoff for MOD PASS only; does not filter the vocoder analysis input.");
 if(item->id=="analysisWidth") item->slider.setTooltip("Analysis filter bandwidth multiplier. Smaller is more selective; larger follows a broader frequency region. Carrier BANDWIDTH stays unchanged.");
 if(item->id=="filterOrder") item->combo.setTooltip("Broad and Detailed retain their original responses. Full Coverage fills gaps at 8–23 bands. Even Coverage widens synthesis bands only in Input / Direct; internal and sidechain carriers retain Detailed selectivity for fast spectral tracking. The band layout shows the active width.");
 if(item->id=="analysisHP" || item->id=="analysisLP") item->slider.setTooltip("Analysis input filter cutoff in Hz. OFF bypasses this filter. The direct carrier is unaffected.");
 if(item->id=="transientMix") {const char* help="Add brief input attacks to the vocoder wet signal; this can sound without MIDI. Use DETAIL for HP and SENS. Strong settings with DIRECT DYN may raise output peaks: watch the meter and adjust OUTPUT or SOFT CLIP.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="wetWidth") item->slider.setTooltip("Stereo width of the complete vocoder wet signal: 0 mono, 1 unchanged, 2 double side level. No effect in mono.");
 if(item->id=="envelopeLink") item->slider.setTooltip("Link left and right modulator band envelopes: 0 independent, 1 both follow their average. No effect in mono.");
 if(item->id=="monitorMode") item->combo.setTooltip("Audition the processed vocoder, conditioned analysis input, or carrier. WET MIX and OUTPUT still apply; monitor signals bypass stability, transient and width processing.");
 if(item->id=="unvoicedMix") item->slider.setTooltip("Add high-frequency input when its broadband energy ratio suggests noise. This is an approximation and can pass non-vocal sounds without MIDI.");
 if(item->id=="unvoicedThreshold") item->slider.setTooltip("Minimum high-frequency to broadband envelope ratio; lower values pass more high-frequency material.");
 if(item->id=="transientCutoff") {const char* help="High-pass cutoff for the input attack layer. Lower frequencies can add more body to pluck attacks; listen for excess or phase changes.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="transientSensitivity") {const char* help="Sensitivity of the attack detector. Higher values can bring out more transients and exaggerate peaks; adjust together with TRANSIENT.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="transientRelease") item->slider.setTooltip("Slow detector window in milliseconds. Longer values let high-frequency attacks remain open longer.");
 if(item->id=="sidechainRole") item->combo.setTooltip("Carrier: sidechain is carrier and main input is modulator. Modulator: swap their roles. Requires an enabled sidechain bus.");
 if(item->id=="soloFrequency") item->slider.setTooltip("OFF hears the selected monitor; otherwise audition the vocoder band near this frequency in Hz. WET MIX and OUTPUT still apply.");
 if(item->id=="carrierRate" || item->id=="carrierCrush" || item->id=="carrierFold") item->slider.setTooltip("Optional digital carrier effect; high values can produce aliasing and change input pitch perception. Zero bypasses it.");
 if(item->id=="carrierNoise") item->slider.setTooltip("Add high-pass noise to the carrier. The amount is smoothed to reduce clicks during changes.");
 if(item->id=="noiseRateComp") {const char* help="Keep the internal noise waveform's spectral level closer across sample rates, referenced to 48 kHz. This does not affect added NOISE or pitched oscillators. It can increase peaks at high sample rates; Noise Veil enables it.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="synthesisShift") item->slider.setTooltip("Shift carrier filter-bank centers in semitones. Bands approaching the upper safe frequency fade out; oscillator pitch is unchanged.");
 if(item->id=="lowAuto") {const char* help="Automatically choose preserved bass polarity for the audible dry/wet mix, including stabilizer gain. SET means LOW KEEP is zero; IDLE means this source does not use LOW KEEP. WAIT means the signal has not provided a stable decision; a change requires about 30 ms of consistent evidence. Silence retains the previous decision. BLEND indicates a shared compromise when stereo channels need opposite polarities. Phase and level can change with material. Off keeps manual polarity.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="lowAware") {const char* help="Classic keeps the existing LOW AUTO sound. Low Focus uses a narrower polarity correction and tracks dry/wet changes faster. It may change low-mid tone; compare on your material. Manual polarity always uses Classic. Carrier band shift or formant shift falls back to Classic until both are zero.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="lowPolarity") {const char* help="Invert only the preserved low input. Try both polarities to reduce cancellation; either setting may sound weaker depending on material. This changes phase and level.";item->combo.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="directSmooth") {const char* help="Reduce low-frequency gain ripple with an additional smoothed input detector. Higher values respond more slowly and can increase attack peaks; watch the output meter and use DYN GUARD if needed. Zero preserves the original response.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="directGuard") {const char* help="Reduce excess DIRECT DYN gain during sudden strong attacks, using a linked peak detector. After silence, standby gain rises as input energy develops. GUARD CUT shows recent action even when wet is muted. GUARD is not a limiter; TRANSIENT can still produce high peaks. Zero disables the guard.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="directDynamics") {const char* help="Reduce level-dependent dynamics in Input / Direct. Stereo-linked input normalization is bounded to 4x boost and 0.25x attenuation; may amplify noise and peaks. Off preserves the old sound.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="lowPreserve") {const char* help="Blend main-input bass into the Direct wet signal, even without MIDI. New instances apply this only in Input / Direct; older projects retain their saved routing. Phase cancellation can reduce low-mid notes. Adjust LOW FREQ or lower LOW KEEP while listening; MIX and STABILIZE still apply.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="lowCutoff") {const char* help="Cutoff of the gentle first-order low-frequency preservation blend. Sweep this setting while listening for phase cancellation in low-mid notes.";item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="stabilize") {const char* help="Matches wet level toward input over time, limited by STAB+ / MAX BOOST. In Direct mode, increasing STABILIZE can reduce changes in loud/soft balance after it settles. STAB MAX means more gain was requested; larger boosts can amplify noise and peaks."; item->slider.setTooltip(help);item->label.setTooltip(help);}
 if(item->id=="stabilizeRange") item->combo.setTooltip("Maximum upward loudness compensation. This is not a limiter; larger settings can amplify noise and peaks.");
 if(item->id=="stabilizeTime") item->combo.setTooltip("Speed of automatic gain adjustment. Faster settings react quickly but can create more audible pumping.");
 if(item->id=="outputClip") item->slider.setTooltip("Blend in output soft clipping after MIX and OUTPUT. Only 100% enforces the sample ceiling after transitions; it is not true-peak limiting.");
 if(item->id=="clipCeiling") item->slider.setTooltip("Sample ceiling for fully wet soft clipping. Does not guarantee intersample or codec peaks.");
 if(item->id=="clipQuality") item->combo.setTooltip("Anti-alias reduces high-frequency clipping aliases using first-order antiderivative processing; it changes high-frequency phase and amplitude slightly.");
 optionalControls.push_back(std::move(item));
}
void WaveEmberEditor::applyFactoryPreset(int preset,const juce::String& name)
{
 if(preset<1 || preset>presetBox.getNumItems()) return;
 syncRestoredState();
 finishSoundEdits();
 // These are parameter-setting actions, not host programs or persistent state.
 ControlEditHistory::Batch batch(processor.editHistory());
 const auto set=[this,&batch](const juce::String& id,float value) {
  if(auto* parameter=processor.parameters().getParameter(id))
   batch.set(*parameter,parameter->convertTo0to1(value));
 };
 const bool digital=preset==2, fusion=preset==4;
 set("bands",6.0f); set("depth",digital ? 0.45f : 0.3f);
 set("rate",digital ? 0.55f : 0.08f); set("motion",digital ? 0.65f : 0.2f);
 set("link",digital ? 0.1f : 0.3f); set("variation",1.0f); set("mix",1.0f);
 set("mode",0.0f); set("loopBeats",2.0f); set("stabilize",0.7f); set("output",0.0f);
 set("carrierPass",0); set("carrierPassLP",0); set("passContour",0); set("passContourDepth",0); set("noiseContour",0); set("noiseCutoff",2500); set("noiseRateComp",0);
 set("analysisGain",0); set("analysisHP",0); set("analysisLP",0); set("analysisDrive",0); set("transientMix",0); set("wetWidth",1);
 set("envelopeLink",0);
 set("monitorMode",0);
 set("transientCutoff",2000); set("transientRelease",80); set("transientSensitivity",6); set("unvoicedMix",0); set("unvoicedCutoff",4000); set("unvoicedThreshold",0.5f);
 set("sidechainRole",0);
 set("soloFrequency",0);
 set("carrierDrive",0);set("carrierFold",0);set("carrierCrush",0);set("carrierRate",0);set("carrierRing",0);set("carrierRingHz",80);
 set("synthesisShift",0);
 set("stabilizeRange",0);set("stabilizeTime",1);
 set("outputClip",0);set("clipCeiling",0);set("clipQuality",0);set("lowPreserve",0);set("lowCutoff",120);set("lowPolarity",0);set("lowAuto",0);set("lowAware",0);set("directDynamics",0);set("directGuard",0);set("directSmooth",0);
 set("sustainPedal",0); set("sostenutoPedal",0); set("softDepth",0); set("wheelToUnison",0); set("pressureDepth",0); set("bendSlew",5);
 set("voiceAttack",5); set("voiceDecay",100); set("voiceSustain",1); set("voiceRelease",15); set("velocitySensitivity",1); set("bendRange",2);
 set("carrierUnison",0); set("carrierDetune",10); set("carrierBlend",0.5f); set("carrierSpread",0.5f); set("carrierSub",0); set("carrierSubOct",0);
 set("carrierOctave",0); set("carrierFine",0); set("carrierGain",0); set("carrierHP",0); set("carrierLP",0); set("carrierPhase",0);
 set("sourceBank",0); set("sourceMode",4.0f); set("sourceWave",0.0f); set("sourcePitch",48.0f);
 set("fusionMode",fusion ? 1.0f : 0.0f); set("fusionBlend",fusion ? 0.5f : 1.0f);
 set("vocBands",digital ? 32.0f : 24.0f); set("vocWidth",digital ? 0.8f : 1.0f);
 set("vocAttack",digital ? 1.0f : 5.0f); set("vocRelease",digital ? 40.0f : 100.0f);
 set("gateDb",-90);
 set("analysisWidth",preset==3 ? 1.5f : 1.0f);
 set("modPass",preset==3 ? 0.35f : 0.0f); set("modHighpass",preset==3 ? 3500.0f : 4000.0f);
 set("vocHold",0); set("vocFreeze",0); set("envelopeMode",digital ? 0.0f : 1.0f);
 set("formant",0); set("carrierNoise",digital ? 0.15f : 0.0f); set("filterOrder",1);
 set("color",digital ? 0.3f : 0.0f); set("evolveStyle",0.0f);
 // New presets start from the same neutral state so earlier settings cannot
 // accidentally leave audition mode, carrier pass, or detail layers enabled.
 if(preset==5) {
  set("sourceMode",4); set("vocBands",32); set("vocAttack",2); set("vocRelease",90); set("depth",0.12f);
  set("unvoicedMix",0.5f); set("unvoicedThreshold",0.4f); set("transientMix",0.15f); set("output",-6);
 } else if(preset==6) {
  set("sourceMode",1); set("sourceWave",0); set("sourcePitch",48); set("vocBands",32); set("vocAttack",2); set("vocRelease",70);
  set("depth",0.1f); set("unvoicedMix",0.45f); set("unvoicedThreshold",0.4f); set("output",-9);
 } else if(preset==7) {
  set("sourceMode",4); set("vocBands",32); set("vocAttack",0.5f); set("vocRelease",35); set("envelopeMode",0);
  set("depth",0.35f); set("rate",0.3f); set("transientMix",0.5f); set("transientCutoff",1500); set("transientRelease",120); set("output",-6);
 } else if(preset==8) {
  set("sourceMode",4); set("vocBands",32); set("vocAttack",20); set("vocRelease",250); set("envelopeMode",1);
  set("depth",0.3f); set("rate",0.05f); set("wetWidth",1.25f); set("envelopeLink",0.8f); set("stabilizeRange",2); set("output",-6);
 } else if(preset==9) {
  set("sourceMode",4);set("envelopeMode",1);set("vocAttack",5);set("vocRelease",80);
  set("depth",0.12f);set("rate",0.06f);set("motion",0.08f);set("stabilize",0);
  set("lowPreserve",0.85f);set("lowCutoff",120);set("output",-3);
 } else if(preset==10 || preset==13 || preset==14) {
  // Let the input's band dynamics shape a fixed internal saw carrier.
  set("sourceMode",preset==14 ? 2.0f : 1.0f);set("sourceBank",0);set("sourceWave",0);set("sourcePitch",48);
  set("vocBands",24);set("vocWidth",1);set("vocAttack",5);set("vocRelease",preset==10 ? 15.0f : 30.0f);set("envelopeMode",0);
  set("depth",0);set("motion",0);set("stabilize",0);
  if(preset==14)set("sustainPedal",1);
 } else if(preset==15) {
  set("sourceMode",1);set("sourceBank",0);set("sourceWave",3);set("vocBands",24);
  set("vocAttack",2);set("vocRelease",30);set("envelopeMode",0);set("filterOrder",3);
  set("depth",.1f);set("rate",.12f);set("motion",.2f);set("link",0);set("stabilize",.7f);set("output",0);set("noiseRateComp",1);
 } else if(preset==16) {
  // A conservative Direct starting point keeps some dry attack and low-mid
  // body. It is ordinary editable parameters, not a separate DSP path.
  set("sourceMode",4);set("mix",.5f);set("bands",6);set("vocBands",24);set("filterOrder",3);set("envelopeMode",0);
  set("depth",.25f);set("rate",.12f);set("motion",.2f);set("link",0);set("vocAttack",5);set("vocRelease",80);
  set("lowPreserve",1);set("lowAuto",1);set("directDynamics",1);set("directGuard",1);
 } else if(preset==11 || preset==12) {
  // Start from Direct defaults and widen the upper map points only.
  set("sourceMode",4);set("bands",12);set("vocBands",24);set("filterOrder",3);set("envelopeMode",0);
  set("depth",0.25f);set("rate",0.12f);set("motion",0.2f);set("link",0);set("vocAttack",5);set("vocRelease",80);
  set("lowPreserve",1);set("lowAuto",1);set("directDynamics",1);set("directGuard",1);
 }
 for(int band=1;band<=Evolution::maxBands;++band) {
  const auto suffix=juce::String(band);
  set("bandWidth"+suffix,1); set("bandShift"+suffix,0); set("bandSaturation"+suffix,0);
  set("bandAttack"+suffix,1); set("bandRelease"+suffix,1); set("bandHold"+suffix,1);
  set("bandBalance"+suffix,0.0f); set("bandGate"+suffix,0.0f); set("bandEq"+suffix,0.0f);
  set("bandDepth"+suffix,1.0f); set("bandMotion"+suffix,1.0f); set("bandRate"+suffix,1.0f);
 }
 if(preset==11 || preset==12)for(int band : {10,11,12})set("bandWidth"+juce::String(band),preset==11 ? 1.5f : 1.2f);
 auto& applied=comparePresets[size_t(compareActive)];
 auto previous=applied;
 const bool originMayChange=previous.name!=name || previous.appliedValues.size()!=compareParameters.size()
  || !std::equal(previous.appliedValues.begin(),previous.appliedValues.end(),compareParameters.begin(),
   [](float value,const auto* parameter) { return value==parameter->getValue(); });
 const auto editor=juce::Component::SafePointer<WaveEmberEditor>(this);
 std::function<void()> restoreOrigin;
 if(originMayChange) {
  restoreOrigin=[editor,previous=std::move(previous)] {
   if(editor) {
    // The first A/B copy inherits the current sound and its undo history.
    editor->comparePresets[size_t(editor->compareActive)]=previous;
    editor->updatePresetLabel();
   }
  };
 }
 batch.commit(std::move(restoreOrigin));
 applied.name=name;
 applied.appliedValues.clear();
 applied.appliedValues.reserve(compareParameters.size());
 for(auto* parameter : compareParameters) applied.appliedValues.push_back(parameter->getValue());
 bandMap.repaint();
 updateUndoButton();
}
void WaveEmberEditor::updateCompareSlot(int slot)
{
 compareActive=slot;
 compareButton.setButtonText(slot==0 ? "A/B: A" : "A/B: B");
 updatePresetLabel();
 bandMap.repaint();
}
void WaveEmberEditor::finishSoundEdits()
{
 bandMap.cancelGesture();
 freezeButton.cancelActivation();
 resetCurveButton.cancelActivation();
 variationButton.cancelActivation();
 mapTools.hidePopup();
 mapTools.setSelectedId(0,juce::dontSendNotification);
 for(auto& slider : globals) slider.finishInteraction();
 for(auto& slider : bandControls) slider.finishInteraction();
 for(auto* choice : {modeAttachment.get(),lengthAttachment.get(),bankAttachment.get()})
  if(choice) choice->discardPendingChoice();
 for(auto& control : optionalControls) {
  if(control->comboAttachment) control->comboAttachment->discardPendingChoice();
  else control->slider.finishInteraction();
 }
}
void WaveEmberEditor::syncRestoredState()
{
 const auto revision=processor.editHistory().stateRevision();
 if(revision==observedStateRevision) return;
 observedStateRevision=revision;
 bandMap.cancelGesture();
 for(auto& slider : globals) slider.syncRestoredState();
 for(auto& slider : bandControls) slider.syncRestoredState();
 for(auto& control : optionalControls)
  if(!control->isChoice) control->slider.syncRestoredState();
 compareInitialized=false;
 comparePresets={};
 updateCompareSlot(0);
 updateUndoButton();
}
void WaveEmberEditor::updatePresetLabel()
{
 const auto& applied=comparePresets[size_t(compareActive)];
 if(applied.name.isEmpty()) {
  if(presetBox.getTextWhenNothingSelected()!="Choose a preset...") presetBox.setTextWhenNothingSelected("Choose a preset...");
  if(presetBox.getDescription()!="No factory preset selected in this comparison slot.")
   presetBox.setDescription("No factory preset selected in this comparison slot.");
  return;
 }
 const bool modified=!std::equal(compareParameters.begin(),compareParameters.end(),applied.appliedValues.begin(),
  [](const auto* parameter,float value) {return juce::approximatelyEqual(parameter->getValue(),value);});
 const auto text="Applied: "+applied.name+(modified ? " *" : "");
 const auto description=applied.name+(modified ? ", modified" : ", factory values");
 if(presetBox.getTextWhenNothingSelected()!=text) presetBox.setTextWhenNothingSelected(text);
 if(presetBox.getDescription()!=description) presetBox.setDescription(description);
}
void WaveEmberEditor::updateUndoButton()
{
 const auto& edits=processor.editHistory();
 const auto status=edits.status();
 undoButton.setEnabled(status==ControlEditHistory::UndoStatus::ready);
 undoButton.setButtonText("UNDO");
 const auto* conflict=edits.conflictingParameter();
 undoButton.setTooltip(conflict ? conflict->getName(64)+" changed externally. "
  + (edits.conflictCrossesComparison() ? "SKIP clears older undo entries to keep the current A/B slot."
                                       : "SKIP discards only that undo record.")
  : juce::String("Undo the last Wave Ember edit."));
 skipUndoButton.setVisible(conflict!=nullptr);
 skipUndoButton.setTooltip(undoButton.getTooltip());
 skipUndoButton.setDescription(undoButton.getTooltip());
 undoConflictNote.setText(conflict ? "Conflict: "+conflict->getName(64) : juce::String(),juce::dontSendNotification);
 undoConflictNote.setVisible(conflict!=nullptr);
 undoConflictNote.setTooltip(undoButton.getTooltip());
}
void WaveEmberEditor::refreshPage(juce::Button& page)
{
 auto focused=juce::Component::SafePointer<juce::Component>(juce::Component::getCurrentlyFocusedComponent());
 resized();
 if(focused && isParentOf(focused.getComponent()) && !focused->isShowing() && page.isShowing())
  page.grabKeyboardFocus();
 repaint();
}
void WaveEmberEditor::attachBand()
{
 const int curveId=curveBox.getSelectedId();
 const bool editGain=(curveId>=4 && curveId<=6) || curveId==11;
 const bool editGate=curveBox.getSelectedId()==5;
 const bool editBalance=curveBox.getSelectedId()==6;
 const char* ids[]={curveId==10 ? "bandWidth" : curveId==11 ? "bandShift" : curveId==12 ? "bandSaturation" : curveId==7 ? "bandAttack" : curveId==8 ? "bandRelease" : curveId==9 ? "bandHold" : editBalance ? "bandBalance" : editGate ? "bandGate" : editGain ? "bandEq" : "bandDepth","bandMotion","bandRate"};
 bandLabels[0].setText(curveId==10 ? "WIDTH x" : curveId==11 ? "SHIFT st" : curveId==12 ? "SAT x" : curveId==7 ? "ATTACK x" : curveId==8 ? "RELEASE x" : curveId==9 ? "HOLD x" : editBalance ? "BALANCE" : editGate ? "GATE dB" : editGain ? "GAIN dB" : "DEPTH x",juce::dontSendNotification);
 auto n=juce::String(juce::jlimit(1,Evolution::maxBands,bandBox.getSelectedId()));
 for(size_t i=0;i<bandControls.size();++i)
 {
  auto& parameter=*processor.parameters().getParameter(juce::String(ids[i])+n);
  bandControls[i].bind(parameter,processor.editHistory(),"Point "+n+" "+bandLabels[i].getText(),editGain && i==0 ? 1 : 2);
 }
}
void WaveEmberEditor::timerCallback()
{
 syncRestoredState();
 updateUndoButton();
 updatePresetLabel();
 const auto sequence=processor.getMeterSequence();
 if(sequence!=lastMeterSequence) {readPeaks(processor,inputPeak,outputPeak,metersAvailable);lastMeterSequence=sequence;}
 else {inputPeak*=0.9565f;outputPeak*=0.9565f;if(inputPeak<1.0e-6f)inputPeak=0;if(outputPeak<1.0e-6f)outputPeak=0;}
 const auto now=juce::Time::getMillisecondCounter();
 const auto inOver=processor.getInputOverSequence(), outOver=processor.getOutputOverSequence();
 if(inOver!=lastInputOverSequence) {lastInputOverSequence=inOver; inputOverUntil=now+1000; inputOverActive=true;}
 if(outOver!=lastOutputOverSequence) {lastOutputOverSequence=outOver; outputOverUntil=now+1000; outputOverActive=true;}
 if(inputOverActive && static_cast<juce::int32>(inputOverUntil-now)<=0) inputOverActive=false;
 if(outputOverActive && static_cast<juce::int32>(outputOverUntil-now)<=0) outputOverActive=false;
 const auto sideSignal=processor.getSidechainSignalSequence();
 if(sideSignal!=lastSidechainSignalSequence) {lastSidechainSignalSequence=sideSignal; sidechainSignalUntil=now+500; sidechainSignalActive=true;}
 if(!processor.isSidechainEnabled() || (sidechainSignalActive && static_cast<juce::int32>(sidechainSignalUntil-now)<=0)) sidechainSignalActive=false;
 const bool lowSet=processor.parameters().getRawParameterValue("lowPreserve")->load()>0.005f;
 const bool lowActive=lowSet && processor.lowKeepAppliesToSource(int(processor.parameters().getRawParameterValue("sourceMode")->load()));
 const bool dynamicsSet=processor.parameters().getRawParameterValue("directDynamics")->load()>0.005f;
 const bool dynamicsActive=dynamicsSet && processor.parameters().getRawParameterValue("sourceMode")->load()>3.5f;
 const bool inverted=processor.parameters().getRawParameterValue("lowPolarity")->load()>0.5f;
 const bool autoLow=processor.parameters().getRawParameterValue("lowAuto")->load()>0.5f;
 const juce::String lowText=lowActive && autoLow ? (dynamicsActive ? "AUT+DYN" : dynamicsSet ? "AUT+SET" : "AUTO ON") : lowActive ? (inverted ? (dynamicsActive ? "INV+DYN" : dynamicsSet ? "INV+SET" : "INV ON") : (dynamicsActive ? "LOW+DYN" : dynamicsSet ? "LOW+SET" : "LOW ON")) : (dynamicsActive ? "DYN ON" : dynamicsSet ? "DYN SET" : "LOW");
 lowStatus.setText(lowText=="LOW" ? juce::String() : lowText,juce::dontSendNotification);
 const bool guardSet=processor.parameters().getRawParameterValue("directGuard")->load()>0.005f;
 const bool smoothSet=processor.parameters().getRawParameterValue("directSmooth")->load()>0.005f;
 const juce::String guardText=guardSet && smoothSet ? (dynamicsActive ? "G+SMTH" : "GS SET") : guardSet ? (dynamicsActive ? "GUARD" : "G SET") : smoothSet ? (dynamicsActive ? "SMTH ON" : "S SET") : "STAB+";
 guardStatus.setText(guardText=="STAB+" ? juce::String() : guardText,juce::dontSendNotification);
 const int mapCount=juce::jlimit(2,Evolution::maxBands,int(processor.parameters().getRawParameterValue("bands")->load()));
 if(mapCount!=displayedMapCount) {
  const int selected=bandBox.getSelectedId();
  for(int i=1;i<=Evolution::maxBands;++i) bandBox.changeItemText(i,"Point "+juce::String(i)+(i>mapCount ? " (off)" : ""));
  bandBox.setSelectedId(0,juce::dontSendNotification);bandBox.setSelectedId(selected,juce::dontSendNotification);
  displayedMapCount=mapCount;
 }
 const int source=int(processor.parameters().getRawParameterValue("sourceMode")->load());
 const bool shortBalance=(source==1 || source==2) && processor.parameters().getRawParameterValue("vocRelease")->load()<40.0f;
 const juce::String releaseLabel=shortBalance ? "REL+BAL (ms)" : "RELEASE (ms)";
 if(labels[3].getText()!=releaseLabel) labels[3].setText(releaseLabel,juce::dontSendNotification);
 const int bank=int(processor.parameters().getRawParameterValue("sourceBank")->load());
 bankBox.setEnabled(source==1 || source==2);
 if(bank!=displayedBank) {
  const char* classic[]={"Saw","Square","Sine","Noise"};
  const char* warm[]={"Triangle","Soft Saw","Soft Square","Organ"};
  const char* digital[]={"Pulse 25%","Fifth Harmonics","Sine","Noise"};
  for(auto& item:optionalControls) if(item->id=="sourceWave") {
   const int selected=item->combo.getSelectedId();
   for(int i=0;i<4;++i) item->combo.changeItemText(i+1,bank==1 ? warm[i] : bank==2 ? digital[i] : classic[i]);
   // Refresh displayed selection without notifying the host or changing its parameter.
   item->combo.setSelectedId(0,juce::dontSendNotification);
   item->combo.setSelectedId(selected,juce::dontSendNotification);
  }
  displayedBank=bank;
 }
 for(auto& item:optionalControls) {
  if(item->id=="stabilize") item->label.setText(processor.isStabilizerBoostLimited() ? "STAB MAX" : "STABILIZE",juce::dontSendNotification);
  if(item->id=="analysisGain" || item->id=="analysisHP" || item->id=="analysisLP" || item->id=="analysisDrive" || item->id=="transientMix" || item->id=="wetWidth" || item->id=="envelopeLink" || item->id=="monitorMode") {
   const bool enabled=source!=0 && (source!=3 || processor.isSidechainEnabled());
   if(item->isChoice) item->combo.setEnabled(enabled); else item->slider.setEnabled(enabled);
  }
  if(item->id=="transientCutoff" || item->id=="transientRelease" || item->id=="transientSensitivity" || item->id=="unvoicedMix" || item->id=="unvoicedCutoff" || item->id=="unvoicedThreshold") item->slider.setEnabled(source!=0 && (source!=3 || processor.isSidechainEnabled()));
  if(item->id=="directGuard") item->label.setText(source==4 && dynamicsSet && guardSet && processor.getGuardReduction()>0.01f ? "GUARD CUT" : "DYN GUARD",juce::dontSendNotification);
  if(item->id=="directDynamics" || item->id=="directGuard" || item->id=="directSmooth") item->slider.setEnabled(source==4);
  if(item->id=="lowAuto") {const int state=autoLow && lowActive ? processor.getLowAutoStatus() : 0;const char* label=!autoLow ? "LOW AUTO" : !lowActive ? (lowSet ? "AUTO: IDLE" : "AUTO: SET") : state==1 ? "AUTO: NORMAL" : state==2 ? "AUTO: INVERT" : state==3 ? "AUTO: MOVING" : state==4 ? "AUTO: BLEND" : "AUTO: WAIT";item->label.setText(label,juce::dontSendNotification);}
  if(item->id=="lowAware") {item->combo.setEnabled(autoLow);const bool shifted=autoLow && lowActive && (std::abs(processor.parameters().getRawParameterValue("synthesisShift")->load())>0.05f || std::abs(processor.parameters().getRawParameterValue("formant")->load())>0.05f) && processor.parameters().getRawParameterValue("lowAware")->load()>0.5f;item->label.setText(shifted ? "MODE: SHIFT" : "AUTO MODE",juce::dontSendNotification);}
  if(item->id=="lowPolarity") item->combo.setEnabled(processor.parameters().getRawParameterValue("lowAuto")->load()<0.5f);
  if(item->id=="sidechainRole") item->combo.setEnabled(source==3 && processor.isSidechainEnabled());
  if(item->id=="soloFrequency") item->slider.setEnabled(source!=0 && (source!=3 || processor.isSidechainEnabled()));
  if(item->id=="carrierDrive" || item->id=="carrierFold" || item->id=="carrierCrush" || item->id=="carrierRate" || item->id=="carrierRing" || item->id=="carrierRingHz") item->slider.setEnabled(source!=0 && (source!=3 || processor.isSidechainEnabled()));
  if(item->id=="synthesisShift") item->slider.setEnabled(source!=0 && (source!=3 || processor.isSidechainEnabled()));
  if(item->id=="carrierOctave" || item->id=="carrierFine" || item->id=="carrierGain" || item->id=="carrierHP" || item->id=="carrierLP" || item->id=="carrierPhase") item->slider.setEnabled(source==1 || source==2);
  if(item->id=="carrierPass" || item->id=="carrierPassLP" || item->id=="passContour" || item->id=="passContourDepth" || item->id=="noiseContour" || item->id=="noiseCutoff") {
   const bool enabled=source!=0 && (source!=3 || processor.isSidechainEnabled());
   if(item->isChoice) item->combo.setEnabled(enabled); else item->slider.setEnabled(enabled);
  }
  if(item->id=="sustainPedal" || item->id=="sostenutoPedal") item->combo.setEnabled(source==2);
  if(item->id=="softDepth" || item->id=="wheelToUnison" || item->id=="pressureDepth" || item->id=="bendSlew") item->slider.setEnabled(source==2);
  if(item->id=="voiceAttack" || item->id=="voiceDecay" || item->id=="voiceSustain" || item->id=="voiceRelease" || item->id=="velocitySensitivity" || item->id=="bendRange") item->slider.setEnabled(source==2);
  if(item->id=="carrierUnison" || item->id=="carrierSubOct") item->combo.setEnabled(source==1 || source==2);
  if(item->id=="carrierDetune" || item->id=="carrierBlend" || item->id=="carrierSpread" || item->id=="carrierSub") item->slider.setEnabled(source==1 || source==2);
  if(item->id=="sourceWave") item->combo.setEnabled(source==1 || source==2);
  if(item->id=="noiseRateComp") {
   const int wave=int(processor.parameters().getRawParameterValue("sourceWave")->load());
   item->combo.setEnabled((source==1 || source==2) && bank!=1 && wave==3);
  }
  if(item->id=="sourcePitch") item->slider.setEnabled(source==1);
  if(item->id=="fusionBlend") item->label.setText(
    processor.parameters().getRawParameterValue("fusionMode")->load()>0.5f ? "FORWARD > REVERSE" : "CARRIER > VOCODE",juce::dontSendNotification);
 }
 const bool eqActive=source==0 || (source==3 && !processor.isSidechainEnabled());
 viewBox.setItemEnabled(3,eqActive);
 // Keep the vocoder layout selectable so its inactive/fallback explanation
 // remains visible when the source changes or the sidechain disappears.
 viewBox.setItemEnabled(4,true);
 if(!eqActive && viewBox.getSelectedId()==3) viewBox.setSelectedId(1,juce::sendNotificationSync);
 inputSpectrum.poll();
 if(filterResponse.isVisible()) filterResponse.poll();
 bandMap.poll();
 repaint();
}
void WaveEmberEditor::paint(juce::Graphics& g)
{
 g.fillAll(juce::Colour(background));
 const float scale=juce::jmin(float(getWidth())/960.0f,float(getHeight())/820.0f);
 g.addTransform(juce::AffineTransform::scale(scale));
 g.setColour(juce::Colour(surface));
 g.fillRect(0,0,960,64);
 g.setColour(juce::Colour(edge));
 g.drawHorizontalLine(63,0.0f,960.0f);
 g.setColour(juce::Colour(textInk)); g.setFont(juce::FontOptions(29.0f,juce::Font::bold));
 g.drawText("Wave Ember",20,8,196,35,juce::Justification::centredLeft);
 g.setColour(juce::Colour(accent)); g.setFont(juce::FontOptions(11.5f,juce::Font::bold));
 g.drawText("VOCODER",21,40,187,15,juce::Justification::centredLeft);
 drawMeter(g,{642,12,300,20},"IN",inputPeak,metersAvailable,inputOverActive);
 drawMeter(g,{642,36,300,20},"OUT",outputPeak,metersAvailable,outputOverActive);
 const auto module=[&g](juce::Rectangle<int> bounds) {
  g.setColour(juce::Colour(surface)); g.fillRoundedRectangle(bounds.toFloat(),6.0f);
  g.setColour(juce::Colour(edge)); g.drawRoundedRectangle(bounds.toFloat().reduced(0.5f),6.0f,1.0f);
 };
 const auto heading=[&g](const char* title,int x,int y,int width,juce::uint32 colour=textInk) {
  g.setColour(juce::Colour(colour)); g.setFont(juce::FontOptions(13.0f,juce::Font::bold));
  g.drawFittedText(title,x,y,width,20,juce::Justification::centredLeft,1);
 };
 module({16,73,212,111});
 module({236,73,708,111});
 heading("Signal path",27,80,187);
 heading("Vocoder",249,80,381);
 heading("Evolution",650,80,177);
 heading("Mix",855,80,77,signal);
 g.setColour(juce::Colour(edge));
 g.drawVerticalLine(639,84.0f,174.0f);
 g.drawVerticalLine(842,84.0f,174.0f);
 module({16,506,928,38});
 module({16,551,928,40});
 module({16,604,928,198});
 g.setColour(juce::Colour(edge));
 g.drawVerticalLine(322,614.0f,792.0f);
 g.drawVerticalLine(636,614.0f,792.0f);
 g.drawHorizontalLine(633,26.0f,931.0f);
 heading("Source & mix",26,610,178);
 heading("Analysis & bands",340,610,120);
 heading("Output",654,610,130);
 if(auto* source=processor.parameters().getRawParameterValue("sourceMode")) {
  const int mode=int(source->load());
  const int monitor=int(processor.parameters().getRawParameterValue("monitorMode")->load());
  const bool solo=processor.parameters().getRawParameterValue("soloFrequency")->load()>0.5f;
  const bool monitorAvailable=mode!=0 && (mode!=3 || processor.isSidechainEnabled());
  const bool bypassed=processor.lastBlockWasBypassed();
  const bool fusion=processor.parameters().getRawParameterValue("fusionMode")->load()>0.5f
                 && processor.parameters().getRawParameterValue("fusionBlend")->load()>0.01f;
  juce::String detail;
  if(bypassed) detail="Host bypass / dry signal";
  else if(monitor>0 || solo) detail=!monitorAvailable ? "Monitor unavailable" : solo ? "Monitor: solo band" : monitor==1 ? "Monitor: analysis input" : "Monitor: carrier";
  else if(mode==3) {
   const bool sideMod=processor.parameters().getRawParameterValue("sidechainRole")->load()>0.5f;
   detail=!processor.isSidechainEnabled() ? "Unavailable | evolution only" : !sidechainSignalActive ? "Silent / unrouted"
          : sideMod ? "Side modulator | main carrier" : "Side carrier | main modulator";
  } else detail=mode==4 ? "Input pitch / no MIDI" : mode==2 ? (fusion ? "MIDI / Fusion" : "Audio + MIDI notes")
                        : mode==1 ? (fusion ? "Internal synth / Fusion" : "Input + internal synth") : "Vocoder inactive";
  g.setFont(juce::FontOptions(12.0f,bypassed ? juce::Font::bold : juce::Font::plain));
  g.setColour(juce::Colour(bypassed ? accent : muted));
  g.drawFittedText(detail,28,133,189,17,juce::Justification::centredLeft,1,0.8f);
 }
 const int variation=int(processor.parameters().getRawParameterValue("variation")->load());
 g.setColour(juce::Colour(muted)); g.setFont(juce::FontOptions(12.0f));
 g.drawText("Variation "+juce::String(variation).paddedLeft('0',3),647,557,109,29,juce::Justification::centredRight);
 g.setColour(juce::Colour(muted)); g.setFont(juce::FontOptions(juce::jmax(12.0f,11.0f/scale)));
 g.drawFittedText("Shift-drag to fine tune   /   Click a value to type   /   Double-click to reset",
                  20,800,924,20,juce::Justification::centredLeft,1);
}
void WaveEmberEditor::resized()
{
 const float scale=juce::jmin(float(getWidth())/960.0f,float(getHeight())/820.0f);
 panel.setTransform(juce::AffineTransform::scale(scale)); panel.setBounds(0,0,960,820);
 for(int i=0;i<7;++i) {
  const int x=238+i*101;
  labels[size_t(i)].setBounds(x,99,100,17); globals[size_t(i)].setBounds(x,115,100,64);
 }
 bankLabel.setBounds(24,153,82,23); bankBox.setBounds(105,153,112,23);
 presetLabel.setBounds(215,6,196,17); presetBox.setBounds(220,24,218,28);
 compareButton.setBounds(446,24,76,28);
 undoButton.setBounds(529,24,58,28);
 skipUndoButton.setBounds(593,24,45,28);
 undoConflictNote.setBounds(448,49,190,14);
 viewBox.setBounds(16,192,218,27);
 freezeButton.setBounds(246,192,142,27);
 curveLabel.setBounds(435,192,51,27); curveBox.setBounds(486,192,149,27);
 mapTools.setBounds(642,192,168,27); resetCurveButton.setBounds(817,192,127,27);
 for(auto* component : {static_cast<juce::Component*>(&bandMap),static_cast<juce::Component*>(&inputSpectrum),static_cast<juce::Component*>(&filterResponse)})
  component->setBounds(16,226,928,276);
 bandLabel.setBounds(18,514,80,26); bandBox.setBounds(98,514,118,26);
 for(int i=0;i<3;++i) {
  const int x=232+i*238;
  bandLabels[size_t(i)].setBounds(x,514,74,26); bandControls[size_t(i)].setBounds(x+74,514,158,26);
 }
 modeLabel.setBounds(18,559,86,26); modeBox.setBounds(104,559,130,26);
 lengthLabel.setBounds(248,559,90,26); lengthBox.setBounds(338,559,120,26);
 variationButton.setBounds(765,557,167,29);
 carrierSetupButton.setBounds(223,609,85,21);
 carrierMixButton.setVisible(carrierSetupButton.getToggleState()); carrierMixButton.setBounds(24,637,86,21);
 carrierShapeButton.setVisible(carrierSetupButton.getToggleState()); carrierShapeButton.setBounds(113,637,43,21);
 carrierMidiButton.setVisible(carrierSetupButton.getToggleState()); carrierMidiButton.setBounds(159,637,55,21);
 carrierEnvelopeButton.setVisible(carrierSetupButton.getToggleState()); carrierEnvelopeButton.setBounds(217,637,31,21);
 carrierTextureButton.setVisible(carrierSetupButton.getToggleState()); carrierTextureButton.setBounds(251,637,57,21);
 analysisSetupButton.setBounds(535,609,85,21);
 analysisDetailButton.setVisible(analysisSetupButton.getToggleState()); analysisDetailButton.setBounds(468,609,63,21);
 outputLowButton.setBounds(798,609,56,21); outputSetupButton.setBounds(858,609,76,21);
 lowStatus.setBounds(798,591,56,14); guardStatus.setBounds(858,591,76,14);
 std::array<int,3> row {};
 for(auto& item:optionalControls) {
  auto& c=*item;
  if(c.id=="sourceMode") {
   c.label.setVisible(false);
   c.combo.setBounds(27,104,190,27);
   continue;
  }
  const bool mixPage=c.id=="carrierPass" || c.id=="carrierPassLP" || c.id=="passContour" || c.id=="passContourDepth" || c.id=="noiseContour" || c.id=="noiseCutoff" || c.id=="noiseRateComp";
  const bool shapePage=c.id=="carrierDrive" || c.id=="carrierFold" || c.id=="carrierCrush" || c.id=="carrierRate" || c.id=="carrierRing" || c.id=="carrierRingHz" || c.id=="synthesisShift";
  const bool detailPage=!c.lowMirror && (c.id=="transientMix" || c.id=="transientCutoff" || c.id=="transientRelease" || c.id=="transientSensitivity" || c.id=="unvoicedMix" || c.id=="unvoicedCutoff" || c.id=="unvoicedThreshold" || c.id=="sidechainRole" || c.id=="soloFrequency");
  const bool analysisPage=!c.lowMirror && (detailPage || c.id=="analysisGain" || c.id=="analysisHP" || c.id=="analysisLP" || c.id=="analysisDrive" || c.id=="transientMix" || c.id=="wetWidth" || c.id=="envelopeLink" || c.id=="monitorMode");
  const bool midiMap=c.id=="sustainPedal" || c.id=="sostenutoPedal" || c.id=="softDepth" || c.id=="wheelToUnison" || c.id=="pressureDepth" || c.id=="bendSlew";
  const bool midiEnvelope=c.id=="voiceAttack" || c.id=="voiceDecay" || c.id=="voiceSustain" || c.id=="voiceRelease" || c.id=="velocitySensitivity" || c.id=="bendRange";
  const bool texture=c.id=="carrierUnison" || c.id=="carrierDetune" || c.id=="carrierBlend" || c.id=="carrierSpread" || c.id=="carrierSub" || c.id=="carrierSubOct";
  const bool advanced=c.id=="carrierOctave" || c.id=="carrierFine" || c.id=="carrierGain" || c.id=="carrierHP" || c.id=="carrierLP" || c.id=="carrierPhase";
  const bool carrier=advanced || texture || midiEnvelope || midiMap || mixPage || shapePage || c.id=="sourceMode" || c.id=="sourceWave" || c.id=="sourcePitch" || c.id=="carrierNoise" ||
                     c.id=="fusionMode" || c.id=="fusionBlend" || c.id=="color";
  const bool envelope=analysisPage || c.id=="modPass" || c.id=="modHighpass" || c.id=="vocHold" || c.id=="envelopeMode" || c.id=="filterOrder" || c.id=="formant" || c.id=="bands";
  const bool stabilizerPage=c.id=="directSmooth" || c.id=="directGuard" || c.id=="stabilizeRange" || c.id=="stabilizeTime" || c.id=="outputClip" || c.id=="clipCeiling" || c.id=="clipQuality";
  const bool lowPage=c.lowMirror || c.id=="lowPreserve" || c.id=="lowCutoff" || c.id=="lowPolarity" || c.id=="lowAuto" || c.id=="lowAware" || c.id=="directDynamics";
  const bool setup=carrierSetupButton.getToggleState(), texturePage=carrierTextureButton.getToggleState(), envPage=carrierEnvelopeButton.getToggleState(), mapPage=carrierMidiButton.getToggleState(), mixSelected=carrierMixButton.getToggleState();
  const bool visible=envelope ? (analysisSetupButton.getToggleState() ? (analysisDetailButton.getToggleState() ? detailPage : analysisPage && (!detailPage || c.id=="transientMix")) : !analysisPage)
     : carrier ? ((!setup && !advanced && !texture && !midiEnvelope && !midiMap && !mixPage && !shapePage) || (setup && (carrierShapeButton.getToggleState() ? shapePage : mixSelected ? mixPage : mapPage ? midiMap : envPage ? midiEnvelope : texturePage ? texture : advanced)))
     : outputLowButton.getToggleState() ? (lowPage || c.id=="stabilize" || c.id=="output") : outputSetupButton.getToggleState() ? (stabilizerPage || c.id=="stabilize" || c.id=="output") : !stabilizerPage && !lowPage;
  c.label.setVisible(visible); if(c.isChoice) c.combo.setVisible(visible); else c.slider.setVisible(visible);
  if(!visible) continue;
  const int column=carrier ? 0 : envelope ? 1 : 2;
  const bool denseAnalysis=analysisPage && analysisSetupButton.getToggleState() && analysisDetailButton.getToggleState();
  const bool denseOutput=column==2 && (outputSetupButton.getToggleState() || outputLowButton.getToggleState());
  const int h=carrier && setup ? 19 : (denseAnalysis || denseOutput ? 18 : 22);
  const int index=row[size_t(column)]++;
  const int x=24+column*314, y=(carrier && setup ? 662 : 637)+index*h;
  c.label.setBounds(x,y,116,h-1);
  auto& control=c.isChoice ? static_cast<juce::Component&>(c.combo) : static_cast<juce::Component&>(c.slider);
  control.setBounds(x+116,y,168,h-1);
  control.setExplicitFocusOrder(110+column*32+index);
 }
}

int WaveEmberEditor::BandMap::bandCount() const
{
 if(auto* count=processor.parameters().getRawParameterValue("bands")) return juce::jlimit(2,Evolution::maxBands,int(count->load()));
 return 2;
}
juce::Rectangle<float> WaveEmberEditor::BandMap::plotBounds() const { return getLocalBounds().toFloat().reduced(48.0f,0.0f).withTrimmedTop(52.0f).withTrimmedBottom(28.0f); }
float WaveEmberEditor::BandMap::xForBand(int band,int count) const
{
 const auto sr=processor.getSampleRate();
 const float upper=float(std::max(45.1,std::min(12000.0, sr > 0.0 ? sr*0.42 : 12000.0)));
 return frequencyX(minFreq*std::pow(upper/minFreq,float(band)/float(count-1)),plotBounds());
}
void WaveEmberEditor::BandMap::setCurve(int c) { endGesture(); curve=juce::jlimit(0,11,c); repaint(); }
void WaveEmberEditor::BandMap::closeParameterGesture()
{
 auto* parameter=active;
 active=nullptr;
 if(parameter) parameter->endChangeGesture();
}
void WaveEmberEditor::BandMap::endGesture()
{
 if(stroke==Stroke::none) return;
 stroke=Stroke::none;
 lastBand=-1;
 closeParameterGesture();
 if(!strokeChanges.empty()) {
  processor.editHistory().record(std::move(strokeChanges),{},strokeRevision);
  strokeChanges.clear();
 }
}
void WaveEmberEditor::BandMap::poll()
{
 envelopeCount=juce::jlimit(0,int(envelopes.size()),processor.readVocoderEnvelopes(envelopes.data()));
 repaint();
}
void WaveEmberEditor::BandMap::paint(juce::Graphics& g)
{
 auto bounds=getLocalBounds().toFloat(); auto plot=plotBounds();
 g.setColour(juce::Colour(screen)); g.fillRoundedRectangle(bounds,6.0f);
 g.setColour(juce::Colour(grid)); g.drawRoundedRectangle(bounds.reduced(0.5f),6.0f,1.0f);
 g.setFont(juce::FontOptions(13.0f,juce::Font::bold));
 g.setColour(juce::Colour(signal));
 g.drawText("Modulator envelopes  /  dBFS",12,5,320,20,juce::Justification::left);
 const char* curveNames[]={"DEPTH","MOTION","RATE","BAND GAIN","GATE OFFSET","BAND BALANCE","ATTACK SCALE","RELEASE SCALE","HOLD SCALE","BAND WIDTH","MOD SHIFT","ENV SATURATION"};
 g.setColour(juce::Colour(accent));
 g.drawText(juce::String("EDIT ")+curveNames[curve]+(curve==5 ? " / L - R" : curve==10 ? " / SEMITONES" : curve==11 ? " / AMOUNT" : curve>=6 ? " MULTIPLIERS / x" : curve>=3 ? " / dB" : " MULTIPLIERS / x"),360,5,getWidth()-372,20,juce::Justification::right);
 g.setColour(juce::Colour(muted)); g.setFont(juce::FontOptions(11.0f));
 const float gate=processor.parameters().getRawParameterValue("gateDb")->load();
 const float synthesisShift=processor.parameters().getRawParameterValue("synthesisShift")->load();
 juce::String legend=curve==4 ? (gate<=-89.9f ? "Gate OFF: raise MOD GATE dB. Bars: nominal band indices; orange: offsets." : "Bars: nominal band indices; orange: offsets; purple dashed: target gate.") :
  "Bars show band levels   /   Drag points to edit   /   Shift-drag to solo";
 if(std::abs(synthesisShift)>0.05f) legend+="  Carrier bands "+juce::String(synthesisShift>0 ? "+" : "")+juce::String(synthesisShift,1)+" st.";
 g.drawText(legend,12,27,getWidth()-24,18,juce::Justification::centredLeft);
 const double sr=processor.getSampleRate();
 const float upper=float(juce::jmin(12000.0,sr>0.0 ? sr*0.42 : 12000.0));
 if(envelopeCount>0 && upper>minFreq) {
  // Centres match the processor's logarithmic vocoder analysis bank.
  const auto centre=[&](int i) { return frequencyX(minFreq*std::pow(upper/minFreq,float(i)/float(juce::jmax(1,envelopeCount-1))),plot); };
  g.setColour(juce::Colour(signal).withAlpha(0.38f));
  for(int i=0;i<envelopeCount;++i) {
   const float level=std::isfinite(envelopes[size_t(i)]) ? juce::jmax(0.0f,envelopes[size_t(i)]) : 0.0f;
   const float db=juce::Decibels::gainToDecibels(level,-72.0f);
   const float height=plot.getHeight()*juce::jlimit(0.0f,1.0f,(db+72.0f)/72.0f);
   const float left=i==0 ? plot.getX() : (centre(i-1)+centre(i))*0.5f;
   const float right=i==envelopeCount-1 ? centre(i) : (centre(i)+centre(i+1))*0.5f;
   g.fillRect(left,plot.getBottom()-height,juce::jmax(0.0f,right-left-1.0f),height);
  }
 } else {
  g.setColour(juce::Colour(muted));
  g.drawText("Waiting for modulator envelopes",plot.toNearestInt().withHeight(20),juce::Justification::centred);
 }
 for(int i=0;i<=4;++i) {
  const float y=plot.getY()+plot.getHeight()*float(i)/4.0f;
  g.setColour(juce::Colour(signal));
  g.drawText(juce::String(-18*i),0,int(y)-8,40,16,juce::Justification::centredRight);
  const float normalized=1.0f-float(i)/4.0f;
  const float multiplier=curve==11 ? normalized : curve==10 ? -12.0f+normalized*24.0f : curve>=6 ? 0.25f+normalized*3.75f : curve==5 ? -1.0f+normalized*2.0f : curve==4 ? -12.0f+normalized*24.0f : curve==3 ? -24.0f+normalized*36.0f : curve==2 ? 0.5f+normalized*3.5f : normalized*2.0f;
  g.setColour(juce::Colour(accent));
  g.drawText(juce::String(multiplier,2),int(plot.getRight())+4,int(y)-8,42,16,juce::Justification::centredLeft);
 }
 g.setColour(juce::Colour(grid));
 for(int i=0;i<=4;++i) { const float y=plot.getY()+plot.getHeight()*float(i)/4.0f; g.drawHorizontalLine(int(y),plot.getX(),plot.getRight()); }
 if((curve>=3 && curve<=5) || curve==10) {
  const float zeroY=plot.getBottom()-plot.getHeight()*(curve==3 ? 24.0f/36.0f : 0.5f);
  g.setColour(juce::Colour(accent).withAlpha(0.45f));
  g.drawHorizontalLine(int(zeroY),plot.getX(),plot.getRight());
  g.setFont(juce::FontOptions(10.0f));
  g.drawText(curve==5 ? "CENTER" : curve==10 ? "0 st" : "0 dB",int(plot.getX())+4,int(zeroY)-15,48,14,juce::Justification::centredLeft);
 }
 const float ticks[]={80.0f,100.0f,200.0f,500.0f,1000.0f,2000.0f,5000.0f,10000.0f,12000.0f};
 const char* tickNames[]={"80Hz","100","200","500","1k","2k","5k","10k","12kHz"};
 for(int i=0;i<9;++i) {
  if(getWidth()<600 && (i==2 || i==5 || i==7)) continue;
  auto x=frequencyX(ticks[i],plot); g.setColour(juce::Colour(0xff34414e)); g.drawVerticalLine(int(x),plot.getY(),plot.getBottom());
  g.setColour(juce::Colour(muted)); if(i!=1 && i!=7) g.drawText(tickNames[i],int(x)-28,int(plot.getBottom())+5,56,18,juce::Justification::centred);
 }
 if(auto* solo=processor.parameters().getRawParameterValue("soloFrequency")) {
  const float selected=solo->load();
  if(selected>0.5f) {
   const float hz=juce::jlimit(minFreq,upper,selected), x=frequencyX(hz,plot);
   g.setColour(juce::Colour(0xff9fe886).withAlpha(0.9f));
   g.drawVerticalLine(int(x),plot.getY(),plot.getBottom());
   g.setFont(juce::FontOptions(10.0f));
   g.drawText("SOLO "+juce::String(int(hz))+" Hz",juce::jlimit(int(plot.getX()),int(plot.getRight())-90,int(x)+4),int(plot.getY())+3,90,15,juce::Justification::centredLeft);
  }
 }
 if(curve==4 && gate>-89.9f) {
  // The purple target uses the left envelope dBFS scale; the editable
  // orange offsets retain their independent right-hand scale.
  juce::Path threshold; const int count=bandCount();
  for(int i=0;i<=128;++i) {
   const float position=float(i)*(count-1)/128.0f;
   const int lower=juce::jmin(count-1,int(position)), upperIndex=juce::jmin(count-1,lower+1);
   const auto* a=processor.parameters().getRawParameterValue("bandGate"+juce::String(lower+1));
   const auto* b=processor.parameters().getRawParameterValue("bandGate"+juce::String(upperIndex+1));
   const float av=a!=nullptr ? a->load() : 0.0f, bv=b!=nullptr ? b->load() : 0.0f;
   const float fraction=position-lower, db=gate+av+(bv-av)*fraction;
   const float x=xForBand(lower,count)+(xForBand(upperIndex,count)-xForBand(lower,count))*fraction;
   const float y=plot.getBottom()-plot.getHeight()*juce::jlimit(0.0f,1.0f,(db+72.0f)/72.0f);
   if(i==0) threshold.startNewSubPath(x,y); else threshold.lineTo(x,y);
  }
  const float dashes[]={5.0f,4.0f}; juce::Path dashed;
  juce::PathStrokeType(1.5f).createDashedStroke(dashed,threshold,dashes,2);
  g.setColour(juce::Colour(0xffc79cff)); g.fillPath(dashed);
 }
 const char* ids[]={"bandDepth","bandMotion","bandRate","bandEq","bandGate","bandBalance","bandAttack","bandRelease","bandHold","bandWidth","bandShift","bandSaturation"}; const int n=bandCount(); juce::Path path;
 for(int i=0;i<n;++i) {
  auto* param=processor.parameters().getParameter(juce::String(ids[curve])+juce::String(i+1)); if(param==nullptr) continue;
  const float x=xForBand(i,n), y=plot.getBottom()-param->getValue()*plot.getHeight();
  if(i==0) path.startNewSubPath(x,y); else path.lineTo(x,y);
 }
 g.setColour(juce::Colour(accent)); g.strokePath(path,juce::PathStrokeType(2.0f));
 for(int i=0;i<n;++i) {
  auto* param=processor.parameters().getParameter(juce::String(ids[curve])+juce::String(i+1)); if(param==nullptr) continue;
  const float x=xForBand(i,n), y=plot.getBottom()-param->getValue()*plot.getHeight();
  const float radius=selectedBand==i+1 ? 6.0f : 4.0f;
  g.setColour(selectedBand==i+1 ? juce::Colours::white : juce::Colour(accent)); g.fillEllipse(x-radius,y-radius,radius*2,radius*2);
 }
}
juce::RangedAudioParameter* WaveEmberEditor::BandMap::bandParameter(int band)
{
 const char* ids[]={"bandDepth","bandMotion","bandRate","bandEq","bandGate","bandBalance","bandAttack","bandRelease","bandHold","bandWidth","bandShift","bandSaturation"};
 return processor.parameters().getParameter(juce::String(ids[curve])+juce::String(band+1));
}
void WaveEmberEditor::BandMap::writeStrokeValue(juce::RangedAudioParameter& parameter,float normalized)
{
 if(stroke==Stroke::none) return;
 if(strokeRevision!=processor.editHistory().stateRevision()) {
  endGesture();
  return;
 }
 const float before=parameter.getValue();
 const auto previous=std::find_if(strokeChanges.begin(),strokeChanges.end(),[&](const auto& change) {
  return change.parameter==&parameter;
 });
 // An external update owns this point until the user starts a new stroke.
 if(previous!=strokeChanges.end() && !juce::approximatelyEqual(before,previous->after)) return;
 if(active!=&parameter) {
  closeParameterGesture();
  active=&parameter;
  active->beginChangeGesture();
 }
 if(strokeRevision!=processor.editHistory().stateRevision()) {
  endGesture();
  return;
 }
 const float target=parameter.convertTo0to1(parameter.convertFrom0to1(juce::jlimit(0.0f,1.0f,normalized)));
 if(juce::approximatelyEqual(before,target)) return;
 if(previous==strokeChanges.end()) strokeChanges.push_back({&parameter,before,target});
 else previous->after=target;
 parameter.setValueNotifyingHost(target);
}
void WaveEmberEditor::BandMap::setBandValue(int band,float normalized)
{
 if(auto* parameter=bandParameter(band)) writeStrokeValue(*parameter,normalized);
}
void WaveEmberEditor::BandMap::apply(const juce::MouseEvent& e,bool initial)
{
 const int n=bandCount(); int index=0; float distance=std::abs(e.position.x-xForBand(0,n));
 for(int i=1;i<n;++i) { const float d=std::abs(e.position.x-xForBand(i,n)); if(d<distance) { distance=d; index=i; } }
 const auto plot=plotBounds(); const float value=juce::jlimit(0.0f,1.0f,(plot.getBottom()-e.position.y)/plot.getHeight());
 if(!initial && lastBand>=0 && lastBand!=index) {
  const int start=lastBand, step=index>start ? 1 : -1;
  for(int i=start+step;i!=index;i+=step) {
   const float fraction=float(i-start)/float(index-start); setBandValue(i,lastY+(value-lastY)*fraction);
  }
 }
 setBandValue(index,value); lastBand=index; lastY=value; selectedBand=index+1;
 if(onSelect) onSelect(selectedBand); repaint();
}
void WaveEmberEditor::BandMap::setSoloFromX(float x)
{
 const auto plot=plotBounds();if(plot.getWidth()<=0)return;
 auto* parameter=processor.parameters().getParameter("soloFrequency");if(parameter==nullptr)return;
 const float fraction=juce::jlimit(0.0f,1.0f,(x-plot.getX())/plot.getWidth());
 const double sr=processor.getSampleRate();const float upper=float(std::max(80.0,std::min(12000.0,sr>0 ? sr*0.42 : 12000.0)));
 const float hz=juce::jlimit(80.0f,upper,80.0f*std::pow(12000.0f/80.0f,fraction));
 writeStrokeValue(*parameter,parameter->convertTo0to1(hz));repaint();
}
void WaveEmberEditor::BandMap::mouseDown(const juce::MouseEvent& e)
{
 endGesture();
 if(!plotBounds().expanded(7.0f).contains(e.position)) return;
 strokeRevision=processor.editHistory().stateRevision();
 stroke=e.mods.isShiftDown() ? Stroke::solo : Stroke::curve;
 if(stroke==Stroke::solo) setSoloFromX(e.position.x);
 else apply(e,true);
}
void WaveEmberEditor::BandMap::mouseDrag(const juce::MouseEvent& e)
{
 if(stroke==Stroke::solo) setSoloFromX(e.position.x);
 else if(stroke==Stroke::curve) apply(e,false);
}
void WaveEmberEditor::BandMap::mouseDoubleClick(const juce::MouseEvent& e)
{
 if(!plotBounds().expanded(7.0f).contains(e.position)) return;
 endGesture();
 ControlEditHistory::Batch edit(processor.editHistory());
 if(e.mods.isShiftDown()) {
  if(auto* parameter=processor.parameters().getParameter("soloFrequency")) edit.set(*parameter,parameter->convertTo0to1(0));
  edit.commit();
  repaint();
  return;
 }
 const int count=bandCount(); int index=0; float distance=std::abs(e.position.x-xForBand(0,count));
 for(int i=1;i<count;++i) { const float d=std::abs(e.position.x-xForBand(i,count)); if(d<distance) {distance=d; index=i;} }
 if(distance>16.0f) return;
 auto* parameter=bandParameter(index);if(parameter==nullptr)return;
 edit.set(*parameter,parameter->getDefaultValue());
 edit.commit();
 selectedBand=index+1; if(onSelect) onSelect(selectedBand); repaint();
}

WaveEmberEditor::InputSpectrum::InputSpectrum(WaveEmberProcessor& p) : processor(p)
{
 const auto& consumers=spectrumConsumers();
 if(std::find(consumers.begin(),consumers.end(),&processor)==consumers.end())
  processor.discardSpectrumHistory();
}
WaveEmberEditor::InputSpectrum::~InputSpectrum()
{
 if(ownsConsumer) {
  auto& consumers=spectrumConsumers();
  consumers.erase(std::remove(consumers.begin(),consumers.end(),&processor),consumers.end());
 }
}
void WaveEmberEditor::InputSpectrum::poll()
{
 if(!isVisible()) {
  if(ownsConsumer) {
   auto& consumers=spectrumConsumers();
   consumers.erase(std::remove(consumers.begin(),consumers.end(),&processor),consumers.end());
   ownsConsumer=false;analyzer.reset();analyzerRight.reset();hasFrame=false;
  }
  // Keep an unclaimed FIFO fresh without competing with a visible editor.
  const auto& consumers=spectrumConsumers();
  if(std::find(consumers.begin(),consumers.end(),&processor)==consumers.end())
   readSpectrum(processor,incoming.data(),incomingRight.data(),fifoCapacity,interfaceAvailable);
  return;
 }
 if(!ownsConsumer) {
  auto& consumers=spectrumConsumers();
  if(std::find(consumers.begin(),consumers.end(),&processor)==consumers.end()) {
   consumers.push_back(&processor); ownsConsumer=true;
  } else { if(isVisible())repaint(); return; }
 }
 const auto sr=processor.getSampleRate();
 if(sr!=spectrumSampleRate) {
  spectrumSampleRate=sr; analyzer.reset(); analyzerRight.reset(); hasFrame=false;
 }
 const int received=juce::jlimit(0,fifoCapacity,readSpectrum(processor,incoming.data(),incomingRight.data(),fifoCapacity,interfaceAvailable));
 if(received>0) {
  for(int i=0;i<received;++i) {analyzer.push(incoming[size_t(i)]);analyzerRight.push(incomingRight[size_t(i)]);}
  lastSamplesTime=juce::Time::getMillisecondCounter();
  if(isVisible() && sr>0.0) {const bool left=analyzer.transform(),right=analyzerRight.transform();hasFrame=left && right;}
 }
 if(!isVisible())hasFrame=false;
 if(hasFrame && juce::Time::getMillisecondCounter()-lastSamplesTime>1000) hasFrame=false;
 if(isVisible())repaint();
}
void WaveEmberEditor::InputSpectrum::paint(juce::Graphics& g)
{
 auto bounds=getLocalBounds().toFloat();
 auto plot=bounds.reduced(32.0f,0.0f).withTrimmedTop(27.0f).withTrimmedBottom(22.0f);
 g.setColour(juce::Colour(screen)); g.fillRoundedRectangle(bounds,6.0f);
 g.setColour(juce::Colour(grid)); g.drawRoundedRectangle(bounds.reduced(0.5f),6.0f,1.0f);
 g.setColour(juce::Colour(signal)); g.setFont(juce::FontOptions(13.0f,juce::Font::bold));
 g.drawText("Live input spectrum  /  L-R max dBFS",12,3,getWidth()-24,20,juce::Justification::left);
 const float frequencies[]={80.0f,200.0f,1000.0f,5000.0f,12000.0f};
 const char* frequencyLabels[]={"80 Hz","200 Hz","1 kHz","5 kHz","12 kHz"};
 for(int i=0;i<5;++i) {
  const float x=frequencyX(frequencies[i],plot);
  g.setColour(juce::Colour(grid)); g.drawVerticalLine(int(x),plot.getY(),plot.getBottom());
  g.setColour(juce::Colour(muted)); g.drawText(frequencyLabels[i],int(x)-28,int(plot.getBottom())+1,56,18,juce::Justification::centred);
 }
 for(int db=-90;db<=0;db+=30) {
  const float y=plot.getY()+plot.getHeight()*float(-db)/90.0f;
  g.setColour(juce::Colour(grid)); g.drawHorizontalLine(int(y),plot.getX(),plot.getRight());
  g.setColour(juce::Colour(muted)); g.drawText(juce::String(db),0,int(y)-8,30,16,juce::Justification::centredRight);
 }
 if(!ownsConsumer || !interfaceAvailable || !hasFrame) {
  g.setColour(juce::Colour(muted));
  g.drawText(!ownsConsumer ? "Spectrum in another editor" : !interfaceAvailable ? "Spectrum feed unavailable" : "Waiting for input samples",
             plot.toNearestInt(),juce::Justification::centred);
  return;
 }
 juce::Path trace; bool started=false;
 for(int bin=1;bin<=size/2;++bin) {
  const float frequency=float(double(bin)*spectrumSampleRate/double(size));
  if(frequency<minFreq || frequency>maxFreq) continue;
  const float x=frequencyX(frequency,plot);
  const float y=plot.getBottom()-plot.getHeight()*juce::jlimit(0.0f,1.0f,(std::max(analyzer.levels()[size_t(bin)],analyzerRight.levels()[size_t(bin)])+90.0f)/90.0f);
  if(!started) { trace.startNewSubPath(x,y); started=true; } else trace.lineTo(x,y);
 }
 g.setColour(juce::Colour(0xff70d5d0)); g.strokePath(trace,juce::PathStrokeType(1.5f));
}

void WaveEmberEditor::FilterResponse::poll()
{
 if(bandLayout){repaint();return;}
 validPoints=0;
 const double sampleRate=processor.getSampleRate();
 available=readFilterResponse(processor,coefficients.data());
 if(available && std::isfinite(sampleRate) && sampleRate>2.0*minFreq) {
  for(int i=0;i<points;++i) {
   const double frequency=double(minFreq)*std::pow(double(maxFreq/minFreq),double(i)/double(points-1));
   if(frequency>sampleRate*0.5) break;
   const double db=filterResponseDb(coefficients.data(),Evolution::maxBands,frequency,sampleRate);
   if(!std::isfinite(db)) { validPoints=0; break; }
   response[size_t(i)]=float(db); ++validPoints;
  }
 }
 repaint();
}
void WaveEmberEditor::FilterResponse::paint(juce::Graphics& g)
{
 auto bounds=getLocalBounds().toFloat();
 auto plot=bounds.reduced(32.0f,0.0f).withTrimmedTop(27.0f).withTrimmedBottom(22.0f);
 if(bandLayout){
  g.setColour(juce::Colour(screen));g.fillRoundedRectangle(bounds,6.0f);
  g.setColour(juce::Colour(grid));g.drawRoundedRectangle(bounds.reduced(0.5f),6.0f,1.0f);
  const auto& params=processor.parameters();
  const int count=juce::jlimit(8,48,int(params.getRawParameterValue("vocBands")->load()));
  const int chosenDetail=juce::jlimit(0,3,int(params.getRawParameterValue("filterOrder")->load()));
  const int source=int(params.getRawParameterValue("sourceMode")->load());
  if(source==0 || (source==3 && !processor.isSidechainEnabled())) {
   g.setColour(juce::Colour(0xff70d5d0));g.setFont(juce::FontOptions(12.0f));
   g.drawText("VOCODER BAND LAYOUT",12,3,getWidth()-24,20,juce::Justification::centredLeft);
   g.setColour(juce::Colour(muted));g.setFont(juce::FontOptions(13.0f));
   g.drawText(source==0 ? "Vocoder off / evolution processing active" : "Sidechain unavailable / evolution processing active",plot.toNearestInt(),juce::Justification::centred);
   return;
  }
  const int detail=chosenDetail==3 && source!=4 ? 1 : chosenDetail;
  const int pointsUsed=juce::jlimit(2,12,int(params.getRawParameterValue("bands")->load()));
  const float width=params.getRawParameterValue("vocWidth")->load()*VoiceFusion::nominalOverlap(count,detail);
  const double sr=processor.getSampleRate();
  const double safeRate=std::isfinite(sr) && sr>=8000.0 ? sr : 48000.0;
  const double upper=std::min(12000.0,safeRate*0.42);
  const double shift=juce::jlimit(-12.0,12.0,double(params.getRawParameterValue("synthesisShift")->load()));
  const double shiftRatio=std::pow(2.0,shift/12.0);
  const double ratio=std::pow(upper/80.0,1.0/double(count-1));
  g.setColour(juce::Colour(0xff70d5d0));g.setFont(juce::FontOptions(12.0f));
  g.drawText("VOCODER BAND LAYOUT / nominal spans, not audio output",12,3,getWidth()-24,20,juce::Justification::centredLeft);
  const float freqs[]={80,200,1000,5000,12000};
  const char* labels[]={"80 Hz","200 Hz","1 kHz","5 kHz","12 kHz"};
  for(int i=0;i<5;++i){
   const float x=frequencyX(freqs[i],plot);
   g.setColour(juce::Colour(0xff365059));g.drawVerticalLine(int(x),plot.getY(),plot.getBottom());
   g.setColour(juce::Colour(muted));g.drawText(labels[i],int(x)-28,int(plot.getBottom())+1,56,18,juce::Justification::centred);
  }
  const float row=plot.getHeight()/float(count);
  for(int i=0;i<count;++i){
   const double coordinate=double(pointsUsed-1)*i/double(count-1);
   const int lo=std::min(pointsUsed-1,int(coordinate)),hi=std::min(pointsUsed-1,lo+1);
   const auto value=[&](int point){return params.getRawParameterValue("bandWidth"+juce::String(point+1))->load();};
   const double pointWidth=double(value(lo))+(coordinate-lo)*double(value(hi)-value(lo));
   const double span=double(width)*std::clamp(pointWidth,0.25,4.0);
   const double shiftedCentre=80.0*std::pow(ratio,i)*shiftRatio;
   const float edge=float(std::clamp((safeRate*0.45-shiftedCentre)/(safeRate*0.03),0.0,1.0));
   if(edge<=0.0f)continue;
   const double centre=std::clamp(shiftedCentre,30.0,safeRate*0.45);
   const float left=juce::jlimit(plot.getX(),plot.getRight(),frequencyX(float(centre/std::pow(ratio,span*0.5)),plot));
   const float right=juce::jlimit(plot.getX(),plot.getRight(),frequencyX(float(centre*std::pow(ratio,span*0.5)),plot));
   const float mid=frequencyX(float(centre),plot),y=plot.getY()+(float(i)+0.5f)*row;
   if(right>left){g.setColour(juce::Colour(i%2==0 ? 0xff48a9ab : 0xffbd825d).withAlpha(0.78f*edge));
    g.fillRoundedRectangle(left,y-juce::jmax(1.0f,row*0.3f),right-left,juce::jmax(2.0f,row*0.6f),2.0f);}
   if(mid>=plot.getX() && mid<=plot.getRight()){g.setColour(juce::Colour(0xfff2e7d4).withAlpha(edge));g.drawVerticalLine(int(mid),y-juce::jmax(1.0f,row*0.22f),y+juce::jmax(1.0f,row*0.22f));}
  }
  g.setColour(juce::Colour(muted));g.setFont(juce::FontOptions(10.0f));
  g.drawText(juce::String(count)+" bands  /  Shift "+juce::String(shift>0 ? "+" : "")+juce::String(shift,1)+" st  /  Width x"+juce::String(width,2)+"  /  Per-band width included",plot.toNearestInt(),juce::Justification::centredTop);
  return;
 }
 g.setColour(juce::Colour(screen)); g.fillRoundedRectangle(bounds,6.0f);
 g.setColour(juce::Colour(grid)); g.drawRoundedRectangle(bounds.reduced(0.5f),6.0f,1.0f);
 g.setColour(juce::Colour(0xffd7b5fa)); g.setFont(juce::FontOptions(12.0f));
 g.drawText("EVOLUTION FILTER MODEL / dB  (coefficient response; not vocoder output)",12,3,getWidth()-24,20,juce::Justification::centredLeft);
 const float frequencies[]={80.0f,200.0f,1000.0f,5000.0f,12000.0f};
 const char* frequencyLabels[]={"80 Hz","200 Hz","1 kHz","5 kHz","12 kHz"};
 for(int i=0;i<5;++i) {
  const float x=frequencyX(frequencies[i],plot);
  g.setColour(juce::Colour(0xff51425c)); g.drawVerticalLine(int(x),plot.getY(),plot.getBottom());
  g.setColour(juce::Colour(muted)); g.drawText(frequencyLabels[i],int(x)-28,int(plot.getBottom())+1,56,18,juce::Justification::centred);
 }
 for(int db=-24;db<=24;db+=24) {
  const float y=plot.getY()+plot.getHeight()*float(24-db)/48.0f;
  g.setColour(juce::Colour(0xff51425c)); g.drawHorizontalLine(int(y),plot.getX(),plot.getRight());
  g.setColour(juce::Colour(muted)); g.drawText(juce::String(db),0,int(y)-8,30,16,juce::Justification::centredRight);
 }
 if(!available || validPoints<2) {
  g.setColour(juce::Colour(muted));
  g.drawText(!available ? "Response feed unavailable" : "Waiting for valid coefficients / sample rate",plot.toNearestInt(),juce::Justification::centred);
  return;
 }
 juce::Path trace;
 for(int i=0;i<validPoints;++i) {
  const float x=plot.getX()+plot.getWidth()*float(i)/float(points-1);
  const float y=plot.getBottom()-plot.getHeight()*juce::jlimit(0.0f,1.0f,(response[size_t(i)]+24.0f)/48.0f);
  if(i==0) trace.startNewSubPath(x,y); else trace.lineTo(x,y);
 }
 g.setColour(juce::Colour(0xffd1a8ff)); g.strokePath(trace,juce::PathStrokeType(1.5f));
}


























