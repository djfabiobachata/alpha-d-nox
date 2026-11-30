// Alpha D-NOX stand-alone app - optional ffmpeg integration.
#include "FfmpegTools.h"

namespace dnox::app
{
using namespace juce;

namespace
{
bool runProcess (const StringArray& args, String& error, int timeoutMs = 60 * 60 * 1000)
{
    ChildProcess p;
    if (! p.start (args, ChildProcess::wantStdErr | ChildProcess::wantStdOut))
    {
        error = "cannot start " + args[0];
        return false;
    }
    const String output = p.readAllProcessOutput();
    if (! p.waitForProcessToFinish (timeoutMs))
    {
        p.kill();
        error = "ffmpeg timed out";
        return false;
    }
    if (p.getExitCode() != 0)
    {
        error = output.getLastCharacters (600).trim();
        if (error.isEmpty())
            error = "ffmpeg failed (exit code " + String (p.getExitCode()) + ")";
        return false;
    }
    return true;
}
} // namespace

File findFfmpeg()
{
    const String exe =
       #if JUCE_WINDOWS
        "ffmpeg.exe";
       #else
        "ffmpeg";
       #endif

    Array<File> candidates;
    // 1) next to the application (users can simply drop ffmpeg there)
    const auto app = File::getSpecialLocation (File::currentExecutableFile);
    candidates.add (app.getSiblingFile (exe));
    candidates.add (app.getParentDirectory().getSiblingFile ("Resources").getChildFile (exe));

    // 2) PATH (GUI apps on macOS get a minimal PATH, so also check the usual places)
    for (auto dir : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("PATH", {}),
                                             File::getSeparatorChar() == '\\' ? ";" : ":", {}))
        if (dir.isNotEmpty())
            candidates.add (File (dir).getChildFile (exe));

   #if JUCE_MAC
    for (auto p : { "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/opt/local/bin/ffmpeg", "/usr/bin/ffmpeg" })
        candidates.add (File (p));
   #elif JUCE_WINDOWS
    const auto local = File::getSpecialLocation (File::windowsLocalAppData);
    candidates.add (local.getChildFile ("Microsoft\\WinGet\\Links\\ffmpeg.exe"));
    candidates.add (File ("C:\\ffmpeg\\bin\\ffmpeg.exe"));
    candidates.add (File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("ffmpeg\\bin\\ffmpeg.exe"));
    candidates.add (File ("C:\\ProgramData\\chocolatey\\bin\\ffmpeg.exe"));
   #else
    candidates.add (File ("/usr/bin/ffmpeg"));
    candidates.add (File ("/usr/local/bin/ffmpeg"));
   #endif

    for (auto& f : candidates)
        if (f.existsAsFile())
            return f;
    return {};
}

bool isVideoFile (const File& f)
{
    return f.hasFileExtension ("mp4;mov;m4v;mkv;avi;webm;mts;m2ts;mxf;mpg;mpeg;wmv;flv;3gp");
}

bool extractAudio (const File& ffmpeg, const File& media, const File& wavOut, String& error)
{
    wavOut.deleteFile();
    StringArray args { ffmpeg.getFullPathName(), "-nostdin", "-v", "error", "-y", "-i", media.getFullPathName(),
                       "-map", "0:a:0", "-c:a", "pcm_f32le", "-f", "wav", wavOut.getFullPathName() };
    if (! runProcess (args, error))
    {
        if (error.containsIgnoreCase ("matches no streams"))
            error = "this file has no audio track";
        return false;
    }
    return wavOut.existsAsFile();
}

bool remuxWithAudio (const File& ffmpeg, const File& original, const File& cleanWav, const File& out, String& error)
{
    const auto ext = out.getFileExtension().toLowerCase();
    String codec = "aac", bitrate = "320k";
    if (ext == ".webm") codec = "libopus", bitrate = "256k";
    else if (ext == ".mkv") codec = "flac", bitrate = {};
    else if (ext == ".mxf") codec = "pcm_s24le", bitrate = {};

    out.deleteFile();
    StringArray args { ffmpeg.getFullPathName(), "-nostdin", "-v", "error", "-y",
                       "-i", original.getFullPathName(), "-i", cleanWav.getFullPathName(),
                       "-map", "0:v?", "-map", "1:a:0", "-map", "0:a?", "-map", "-0:a:0",
                       "-map", "0:s?", "-map_metadata", "0", "-map_chapters", "0",
                       "-c", "copy", "-c:a:0", codec };
    if (bitrate.isNotEmpty())
        args.addArray ({ "-b:a:0", bitrate });
    args.addArray ({ "-map_metadata:s:a:0", "0:s:a:0", "-disposition:a:0", "default" });
    if (ext == ".mp4" || ext == ".m4v" || ext == ".mov")
        args.addArray ({ "-movflags", "+faststart" });
    args.add (out.getFullPathName());
    return runProcess (args, error) && out.existsAsFile();
}

} // namespace dnox::app
