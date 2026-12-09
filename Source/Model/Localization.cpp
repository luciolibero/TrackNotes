#include "Localization.h"

namespace tracknotes
{

Localization& Localization::getInstance()
{
    static Localization instance;
    return instance;
}

Localization::Localization()
{
    loadFromDisk();
}

Language Localization::getLanguage() const noexcept
{
    const juce::ScopedLock sl (lock);
    return currentLanguage;
}

void Localization::setLanguage (Language newLanguage, bool persistToDisk)
{
    bool changed = false;
    {
        const juce::ScopedLock sl (lock);
        if (currentLanguage != newLanguage)
        {
            currentLanguage = newLanguage;
            changed = true;
        }
    }

    if (persistToDisk)
        saveToDisk();

    if (changed)
        listeners.call ([newLanguage] (Listener& l) { l.languageChanged (newLanguage); });
}

void Localization::toggleLanguage()
{
    setLanguage (isEnglish() ? Language::Italian : Language::English, true);
}

void Localization::addListener (Listener* listener)
{
    listeners.add (listener);
}

void Localization::removeListener (Listener* listener)
{
    listeners.remove (listener);
}

juce::File Localization::getAppDataDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("CQLab")
        .getChildFile ("TrackNotes");
}

juce::File Localization::getSettingsFile()
{
    return getAppDataDirectory().getChildFile ("settings.xml");
}

void Localization::loadFromDisk()
{
    const auto file = getSettingsFile();
    if (! file.existsAsFile())
        return;

    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("TrackNotesSettings"))
        return;

    const auto langStr = xml->getStringAttribute ("language", "it");
    const juce::ScopedLock sl (lock);
    currentLanguage = langStr.equalsIgnoreCase ("en") ? Language::English : Language::Italian;
}

void Localization::saveToDisk() const
{
    const auto dir = getAppDataDirectory();
    if (! dir.createDirectory())
        return;

    juce::XmlElement root ("TrackNotesSettings");
    root.setAttribute ("language", getLanguage() == Language::English ? "en" : "it");
    root.writeTo (getSettingsFile());
}

} // namespace tracknotes
