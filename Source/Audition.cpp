#include "PluginProcessor.h"
#include <cstdint>

using namespace juce;

namespace
{
const Identifier activeComparison { "currentComparison" };
const Identifier comparisonPreset { "comparisonPreset" };
const Identifier slotType { "COMPARE_SLOT" };
const Identifier indexProperty { "index" };
const Identifier parameterType { "PARAM" };
const Identifier idProperty { "id" };
const Identifier valueProperty { "value" };

class ParameterEdit final : public UndoableAction
{
public:
    ParameterEdit (AudioProcessorParameter& p, float a, float b) : param (p), before (a), after (b) {}
    bool perform() override { if (param.getValue() != after) param.setValueNotifyingHost (after); return true; }
    bool undo() override { param.setValueNotifyingHost (before); return true; }

private:
    AudioProcessorParameter& param;
    float before, after;
};

class CompensationEdit final : public UndoableAction
{
public:
    CompensationEdit (std::atomic<float>& learnTarget, std::atomic<float>& adaptiveTarget,
                      std::atomic<bool>& resetTarget, float oldLearned, float oldAdaptive,
                      float newLearned, float newAdaptive)
        : learned (learnTarget), adaptive (adaptiveTarget), reset (resetTarget),
          beforeLearned (oldLearned), beforeAdaptive (oldAdaptive),
          afterLearned (newLearned), afterAdaptive (newAdaptive) {}

    bool perform() override { return apply (afterLearned, afterAdaptive); }
    bool undo() override { return apply (beforeLearned, beforeAdaptive); }

private:
    std::atomic<float>& learned;
    std::atomic<float>& adaptive;
    std::atomic<bool>& reset;
    float beforeLearned, beforeAdaptive, afterLearned, afterAdaptive;

    bool apply (float a, float b)
    {
        learned.store (a);
        adaptive.store (b);
        reset.store (true);
        return true;
    }
};
}

void OTTerProcessor::prepareAudition()
{
    auditionClock.store (0, std::memory_order_relaxed);
    auditionHoldFrames.store ((int) (0.30 * sr), std::memory_order_relaxed);
    atAuditionDry.store (false, std::memory_order_relaxed);
    auditionGain.reset (sr, 0.15);
    auditionGain.setCurrentAndTargetValue (1.0f);
    auditionGainDb.store (0.0f, std::memory_order_relaxed);
    auditionInputPower = auditionOutputPower = 0.0f;
    auditionCoefficient = (float) -std::expm1 (-1.0 / (0.35 * sr));
}

void OTTerProcessor::setAuditionMatch (bool enabled) noexcept
{
    if (auditionMatch.exchange (enabled, std::memory_order_relaxed) != enabled)
        resetAuditionRms.store (true, std::memory_order_relaxed);
}

bool OTTerProcessor::getAuditionMatch() const noexcept
{
    return auditionMatch.load (std::memory_order_relaxed);
}

float OTTerProcessor::getAuditionGainDb() const noexcept
{
    return auditionGainDb.load (std::memory_order_relaxed);
}

void OTTerProcessor::matchAuditionSample (float& left, float& right, float dryL, float dryR, bool measure)
{
    if (measure)
    {
        const float inputPower = 0.5f * (dryL * dryL + dryR * dryR);
        const float outputPower = 0.5f * (left * left + right * right);
        auditionInputPower += auditionCoefficient * (inputPower - auditionInputPower);
        auditionOutputPower += auditionCoefficient * (outputPower - auditionOutputPower);
    }

    const float gain = auditionGain.getNextValue();
    left *= gain;
    right *= gain;
}

void OTTerProcessor::finishAuditionChunk (bool measure)
{
    if (! measure)
        auditionGain.setTargetValue (1.0f);
    else if (auditionInputPower > 1.0e-8f && auditionOutputPower > 1.0e-12f)
    {
        const float targetDb = jlimit (-24.0f, 24.0f,
                                      10.0f * std::log10 (auditionInputPower / auditionOutputPower));
        const float gain = Decibels::decibelsToGain (targetDb);
        if (std::abs (gain - auditionGain.getTargetValue()) > 0.002f * gain)
            auditionGain.setTargetValue (gain);
    }
    auditionGainDb.store (Decibels::gainToDecibels (auditionGain.getCurrentValue()), std::memory_order_relaxed);
}

void OTTerProcessor::recordParameterEdit (AudioProcessorParameter& param, float before, float after)
{
    if (before != after)
        parameterUndo.perform (new ParameterEdit (param, before, after));
}

void OTTerProcessor::recordParameterChanges (const ValueTree& before)
{
    for (const auto& entry : before)
        if (entry.hasType (parameterType))
            if (auto* param = apvts.getParameter (entry.getProperty (idProperty).toString()))
                recordParameterEdit (*param, param->convertTo0to1 ((float) entry.getProperty (valueProperty)),
                                     param->getValue());
}

void OTTerProcessor::parameterGestureChanged (int index, bool starting)
{
    auto* manager = MessageManager::getInstanceWithoutCreating();
    if (manager == nullptr || ! manager->isThisTheMessageThread()) return;
    const ScopedLock lock (settingsLock);
    if (applyingSettings || index < 0 || (size_t) index >= openGestures.size()) return;

    auto* param = getParameters()[index];
    const auto i = (size_t) index;
    if (starting && ! openGestures[i])
    {
        if (gestureCount++ == 0) parameterUndo.beginNewTransaction (param->getName (64));
        openGestures[i] = true;
        gestureValues[i] = param->getValue();
    }
    else if (! starting && openGestures[i])
    {
        recordParameterEdit (*param, gestureValues[i], param->getValue());
        openGestures[i] = false;
        if (--gestureCount == 0) parameterUndo.beginNewTransaction();
    }
}

bool OTTerProcessor::canUndoComparison (bool redo)
{
    const ScopedLock lock (settingsLock);
    return redo ? parameterUndo.canRedo() : parameterUndo.canUndo();
}

void OTTerProcessor::queueAuditionChange (std::function<void()> action)
{
    jassert (MessageManager::getInstance()->isThisTheMessageThread());
    if (auditionChangePending()) return;
    pendingAuditionGeneration = auditionStateGeneration.load (std::memory_order_acquire);
    pendingAuditionChange = std::move (action);
    atAuditionDry.store (false, std::memory_order_relaxed);
    forceAuditionDry.store (true, std::memory_order_release);
}

bool OTTerProcessor::auditionChangePending() const
{
    return pendingAuditionChange != nullptr || auditionHolding;
}

void OTTerProcessor::serviceAudition()
{
    const ScopedLock lock (settingsLock);
    // An idle device may stop calling audio entirely. Three timer intervals
    // without rendered samples allow ordinary editor edits while stopped.
    const auto clock = auditionClock.load (std::memory_order_relaxed);
    quietAuditionTicks = clock == lastAuditionClock ? jmin (3, quietAuditionTicks + 1) : 0;
    lastAuditionClock = clock;
    const bool idle = quietAuditionTicks >= 3;
    if (pendingAuditionChange && (idle || atAuditionDry.load (std::memory_order_acquire)))
    {
        auto action = std::move (pendingAuditionChange);
        pendingAuditionChange = nullptr;
        const bool sameProject = pendingAuditionGeneration == auditionStateGeneration.load (std::memory_order_acquire);
        if (sameProject)
        {
            const ScopedValueSetter<bool> applying (applyingSettings, true);
            action();
            resetAuditionRms.store (true, std::memory_order_relaxed);
        }
        auditionHolding = sameProject && ! idle;
        // Hold dry through the FIR history and fade, and through parameter ramps.
        // Unsigned distance remains defined when the atomic sample clock wraps.
        auditionReleaseClock = auditionClock.load (std::memory_order_relaxed);
    }
    const auto rendered = (uint32_t) auditionClock.load (std::memory_order_relaxed) - (uint32_t) auditionReleaseClock;
    if (auditionHolding && (idle || rendered >= (uint32_t) auditionHoldFrames.load (std::memory_order_relaxed)))
        auditionHolding = false;
    if (! auditionChangePending())
        forceAuditionDry.store (false, std::memory_order_release);
}

int OTTerProcessor::currentComparison() const
{
    const ScopedLock lock (settingsLock);
    return (int) apvts.state.getProperty (activeComparison, 0) == 1 ? 1 : 0;
}

ValueTree OTTerProcessor::captureComparisonSlot (int slot)
{
    ValueTree saved (slotType);
    saved.setProperty (indexProperty, slot, nullptr);
    saved.setProperty ("preset", currentPreset.load(), nullptr);
    saved.setProperty ("learned", learnedAutoGainDb.load(), nullptr);
    saved.setProperty ("adaptive", adaptiveAutoGainDb.load(), nullptr);
    for (const auto& child : apvts.copyState())
        if (child.hasType (parameterType))
            saved.addChild (child.createCopy(), -1, nullptr);
    return saved;
}

void OTTerProcessor::storeComparisonSlot (const ValueTree& slot)
{
    auto old = apvts.state.getChildWithProperty (indexProperty, slot.getProperty (indexProperty));
    if (old.hasType (slotType)) apvts.state.removeChild (old, &parameterUndo);
    apvts.state.addChild (slot, -1, &parameterUndo);
}

void OTTerProcessor::applyComparisonSlot (const ValueTree& slot)
{
    if (! slot.hasType (slotType)) return;
    for (const auto& child : slot)
        if (const auto id = child.getProperty (idProperty).toString(); id.isNotEmpty())
            if (auto* p = apvts.getParameter (id))
            {
                const float value = child.getProperty (valueProperty, p->convertFrom0to1 (p->getDefaultValue()));
                const float before = p->getValue();
                if (std::isfinite (value) && p->convertTo0to1 (value) != before)
                {
                    setParam (id, value);
                    recordParameterEdit (*p, before, p->getValue());
                }
            }
    currentPreset = (int) slot.getProperty ("preset", 0);
    apvts.state.setProperty (comparisonPreset, currentPreset.load(), &parameterUndo);
    const auto loadGain = [&slot] (const Identifier& id)
    {
        const float value = slot.getProperty (id, 0.0f);
        return std::isfinite (value) ? jlimit (-24.0f, 24.0f, value) : 0.0f;
    };
    parameterUndo.perform (new CompensationEdit (learnedAutoGainDb, adaptiveAutoGainDb, resetAutoGain,
                                                 learnedAutoGainDb.load(), adaptiveAutoGainDb.load(),
                                                 loadGain ("learned"), loadGain ("adaptive")));
}

void OTTerProcessor::selectComparison (int slot)
{
    if (slot < 0 || slot > 1 || slot == currentComparison()) return;
    queueAuditionChange ([this, slot]
    {
        if (otterMode) setOtterMode (false);
        auto current = captureComparisonSlot (currentComparison());
        auto other = apvts.state.getChildWithProperty (indexProperty, slot);
        parameterUndo.beginNewTransaction ("Switch A/B");
        storeComparisonSlot (current);
        applyComparisonSlot (other);
        apvts.state.setProperty (activeComparison, slot, &parameterUndo);
        apvts.copyState(); // flush the parameter values within this transaction
        parameterUndo.beginNewTransaction();
    });
}

void OTTerProcessor::copyComparison (int from)
{
    if (from != 0 && from != 1) return;
    queueAuditionChange ([this, from]
    {
        if (otterMode) setOtterMode (false);
        auto source = currentComparison() == from ? captureComparisonSlot (from)
                     : apvts.state.getChildWithProperty (indexProperty, from).createCopy();
        if (! source.hasType (slotType)) return;
        source.setProperty (indexProperty, 1 - from, nullptr);
        parameterUndo.beginNewTransaction ("Copy A/B");
        if (currentComparison() == 1 - from) applyComparisonSlot (source);
        storeComparisonSlot (source);
        apvts.copyState();
        parameterUndo.beginNewTransaction();
    });
}

void OTTerProcessor::requestPreset (int index)
{
    if (index < 0 || index >= getPresetNames().size()) return;
    queueAuditionChange ([this, index]
    {
        if (otterMode) setOtterMode (false);
        const auto before = apvts.copyState();
        parameterUndo.beginNewTransaction ("Load preset");
        const float compensation = learnedAutoGainDb.load(), adaptive = adaptiveAutoGainDb.load();
        applyPreset (index);
        recordParameterChanges (before);
        parameterUndo.perform (new CompensationEdit (learnedAutoGainDb, adaptiveAutoGainDb, resetAutoGain,
                                                     compensation, adaptive, learnedAutoGainDb.load(),
                                                     adaptiveAutoGainDb.load()));
        apvts.state.setProperty (comparisonPreset, currentPreset.load(), &parameterUndo);
        apvts.copyState();
        parameterUndo.beginNewTransaction();
    });
}

void OTTerProcessor::undoComparison (bool redo)
{
    queueAuditionChange ([this, redo]
    {
        apvts.copyState();
        if (redo) parameterUndo.redo();
        else parameterUndo.undo();
        currentPreset = (int) apvts.state.getProperty (comparisonPreset, currentPreset.load());
        resetAutoGain.store (true);
    });
}
