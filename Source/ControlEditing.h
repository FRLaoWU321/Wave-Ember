#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <deque>
#include <optional>

// Message-thread history for explicit editor operations. Host automation and
// incoming state changes never create entries.
class ControlEditHistory
{
public:
 struct Change
 {
  juce::RangedAudioParameter* parameter;
  float before, after;
 };
 enum class UndoStatus { empty, ready, changedExternally };
 enum class UndoBoundary { edit, comparisonSwitch };

 void record(std::vector<Change>, std::function<void()> afterUndo = {}, std::optional<unsigned> editRevision = {},
             UndoBoundary = UndoBoundary::edit);
 UndoStatus status() const;
 const juce::RangedAudioParameter* conflictingParameter() const;
 bool conflictCrossesComparison() const;
 bool undo();
 bool skipConflictedEdit();
 unsigned stateRevision() const noexcept { return generation.load(std::memory_order_acquire); }
 void invalidate() noexcept { generation.fetch_add(1, std::memory_order_release); }
 static void write(juce::RangedAudioParameter&, float normalisedValue);

 class Batch
 {
 public:
  explicit Batch(ControlEditHistory& owner) : history(owner) {}
  void set(juce::RangedAudioParameter&, float normalisedValue);
  void commit(std::function<void()> afterUndo = {}, UndoBoundary = UndoBoundary::edit);
 private:
  ControlEditHistory& history;
  std::vector<Change> changes;
 };

private:
 struct Entry
 {
  std::vector<Change> changes;
  std::function<void()> afterUndo;
  UndoBoundary boundary;
 };
 std::deque<Entry> entries;
 std::atomic<unsigned> generation{0};
 unsigned recordedGeneration = 0;
};

class ParameterChoiceAttachment final : private juce::ComboBox::Listener
{
public:
 ParameterChoiceAttachment(juce::RangedAudioParameter&, ControlEditHistory&, juce::ComboBox&);
 void discardPendingChoice();
 ~ParameterChoiceAttachment() override;
private:
 void comboBoxChanged(juce::ComboBox*) override;
 juce::RangedAudioParameter& parameter;
 ControlEditHistory& history;
 juce::ComboBox& combo;
 juce::ParameterAttachment attachment;
};

class ParameterSlider final : public juce::Slider, private juce::Timer
{
public:
 ParameterSlider();
 ~ParameterSlider() override;
 void bind(juce::RangedAudioParameter&, ControlEditHistory&, const juce::String& label, int decimals);
 void finishInteraction();
 bool syncRestoredState();
 void mouseDown(const juce::MouseEvent&) override;
 void mouseDrag(const juce::MouseEvent&) override;
 void mouseUp(const juce::MouseEvent&) override;
 void modifierKeysChanged(const juce::ModifierKeys&) override;
 bool keyPressed(const juce::KeyPress&) override;
 bool keyStateChanged(bool) override;
 void resized() override;
 void paintOverChildren(juce::Graphics&) override;
 void focusGained(FocusChangeType) override;
 void focusLost(FocusChangeType) override;
 void visibilityChanged() override;
 void enablementChanged() override;
 void valueChanged() override;
 juce::String getTooltip() override;

private:
 class NumericDraft final : public juce::TextEditor
 {
 public:
  explicit NumericDraft(ParameterSlider& slider) : owner(slider) {}
  bool keyPressed(const juce::KeyPress&) override;
  void focusLost(FocusChangeType) override;
  void insertTextAtCaret(const juce::String&) override;
 private:
  ParameterSlider& owner;
 };
 enum class Pointer { none, thumb, track, readout };
 juce::RangedAudioParameter* parameter = nullptr;
 ControlEditHistory* history = nullptr;
 std::unique_ptr<juce::ParameterAttachment> attachment;
 NumericDraft draft{*this};
 juce::String initialText, unit, draftError, valueNotice;
 juce::Point<float> anchor, lastPointerPosition;
 double anchorValue = 0;
 int idleDecimals = 0, heldKey = 0, interruptedKey = 0;
 unsigned observedStateRevision = 0;
 float startValue = 0, lastWritten = 0;
 bool openGesture = false, ownWrite = false, changedExternally = false;
 bool fineDrag = false, editing = false, draftEdited = false, offAtZero = false;
 juce::uint32 noticeUntil = 0;
 Pointer pointer = Pointer::none;
 juce::Rectangle<int> controlArea() { return getLookAndFeel().getSliderLayout(*this).sliderBounds; }
 juce::Rectangle<int> textArea() { return getLookAndFeel().getSliderLayout(*this).textBoxBounds; }
 bool pointerOverTrack(juce::Point<float>);
 double snap(double) const;
 double trackValue(juce::Point<float>);
 void setModelValue(float);
 void writeValue(double, bool continuous);
 void endGesture(bool cancel);
 void startEditing();
 void closeEditor(bool returnFocus);
 void submitText();
 void timerCallback() override;
};

template<class ButtonType>
class ControlButton : public ButtonType
{
public:
 using ButtonType::ButtonType;
 std::function<bool(int)> moveFocus;

 bool keyPressed(const juce::KeyPress& key) override
 {
  const auto code = key.getKeyCode();
  if (code == juce::KeyPress::escapeKey && (armedKey != 0 || mouseArmed)) {
   cancelActivation();
   return true;
  }
  if (!this->isEnabled() || key.getModifiers().isAnyModifierKeyDown()) return false;
  if (moveFocus && moveFocus(code)) return true;
  if (code != juce::KeyPress::returnKey && code != juce::KeyPress::spaceKey) return false;
  if (armedKey == 0 && !mouseArmed) {
   armedKey = code;
   this->setState(juce::Button::buttonDown);
  }
  return true;
 }

 bool keyStateChanged(bool keyWentDown) override
 {
  if (armedKey == 0 || keyWentDown || juce::KeyPress::isKeyCurrentlyDown(armedKey)) return false;
  armedKey = 0;
  this->setState(juce::Button::buttonNormal);
  if (this->isEnabled()) this->internalClickCallback(juce::ModifierKeys::getCurrentModifiers());
  return true;
 }

 void mouseDown(const juce::MouseEvent& e) override
 {
  if (!e.mods.isLeftButtonDown() || !this->isEnabled()) return;
  mouseArmed = true;
  ButtonType::mouseDown(e);
 }
 void mouseDrag(const juce::MouseEvent& e) override
 {
  if (mouseArmed) ButtonType::mouseDrag(e);
 }
 void mouseUp(const juce::MouseEvent& e) override
 {
  if (!mouseArmed) return;
  mouseArmed = false;
  if (!this->reallyContains(e.getPosition(), true) || !this->isEnabled())
   this->setState(juce::Button::buttonNormal);
  ButtonType::mouseUp(e);
 }
 void focusGained(juce::Component::FocusChangeType type) override { ButtonType::focusGained(type); this->repaint(); }
 void focusLost(juce::Component::FocusChangeType type) override { cancelActivation(); ButtonType::focusLost(type); }
 void visibilityChanged() override { if (!this->isVisible()) cancelActivation(); ButtonType::visibilityChanged(); }
 void enablementChanged() override { if (!this->isEnabled()) cancelActivation(); ButtonType::enablementChanged(); }
 void paintOverChildren(juce::Graphics& graphics) override
 {
  if (this->hasKeyboardFocus(false) && this->isEnabled()) {
   graphics.setColour(juce::Colour(0xffffc18b));
   graphics.drawRoundedRectangle(this->getLocalBounds().toFloat().reduced(1.0f), 3.0f, 1.0f);
  }
 }
 void cancelActivation()
 {
  armedKey = 0;
  mouseArmed = false;
  this->setState(juce::Button::buttonNormal);
 }
private:
 int armedKey = 0;
 bool mouseArmed = false;
};

class CommandMenu final : public juce::ComboBox
{
public:
 bool keyPressed(const juce::KeyPress& key) override
 {
  const auto code = key.getKeyCode();
  if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey
      || code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) return true;
  if (code == juce::KeyPress::spaceKey || code == juce::KeyPress::returnKey) {
   if (!isPopupActive()) showPopup();
   return true;
  }
  return juce::ComboBox::keyPressed(key);
 }
};
