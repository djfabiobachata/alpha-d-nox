// Alpha D-NOX stand-alone app - optional ffmpeg integration (video files).
#pragma once

#include <juce_core/juce_core.h>

namespace dnox::app
{

/** Finds an ffmpeg executable (next to the app, PATH, common install locations). */
juce::File findFfmpeg();

bool isVideoFile (const juce::File& f);

/** Extracts the first audio track of `media` to a 32-bit float WAV (original rate/channels). */
bool extractAudio (const juce::File& ffmpeg, const juce::File& media, const juce::File& wavOut, juce::String& error);

/** Writes `out`: everything from `original` (video copied bit-exactly, other tracks kept)
    with its first audio track replaced by `cleanWav`. */
bool remuxWithAudio (const juce::File& ffmpeg, const juce::File& original, const juce::File& cleanWav,
                     const juce::File& out, juce::String& error);

} // namespace dnox::app
