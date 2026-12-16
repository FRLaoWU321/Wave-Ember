#include "ControlEditing.h"
#include <cmath>
#include <regex>

void ControlEditHistory::record(std::vector<Change> changes, std::function<void()> afterUndo,
                               std::optional<unsigned> editRevision, UndoBoundary boundary)
{
 const auto currentGeneration = stateRevision();
 if (editRevision && *editRevision != currentGeneration) return;
 if (currentGeneration != recordedGeneration) {
  entries.clear();
  recordedGeneration = currentGeneration;
 }
 changes.erase(std::remove_if(changes.begin(), changes.end(), [](const Change& change) {
  return juce::approximatelyEqual(change.before, change.after);
 }), changes.end());
 if (changes.empty() && !afterUndo) return;
 if (entries.size() == 100) entries.pop_front();
 entries.push_back({std::move(changes), std::move(afterUndo), boundary});
}

ControlEditHistory::UndoStatus ControlEditHistory::status() const
{
 if (entries.empty() || stateRevision() != recordedGeneration)
  return UndoStatus::empty;
 return conflictingParameter() ? UndoStatus::changedExternally : UndoStatus::ready;
}

const juce::RangedAudioParameter* ControlEditHistory::conflictingParameter() const
{
 if (entries.empty() || stateRevision() != recordedGeneration)
  return nullptr;
 for (const auto& change : entries.back().changes)
  if (!juce::approximatelyEqual(change.parameter->getValue(), change.after))
   return change.parameter;
 return nullptr;
}

bool ControlEditHistory::skipConflictedEdit()
{
 if (!conflictingParameter()) return false;
 // Skipping the switch leaves the destination active. Older entries assume
 // the source slot is active and may have the same values by coincidence.
 if (conflictCrossesComparison()) entries.clear();
 else entries.pop_back();
 return true;
}

bool ControlEditHistory::conflictCrossesComparison() const
{
 return !entries.empty() && entries.back().boundary == UndoBoundary::comparisonSwitch;
}

bool ControlEditHistory::undo()
{
 if (status() != UndoStatus::ready) return false;
 auto entry = std::move(entries.back());
 entries.pop_back();
 for (const auto& change : entry.changes) write(*change.parameter, change.before);
 if (entry.afterUndo) entry.afterUndo();
 return true;
}

void ControlEditHistory::write(juce::RangedAudioParameter& parameter, float value)
{
 if (juce::approximatelyEqual(parameter.getValue(), value)) return;
 parameter.beginChangeGesture();
 parameter.setValueNotifyingHost(value);
 parameter.endChangeGesture();
}

void ControlEditHistory::Batch::set(juce::RangedAudioParameter& parameter, float value)
{
 const auto found = std::find_if(changes.begin(), changes.end(), [&](const Change& change) {
  return change.parameter == &parameter;
 });
 if (found == changes.end()) changes.push_back({&parameter, 0, value});
 else found->after = value;
}

void ControlEditHistory::Batch::commit(std::function<void()> afterUndo, UndoBoundary boundary)
{
 for (auto& change : changes) {
  change.before = change.parameter->getValue();
  ControlEditHistory::write(*change.parameter, change.after);
  change.after = change.parameter->getValue();
 }
 history.record(std::move(changes), std::move(afterUndo), {}, boundary);
}

ParameterChoiceAttachment::ParameterChoiceAttachment(juce::RangedAudioParameter& target, ControlEditHistory& edits,
                                                     juce::ComboBox& control)
 : parameter(target), history(edits), combo(control),
   attachment(target, [this](float value) { combo.setSelectedItemIndex(juce::roundToInt(value), juce::dontSendNotification); }, nullptr)
{
 attachment.sendInitialUpdate();
 combo.addListener(this);
}

ParameterChoiceAttachment::~ParameterChoiceAttachment()
{
 combo.removeListener(this);
}

void ParameterChoiceAttachment::discardPendingChoice()
{
 combo.hidePopup();
 attachment.sendInitialUpdate();
}

void ParameterChoiceAttachment::comboBoxChanged(juce::ComboBox*)
{
 const auto selected = combo.getSelectedItemIndex();
 if (selected < 0) return;
 ControlEditHistory::Batch edit(history);
 edit.set(parameter, parameter.convertTo0to1(static_cast<float>(selected)));
 edit.commit();
}

ParameterSlider::ParameterSlider()
{
 setWantsKeyboardFocus(true);
 setScrollWheelEnabled(false);
 addChildComponent(draft);
 draft.setInputRestrictions(64);
 draft.setSelectAllWhenFocused(true);
 draft.setJustification(juce::Justification::centred);
 draft.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff242932));
 draft.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xffffc18b));
 draft.onTextChange = [this] {
  if (!editing) return;
  draftEdited = draftEdited || draft.getText() != initialText;
  draftError.clear();
  draft.setHelpText({});
  draft.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xffffc18b));
  repaint();
 };
}

ParameterSlider::~ParameterSlider()
{
 finishInteraction();
}

void ParameterSlider::bind(juce::RangedAudioParameter& target, ControlEditHistory& editHistory,
                           const juce::String& label, int decimals)
{
 finishInteraction();
 attachment.reset();
 parameter = &target;
 history = &editHistory;
 observedStateRevision = history->stateRevision();
 setName(label);
 setTitle(label);
 draft.setName(label + " value");
 draft.setTitle(label + " value");
 idleDecimals = decimals;
 const auto name = label + " " + target.getName(100);
 unit = {};
 for (const auto* candidate : {"ms", "Hz", "dB", "st", "cents", "x"})
  if (name.containsWholeWordIgnoreCase(candidate)) { unit = candidate; break; }
 if (name.containsIgnoreCase("degrees")) unit = "deg";
 if (name.containsIgnoreCase("semitones")) unit = "st";
 const auto& id = target.paramID;
 offAtZero = id == "carrierHP" || id == "carrierLP" || id == "carrierPassLP"
          || id == "analysisHP" || id == "analysisLP" || id == "soloFrequency";
 setDescription(unit.isEmpty() ? label : label + " in " + unit);

 const auto range = target.getNormalisableRange();
 juce::NormalisableRange<double> sliderRange(range.start, range.end,
  [range](double, double, double v) { return range.convertFrom0to1(static_cast<float>(v)); },
  [range](double, double, double v) { return range.convertTo0to1(static_cast<float>(v)); },
  [range](double, double, double v) { return range.snapToLegalValue(static_cast<float>(v)); });
 sliderRange.interval = range.interval;
 setNormalisableRange(sliderRange);
 textFromValueFunction = [this](double value) {
  if (offAtZero && value == 0) return juce::String("Off");
  int digits = idleDecimals;
  if (hasKeyboardFocus(true) || pointer == Pointer::thumb || heldKey != 0) {
   const auto interval = parameter->getNormalisableRange().interval;
   if (interval == 0) digits = juce::jmax(digits, 4);
   else if (interval < 1) digits = juce::jmax(digits, int(std::ceil(-std::log10(interval) - 0.00001f)));
  }
  return juce::String(value, digits);
 };
 attachment = std::make_unique<juce::ParameterAttachment>(target, [this](float value) {
  setModelValue(value);
 }, nullptr);
 attachment->sendInitialUpdate();
 updateText();
}

double ParameterSlider::snap(double value) const
{
 return parameter->getNormalisableRange().snapToLegalValue(static_cast<float>(value));
}

void ParameterSlider::setModelValue(float value)
{
 if (openGesture && !ownWrite && !juce::approximatelyEqual(parameter->getValue(), lastWritten))
  changedExternally = true;
 setValue(value, juce::dontSendNotification);
 if (editing) repaint();
}

void ParameterSlider::writeValue(double value, bool continuous)
{
 if (!parameter || !isEnabled() || syncRestoredState()) return;
 const auto normalised = parameter->convertTo0to1(static_cast<float>(snap(value)));
 const auto before = parameter->getValue();
 if (juce::approximatelyEqual(before, normalised)) return;
 if (!continuous) {
  ControlEditHistory::Batch batch(*history);
  batch.set(*parameter, normalised);
  batch.commit();
  return;
 }
 if (!openGesture) {
  openGesture = true;
  changedExternally = false;
  startValue = lastWritten = before;
  parameter->beginChangeGesture();
  if (syncRestoredState()) return;
 }
 if (!juce::approximatelyEqual(before, lastWritten)) changedExternally = true;
 if (changedExternally) return;
 const juce::ScopedValueSetter<bool> writing(ownWrite, true);
 parameter->setValueNotifyingHost(normalised);
 lastWritten = normalised;
}

void ParameterSlider::endGesture(bool cancel)
{
 if (!openGesture) return;
 const auto editRevision = observedStateRevision;
 const auto actual = parameter->getValue();
 const bool externallyChanged = history->stateRevision() != editRevision
                             || changedExternally || !juce::approximatelyEqual(actual, lastWritten);
 openGesture = false;
 if (cancel && !externallyChanged && !juce::approximatelyEqual(actual, startValue))
  parameter->setValueNotifyingHost(startValue);
 parameter->endChangeGesture();
 if (!cancel && !externallyChanged) history->record({{parameter, startValue, actual}}, {}, editRevision);
}

void ParameterSlider::finishInteraction()
{
 if (heldKey != 0 && juce::KeyPress::isKeyCurrentlyDown(heldKey)) interruptedKey = heldKey;
 pointer = Pointer::none;
 heldKey = 0;
 if (interruptedKey != 0) startTimer(30);
 else stopTimer();
 valueNotice.clear();
 endGesture(false);
 closeEditor(false);
}

bool ParameterSlider::syncRestoredState()
{
 if (!history) return false;
 const auto revision = history->stateRevision();
 if (revision == observedStateRevision) return false;
 const bool restoreFocus = editing && draft.hasKeyboardFocus(true);
 finishInteraction();
 observedStateRevision = revision;
 setModelValue(parameter->convertFrom0to1(parameter->getValue()));
 if (restoreFocus && isShowing() && isEnabled()) grabKeyboardFocus();
 updateText();
 repaint();
 return true;
}

void ParameterSlider::valueChanged()
{
 if (editing) return;
 const auto requested = getValue();
 syncRestoredState();
 writeValue(requested, false);
}

juce::String ParameterSlider::getTooltip()
{
 const auto help = juce::Slider::getTooltip();
 const auto gestures = juce::String("Shift-drag to fine tune. Click the value or press F2 to type. Double-click to reset.");
 return help.isEmpty() ? gestures : help + "\n\n" + gestures;
}

double ParameterSlider::trackValue(juce::Point<float> position)
{
 const auto start = getPositionOfValue(getMinimum());
 const auto end = getPositionOfValue(getMaximum());
 const auto axis = isVertical() ? position.y : position.x;
 if (juce::approximatelyEqual(start, end)) return getValue();
 return proportionOfLengthToValue(juce::jlimit(0.0, 1.0, double((axis - start) / (end - start))));
}

bool ParameterSlider::pointerOverTrack(juce::Point<float> position)
{
 auto area = controlArea();
 if (isHorizontal()) area = area.expanded(8,0);
 if (isVertical()) area = area.expanded(0,8);
 return area.getIntersection(getLocalBounds()).toFloat().contains(position)
     && !textArea().toFloat().contains(position);
}

void ParameterSlider::mouseDown(const juce::MouseEvent& event)
{
 if (!parameter || !isEnabled() || !event.mods.isLeftButtonDown()) return;
 syncRestoredState();
 // A click on the text editor is delivered to that child, not to the slider.
 finishInteraction();
 if (isShowing()) grabKeyboardFocus();
 changedExternally = false;
 const auto position = event.position;
 anchor = lastPointerPosition = position;
 anchorValue = valueToProportionOfLength(getValue());
 fineDrag = event.mods.isShiftDown();
 if (textArea().toFloat().contains(position)) pointer = Pointer::readout;
 else if (pointerOverTrack(position)) {
  if (isRotary()) pointer = Pointer::thumb;
  else {
   const auto distance = std::abs((isVertical() ? position.y : position.x) - getPositionOfValue(getValue()));
   pointer = distance <= 8.0f ? Pointer::thumb : Pointer::track;
  }
 }
 updateText();
 repaint();
}

void ParameterSlider::mouseDrag(const juce::MouseEvent& event)
{
 if (syncRestoredState()) return;
 if (pointer == Pointer::track || pointer == Pointer::readout) {
  const auto inside = pointer == Pointer::track ? pointerOverTrack(event.position)
                                               : textArea().toFloat().contains(event.position);
  if (!inside || event.position.getDistanceFrom(anchor) >= 4.0f)
   pointer = Pointer::none;
  else if (pointer == Pointer::track) repaint();
  return;
 }
 if (pointer != Pointer::thumb) return;
 modifierKeysChanged(event.mods);
 lastPointerPosition = event.position;
 const auto delta = event.position - anchor;
 auto movement = (delta.x - delta.y) / 250.0f;
 if (!isRotary()) {
  const auto travel = getPositionOfValue(getMaximum()) - getPositionOfValue(getMinimum());
  if (std::abs(travel) < 1.0f) return;
  movement = (isVertical() ? delta.y : delta.x) / travel;
 }
 writeValue(proportionOfLengthToValue(juce::jlimit(0.0, 1.0, anchorValue + movement * (fineDrag ? 0.1 : 1.0))), true);
}

void ParameterSlider::modifierKeysChanged(const juce::ModifierKeys& mods)
{
 if (pointer != Pointer::thumb || mods.isShiftDown() == fineDrag) return;
 fineDrag = mods.isShiftDown();
 anchor = lastPointerPosition;
 anchorValue = valueToProportionOfLength(getValue());
 repaint();
}

void ParameterSlider::mouseUp(const juce::MouseEvent& event)
{
 if (syncRestoredState()) return;
 const auto previous = pointer;
 const bool reset = previous == Pointer::thumb && !openGesture
                 && event.getNumberOfClicks() == 2 && !event.mouseWasDraggedSinceMouseDown()
                 && pointerOverTrack(event.position);
 pointer = Pointer::none;
 endGesture(false);
 // JUCE delivers the double-click callback after mouseUp. Resolve the second
 // release while we still know whether the interaction began on the thumb.
 if (reset) writeValue(parameter->convertFrom0to1(parameter->getDefaultValue()), false);
 if (previous == Pointer::track && pointerOverTrack(event.position)
     && event.position.getDistanceFrom(anchor) < 4.0f)
  writeValue(trackValue(event.position), false);
 if (previous == Pointer::readout && textArea().toFloat().contains(event.position)
     && event.position.getDistanceFrom(anchor) < 4.0f) startEditing();
 updateText();
 repaint();
}

bool ParameterSlider::keyPressed(const juce::KeyPress& key)
{
 const auto code = key.getKeyCode();
 syncRestoredState();
 if (interruptedKey == code && juce::KeyPress::isKeyCurrentlyDown(code)) return true;
 if (code == juce::KeyPress::escapeKey && (pointer != Pointer::none || heldKey != 0 || editing)) {
  pointer = Pointer::none;
  heldKey = 0;
  if (interruptedKey == 0) stopTimer();
  endGesture(true);
  closeEditor(true);
  repaint();
  return true;
 }
 if (editing || !parameter || !isEnabled() || key.getModifiers().isCtrlDown()
     || key.getModifiers().isAltDown() || key.getModifiers().isCommandDown()) return false;
 if (code == juce::KeyPress::returnKey || code == juce::KeyPress::F2Key) {
  finishInteraction();
  startEditing();
  return true;
 }
 const bool increase = code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey;
 const bool decrease = code == juce::KeyPress::leftKey || code == juce::KeyPress::downKey;
 if (!increase && !decrease && code != juce::KeyPress::homeKey && code != juce::KeyPress::endKey)
  return false;
 if (pointer != Pointer::none || (heldKey != 0 && heldKey != code)) finishInteraction();
 if (!increase && !decrease) {
  writeValue(code == juce::KeyPress::homeKey ? getMinimum() : getMaximum(), false);
  return true;
 }
 const bool continuous = juce::KeyPress::isKeyCurrentlyDown(code);
 if (continuous) {
  heldKey = code;
  startTimer(30);
 }
 const auto interval = parameter->getNormalisableRange().interval;
 const auto direction = increase ? 1.0 : -1.0;
 const auto next = interval > 0 ? getValue() + direction * interval
   : proportionOfLengthToValue(juce::jlimit(0.0, 1.0, valueToProportionOfLength(getValue())
                                              + direction * (key.getModifiers().isShiftDown() ? 0.001 : 0.01)));
 writeValue(next, continuous);
 return true;
}

bool ParameterSlider::keyStateChanged(bool)
{
 timerCallback();
 return false;
}

void ParameterSlider::timerCallback()
{
 syncRestoredState();
 if (interruptedKey != 0 && !juce::KeyPress::isKeyCurrentlyDown(interruptedKey)) interruptedKey = 0;
 if (heldKey != 0 && !juce::KeyPress::isKeyCurrentlyDown(heldKey)) {
  heldKey = 0;
  endGesture(false);
 }
 if (valueNotice.isNotEmpty() && static_cast<int32_t>(juce::Time::getMillisecondCounter() - noticeUntil) >= 0) {
  valueNotice.clear();
  repaint();
 }
 if (heldKey == 0 && interruptedKey == 0 && valueNotice.isEmpty()) stopTimer();
}

void ParameterSlider::startEditing()
{
 if (editing || !isEnabled()) return;
 setModelValue(parameter->convertFrom0to1(parameter->getValue()));
 editing = true;
 draftError.clear();
 draft.setHelpText({});
 initialText = offAtZero && getValue() == 0
             ? juce::String("Off") : juce::String(getValue(), 9).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
 draft.setText(initialText, false);
 draftEdited = false;
 draft.setBounds(textArea());
 draft.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xffffc18b));
 draft.setVisible(true);
 draft.toFront(false);
 if (isShowing()) draft.grabKeyboardFocus();
 draft.selectAll();
 repaint();
}

void ParameterSlider::closeEditor(bool returnFocus)
{
 if (!editing) return;
 editing = false;
 draftError.clear();
 draft.setVisible(false);
 setModelValue(parameter->convertFrom0to1(parameter->getValue()));
 if (returnFocus && isShowing() && isEnabled()) grabKeyboardFocus();
 updateText();
 repaint();
}

void ParameterSlider::submitText()
{
 if (!editing || syncRestoredState()) return;
 auto text = draft.getText().trim();
 if (!draftEdited && text == initialText) {
  closeEditor(true);
  return;
 }
 if (offAtZero && text.equalsIgnoreCase("Off")) text = "0";
 if (unit.isNotEmpty() && text.endsWithIgnoreCase(unit))
  text = text.dropLastCharacters(unit.length()).trimEnd();
 static const std::regex number(R"([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)");
 const auto value = text.getDoubleValue();
 if (!std::regex_match(text.toStdString(), number) || !std::isfinite(value)) {
  draftError = "Use " + juce::String(getMinimum()) + "-" + juce::String(getMaximum());
  if (unit.isNotEmpty()) draftError += " " + unit;
  draft.setHelpText(draftError);
  draft.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xffff746b));
  repaint();
  return;
 }
 const auto legalValue = snap(juce::jlimit(getMinimum(), getMaximum(), value));
 closeEditor(true);
 writeValue(legalValue, false);
 if (value < getMinimum() || value > getMaximum()) {
  valueNotice = "Limited to " + getTextFromValue(legalValue);
  if (unit.isNotEmpty()) valueNotice += " " + unit;
  noticeUntil = juce::Time::getMillisecondCounter() + 1800;
  startTimer(30);
  repaint();
 }
}

void ParameterSlider::NumericDraft::insertTextAtCaret(const juce::String& text)
{
 if (owner.editing && (text.isNotEmpty() || getHighlightedRegion().getLength() > 0)) owner.draftEdited = true;
 juce::TextEditor::insertTextAtCaret(text);
}

bool ParameterSlider::NumericDraft::keyPressed(const juce::KeyPress& key)
{
 if (key.isKeyCode(juce::KeyPress::returnKey)) { owner.submitText(); return true; }
 if (key.isKeyCode(juce::KeyPress::escapeKey)) { owner.closeEditor(true); return true; }
 if (key.isKeyCode(juce::KeyPress::tabKey)) {
  owner.closeEditor(true);
  if (owner.isShowing()) owner.moveKeyboardFocusToSibling(!key.getModifiers().isShiftDown());
  return true;
 }
 return juce::TextEditor::keyPressed(key);
}

void ParameterSlider::NumericDraft::focusLost(FocusChangeType type)
{
 juce::TextEditor::focusLost(type);
 owner.closeEditor(false);
}

void ParameterSlider::resized()
{
 juce::Slider::resized();
 for (auto* child : getChildren())
  if (dynamic_cast<juce::Label*>(child)) child->setInterceptsMouseClicks(false, false);
 draft.setBounds(textArea());
}

void ParameterSlider::focusGained(FocusChangeType)
{
 updateText();
 repaint();
}

void ParameterSlider::focusLost(FocusChangeType)
{
 if (!hasKeyboardFocus(true)) {
  interruptedKey = 0;
  finishInteraction();
 }
 updateText();
 repaint();
}

void ParameterSlider::visibilityChanged()
{
 if (!isVisible()) finishInteraction();
}

void ParameterSlider::enablementChanged()
{
 if (!isEnabled()) finishInteraction();
 juce::Slider::enablementChanged();
}

void ParameterSlider::paintOverChildren(juce::Graphics& graphics)
{
 const juce::Colour accent(0xffffc18b);
 const auto area = controlArea();
 if (hasKeyboardFocus(true) && isEnabled()) {
  graphics.setColour(accent);
  graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 3, 1);
 }
 if (pointer == Pointer::track) {
  graphics.setColour(accent.withAlpha(0.65f));
  const auto marker = getPositionOfValue(trackValue(getMouseXYRelative().toFloat()));
  if (isVertical()) graphics.drawHorizontalLine(juce::roundToInt(marker), float(area.getX()), float(area.getRight()));
  else graphics.drawVerticalLine(juce::roundToInt(marker), float(area.getY()), float(area.getBottom()));
 }
 if (editing || valueNotice.isNotEmpty() || (pointer == Pointer::thumb && (fineDrag || changedExternally))) {
  auto feedback = editing ? draftError.isNotEmpty() ? draftError
                                      : "Live " + getTextFromValue(getValue()) + (unit.isEmpty() || (offAtZero && getValue()==0)
                                                                                   ? juce::String() : " " + unit)
                          : valueNotice.isNotEmpty() ? valueNotice
                          : changedExternally ? juce::String("Host automation") : juce::String("Fine");
  auto labelArea = area.withHeight(juce::jmin(area.getHeight(), 15));
  graphics.setColour(juce::Colour(0xee20242d));
  graphics.fillRect(labelArea);
  graphics.setColour(draftError.isNotEmpty() ? juce::Colour(0xffff746b) : accent);
  graphics.setFont(11.0f);
  graphics.drawFittedText(feedback, labelArea, juce::Justification::centred, 1);
 }
}
