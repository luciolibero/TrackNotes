#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

namespace tracknotes
{

enum class Language : int
{
    Italian = 0,
    English = 1
};

class Localization final
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void languageChanged (Language newLanguage) = 0;
    };

    static Localization& getInstance();

    Language getLanguage() const noexcept;
    bool isEnglish() const noexcept { return getLanguage() == Language::English; }

    void setLanguage (Language newLanguage, bool persistToDisk = true);
    void toggleLanguage();

    void addListener (Listener* listener);
    void removeListener (Listener* listener);

    static juce::File getAppDataDirectory();
    static juce::File getSettingsFile();

private:
    Localization();

    void loadFromDisk();
    void saveToDisk() const;

    mutable juce::CriticalSection lock;
    Language currentLanguage = Language::Italian;
    juce::ListenerList<Listener> listeners;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Localization)
};

inline juce::String tr (const char* italianUtf8, const char* englishUtf8)
{
    return Localization::getInstance().isEnglish()
               ? juce::String::fromUTF8 (englishUtf8)
               : juce::String::fromUTF8 (italianUtf8);
}

inline juce::String trLang (Language lang, const char* italianUtf8, const char* englishUtf8)
{
    return lang == Language::English
               ? juce::String::fromUTF8 (englishUtf8)
               : juce::String::fromUTF8 (italianUtf8);
}

} // namespace tracknotes
