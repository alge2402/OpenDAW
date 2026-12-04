#include <opendaw/ui/UserManual.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/model/Diagnostics.h>

namespace opendaw::ui::manual
{
Result open(const juce::File& executable, const juce::String& locale, Launcher launchFile)
{
    const auto language = locale.replaceCharacter('_', '-').upToFirstOccurrenceOf("-", false, false);
    const auto german = language.equalsIgnoreCase("de");
    const auto root = executable.getSiblingFile("docs/manual");
    const auto english = root.getChildFile("en/README.html");
    const auto requested = german ? root.getChildFile("de/README.html") : english;
    const auto actual = german && !requested.existsAsFile() ? english : requested;
    if (!actual.existsAsFile())
        return {Status::missing, requested, actual};

    const auto input = actual.createInputStream();
    if (!input || input->getTotalLength() == 0 || !launchFile(actual))
        return {Status::launchFailed, requested, actual};

    return {actual == requested ? Status::opened : Status::englishFallback, requested, actual};
}

bool launch(const juce::File& file)
{
#if JUCE_LINUX
    // JUCE's Linux document launcher only reports whether it could fork a shell.
    // Pass the path as one argument and check early errors from the desktop opener.
    juce::ChildProcess opener;
    if (!opener.start(juce::StringArray{"xdg-open", file.getFullPathName()}, 0))
        return false;
    return !opener.waitForProcessToFinish(2500) || opener.getExitCode() == 0;
#else
    return file.startAsProcess({});
#endif
}

namespace
{
void report(const Result& result)
{
    if (result.status == Status::opened)
        return;

    const auto searched = result.requested == result.attempted ? result.requested.getFullPathName()
        : result.requested.getFullPathName() + "\n" + result.attempted.getFullPathName();
    const auto path = result.attempted.getFullPathName();
    const bool fallback = result.status == Status::englishFallback;
    const bool missing = result.status == Status::missing;
    diagnostics::record("help", fallback ? "MANUAL_ENGLISH_FALLBACK" : missing ? "MANUAL_MISSING" : "MANUAL_OPEN_FAILED",
                        searched.toStdString());

    juce::String message;
    if (fallback)
        message = l10n::tr("help.manual_fallback", {{"path", path}});
    else if (missing)
        message = l10n::tr("help.manual_missing", {{"path", searched}});
    else
        message = l10n::tr("help.manual_open_failed", {{"path", path}});

    juce::AlertWindow::showMessageBoxAsync(fallback ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                          l10n::tr("help.manual"), message);
}
}

void show()
{
    const auto executable = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    const auto locale = l10n::Localization::instance().language();
    if (!juce::Thread::launch([executable, locale]
    {
        const auto result = open(executable, locale, launch);
        if (result.status != Status::opened)
            juce::MessageManager::callAsync([result] { report(result); });
    }))
    {
        const auto result = open(executable, locale, [](const juce::File&) { return false; });
        report(result);
    }
}
}
