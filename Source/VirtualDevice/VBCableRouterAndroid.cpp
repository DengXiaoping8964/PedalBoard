#include "VirtualDevice/VBCableRouter.h"

#include "Common/PedalLanguage.h"

//==============================================================================
// Android stub for the VB-CABLE router.
//
// Android has no VB-CABLE (or any user-installable virtual audio cable), so
// this implementation keeps the exact public interface the engine and UI use
// but never opens a device: the virtual path is permanently off, the status
// line says so, and nothing else in the app changes. The Windows build keeps
// using VBCableRouter.cpp; this file is only compiled for Android.
namespace pedal
{

VBCableRouter::VBCableRouter (AudioRingBuffer& sourceRing,
                              const std::atomic<double>& engineSampleRateIn,
                              const std::atomic<int>& engineBlockSizeIn) noexcept
    : source (sourceRing),
      engineSampleRate (engineSampleRateIn),
      engineBlockSize (engineBlockSizeIn)
{
    enabled.store (false, std::memory_order_relaxed);
    open.store (false, std::memory_order_relaxed);
    availability.store (static_cast<int> (Availability::installed),
                        std::memory_order_relaxed);
}

VBCableRouter::~VBCableRouter() = default;

bool VBCableRouter::scanForCable()
{
    return false;
}

juce::String VBCableRouter::start()
{
    return {};
}

void VBCableRouter::stop()
{
}

void VBCableRouter::setEnabled (bool)
{
    // Deliberately ignored: there is no virtual device to stream to.
    enabled.store (false, std::memory_order_relaxed);
}

void VBCableRouter::deviceWillRestart() noexcept
{
}

VBCableRouter::Status VBCableRouter::getStatus() const
{
    Status status;
    status.availability = Availability::installed;
    status.enabled = false;
    status.open = false;
    return status;
}

juce::String VBCableRouter::getStatusLine() const
{
    return tr ("Android: monitor output only (no virtual cable on this platform)");
}

juce::String VBCableRouter::getInstallationGuidance()
{
    return tr ("Virtual cable output is a Windows-only feature (VB-CABLE). "
               "On Android the processed signal goes to the monitor output.");
}

void VBCableRouter::refreshLatencyEstimate() noexcept
{
    extraLatency.store (0.0, std::memory_order_relaxed);
}

void VBCableRouter::audioDeviceAboutToStart (juce::AudioIODevice*)
{
}

void VBCableRouter::audioDeviceStopped()
{
}

void VBCableRouter::audioDeviceIOCallbackWithContext (const float* const*, int,
                                                      float* const* outputChannelData,
                                                      int numOutputChannels,
                                                      int numSamples,
                                                      const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOutputChannels; ++c)
        if (auto* destination = outputChannelData[c])
            juce::FloatVectorOperations::clear (destination, numSamples);
}

} // namespace pedal
