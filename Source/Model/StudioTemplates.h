#pragma once

#include "Localization.h"
#include "NoteDocument.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace tracknotes
{

struct StudioTemplate
{
    juce::String id;
    juce::String name;
    juce::String notes;
    juce::StringArray tags;
    juce::StringArray checklistItems;
    bool isUserTemplate = false;
    juce::File sourceFile;
};

class StudioTemplates final
{
public:
    static constexpr char kTemplateExtension[] = ".tnplate";

    static std::vector<StudioTemplate> getBuiltInTemplates (Language lang = Localization::getInstance().getLanguage());
    static std::vector<StudioTemplate> getUserTemplates();
    static std::vector<StudioTemplate> loadUserTemplatesFromDirectory (const juce::File& directory);
    static std::vector<StudioTemplate> getAllTemplates (Language lang = Localization::getInstance().getLanguage());

    static juce::File getUserTemplatesDirectory();

    static bool saveUserTemplate (const juce::String& templateName,
                                  const NoteDocument& sourceDoc,
                                  juce::File* outSavedFile = nullptr);

    static bool saveUserTemplateToDirectory (const juce::File& directory,
                                             const juce::String& templateName,
                                             const NoteDocument& sourceDoc,
                                             juce::File* outSavedFile = nullptr);

    static bool deleteUserTemplate (const juce::File& templateFile);

    static juce::StringArray getSuggestedQuickTags (Language lang = Localization::getInstance().getLanguage());
};

} // namespace tracknotes
