#include "StudioTemplates.h"

#include <algorithm>

namespace tracknotes
{

namespace
{
    juce::String sanitizeFileName (const juce::String& rawName)
    {
        auto clean = juce::File::createLegalFileName (rawName.trim());
        clean = clean.replaceCharacters ("/\\:*?\"<>|", "---------");
        if (clean.isEmpty())
            clean = "Template";
        return clean;
    }
} // namespace

std::vector<StudioTemplate> StudioTemplates::getBuiltInTemplates (Language lang)
{
    std::vector<StudioTemplate> list;
    list.reserve (6);

    if (lang == Language::English)
    {
        list.push_back ({
            "builtin_drums",
            "Drums / Live Room",
            "Kit / Snare: \n"
            "- Top Mic: (distance & angle)\n"
            "- Bottom Mic: (check polarity!)\n"
            "Kick: In mic + Out mic\n"
            "Overheads: (XY / ORTF / Spaced, height from snare)\n"
            "Room / Comp: ",
            { "Drums", "Live Room" },
            {
                "Check snare top/bottom phase",
                "Verify OH distance from snare center",
                "Check hi-hat bleed & damping (moongel)",
                "Take miking photos before teardown"
            },
            false, {}
        });

        list.push_back ({
            "builtin_guitar",
            "Guitar / Amp & Cab",
            "Guitar & Tuning: \n"
            "Amp Head: (Channel, Pre/Gain, Master, Bass, Mid, Treble, Presence)\n"
            "Cabinet: (4x12 / 2x12, speaker type)\n"
            "Microphones: Close mic + Ribbon/Condenser blend\n"
            "Pedals / Chain: ",
            { "Guitar", "Amp" },
            {
                "Verify guitar tuning & pickup selection",
                "Align phase between close mic & ribbon",
                "Photo of amp faceplate knobs",
                "Photo of mic placement on grille"
            },
            false, {}
        });

        list.push_back ({
            "builtin_bass",
            "Bass / Amp + DI",
            "Bass & Strings: \n"
            "DI Box: (Active/Passive, Pad, Ground Lift)\n"
            "Amp & Cab: (Model, EQ, Mic placement)\n"
            "Preamp / Comp: (e.g. 1073 -> 1176, GR dB)\n"
            "Notes: ",
            { "Bass", "DI", "Outboard" },
            {
                "Check DI vs Amp phase alignment",
                "Verify ground lift / zero hum",
                "Photo of amp & outboard rack settings"
            },
            false, {}
        });

        list.push_back ({
            "builtin_vocals",
            "Vocals / Vocal Chain",
            "Microphone: (Polar pattern, HPF, Pad)\n"
            "Distance / Pop Filter: \n"
            "Preamp: (Gain dB, HPF Hz)\n"
            "Tracking Comp: (Ratio, Attack, Release, GR dB)\n"
            "Headphone Cue / Notes: ",
            { "Vocals", "Lead" },
            {
                "Check pop filter distance & sibilance",
                "Log preamp gain & comp GR",
                "Verify zero headphone bleed"
            },
            false, {}
        });

        list.push_back ({
            "builtin_outboard",
            "Synth / Outboard Rack",
            "Unit / Synth: \n"
            "Patch / Preset / Bank: \n"
            "Routing / Patchbay: \n"
            "Key Parameters (EQ / Comp / Filter): \n"
            "Recall Notes: ",
            { "Outboard", "Synth", "Recall" },
            {
                "Save synth patch / bank number",
                "Photograph all rack knobs & switches",
                "Note input/output trim levels"
            },
            false, {}
        });

        list.push_back ({
            "builtin_mix",
            "Mix Notes / Revision",
            "Client / Mix Notes:\n"
            "- 0:00 \n"
            "- Chorus: \n"
            "- Automation / FX: \n"
            "Reference Track: ",
            { "Mix", "Revision" },
            {
                "Check mono compatibility",
                "Verify automation & fade-outs",
                "Bounce full mix + instrumental + stems"
            },
            false, {}
        });
    }
    else
    {
        list.push_back ({
            "builtin_drums",
            "Batteria / Live Room",
            juce::String::fromUTF8 (
                "Rullante: (modello, accordatura, moongel)\n"
                "- Top: (mic, distanza dal cerchio, inclinazione)\n"
                "- Bottom: (mic, FASE invertita?)\n"
                "Cassa: Mic interno (attacco) + Mic esterno (corpo)\n"
                "Overheads: (XY / ORTF / Spaced, altezza dal rullante)\n"
                "Room / Compressione: "),
            { "Batteria", "Live Room" },
            {
                "Controllo fase rullante Top/Bottom",
                "Verifica distanza Overheads dal centro rullante",
                "Controllo bleed charleston e sordine",
                "Scatta foto microfonazioni prima di smontare"
            },
            false, {}
        });

        list.push_back ({
            "builtin_guitar",
            "Chitarra / Ampli & Cab",
            juce::String::fromUTF8 (
                "Chitarra & Accordatura: \n"
                "Testata: (Canale, Gain, Master, Bass, Mid, Treble, Presence)\n"
                "Cassa: (4x12 / 2x12, coni)\n"
                "Microfoni: Dinamico close + Ribbon/Condensatore (blend %)\n"
                "Pedali / Catena: "),
            { "Chitarra", "Ampli" },
            {
                "Controllo accordatura e selezione pickup",
                "Allineamento fase tra SM57 e Ribbon",
                "Foto potenziometri testata",
                "Foto posizione microfoni sulla griglia"
            },
            false, {}
        });

        list.push_back ({
            "builtin_bass",
            "Basso / Ampli + DI",
            juce::String::fromUTF8 (
                "Basso & Corde: \n"
                "DI Box: (Attiva/Passiva, Pad, Ground Lift)\n"
                "Ampli & Cassa: (Modello, EQ, microfono)\n"
                "Preamp / Comp Outboard: (es. 1073 -> 1176, GR dB)\n"
                "Note: "),
            { "Basso", "DI", "Outboard" },
            {
                "Allineamento fase tra DI e microfono ampli",
                "Verifica Ground Lift / assenza ronzii",
                "Foto settaggi ampli e rack outboard"
            },
            false, {}
        });

        list.push_back ({
            "builtin_vocals",
            "Voce / Vocal Chain",
            juce::String::fromUTF8 (
                "Microfono: (Figura polare, HPF, Pad)\n"
                "Distanza / Pop Filter: \n"
                "Preamp: (Gain dB, HPF Hz)\n"
                "Compressore in ripresa: (Ratio, Attack, Release, GR dB)\n"
                "Ascolto cuffie / Note: "),
            { "Voce", "Lead" },
            {
                "Verifica distanza pop filter e sibilanti",
                "Annota gain preamp e GR compressore",
                "Controlla assenza rientri cuffie"
            },
            false, {}
        });

        list.push_back ({
            "builtin_outboard",
            "Synth / Outboard Rack",
            juce::String::fromUTF8 (
                "Macchina / Synth: \n"
                "Patch / Preset / Banco: \n"
                "Routing / Patchbay: \n"
                "Parametri chiave (EQ / Comp / Filtro): \n"
                "Note di recall: "),
            { "Outboard", "Synth", "Recall" },
            {
                "Salva numero patch / banco sul synth",
                "Fotografa manopole e switch del rack",
                "Annota livelli di ingresso/uscita"
            },
            false, {}
        });

        list.push_back ({
            "builtin_mix",
            "Note di Mix / Revisione",
            juce::String::fromUTF8 (
                "Note cliente / Mix:\n"
                "- 0:00 \n"
                "- Ritornello: \n"
                "- Automazioni / FX: \n"
                "Brano di riferimento: "),
            { "Mix", "Revisione" },
            {
                "Controllo compatibilita' mono",
                "Verifica automazioni e fade finali",
                "Export mix finale + strumentale + stems"
            },
            false, {}
        });
    }

    return list;
}

juce::File StudioTemplates::getUserTemplatesDirectory()
{
    return Localization::getAppDataDirectory().getChildFile ("templates");
}

std::vector<StudioTemplate> StudioTemplates::getUserTemplates()
{
    return loadUserTemplatesFromDirectory (getUserTemplatesDirectory());
}

std::vector<StudioTemplate> StudioTemplates::loadUserTemplatesFromDirectory (const juce::File& directory)
{
    std::vector<StudioTemplate> result;
    if (! directory.isDirectory())
        return result;

    auto files = directory.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kTemplateExtension);
    files.sort();

    for (const auto& f : files)
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("TrackNotesTemplate"))
            continue;

        StudioTemplate tpl;
        tpl.id = "user_" + f.getFileNameWithoutExtension();
        tpl.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension()).trim();
        if (tpl.name.isEmpty())
            tpl.name = f.getFileNameWithoutExtension();

        if (auto* notesEl = xml->getChildByName ("Notes"))
            tpl.notes = notesEl->getAllSubText();

        if (auto* tagsEl = xml->getChildByName ("Tags"))
        {
            for (auto* child : tagsEl->getChildWithTagNameIterator ("Tag"))
            {
                const auto val = child->getStringAttribute ("value").trim();
                if (val.isNotEmpty())
                    tpl.tags.addIfNotAlreadyThere (val, true);
            }
        }

        if (auto* clEl = xml->getChildByName ("Checklist"))
        {
            for (auto* child : clEl->getChildWithTagNameIterator ("Item"))
            {
                const auto text = child->getStringAttribute ("text").trim();
                if (text.isNotEmpty())
                    tpl.checklistItems.add (text);
            }
        }

        tpl.isUserTemplate = true;
        tpl.sourceFile = f;
        result.push_back (std::move (tpl));
    }

    return result;
}

std::vector<StudioTemplate> StudioTemplates::getAllTemplates (Language lang)
{
    auto all = getBuiltInTemplates (lang);
    auto user = getUserTemplates();
    all.insert (all.end(), std::make_move_iterator (user.begin()), std::make_move_iterator (user.end()));
    return all;
}

bool StudioTemplates::saveUserTemplate (const juce::String& templateName,
                                        const NoteDocument& sourceDoc,
                                        juce::File* outSavedFile)
{
    return saveUserTemplateToDirectory (getUserTemplatesDirectory(), templateName, sourceDoc, outSavedFile);
}

bool StudioTemplates::saveUserTemplateToDirectory (const juce::File& directory,
                                                   const juce::String& templateName,
                                                   const NoteDocument& sourceDoc,
                                                   juce::File* outSavedFile)
{
    const auto cleanName = templateName.trim();
    if (cleanName.isEmpty())
        return false;

    if (! directory.createDirectory())
        return false;

    juce::XmlElement root ("TrackNotesTemplate");
    root.setAttribute ("version", 1);
    root.setAttribute ("name", cleanName);

    auto* notesEl = root.createNewChildElement ("Notes");
    notesEl->addTextElement (sourceDoc.notes);

    auto* tagsEl = root.createNewChildElement ("Tags");
    for (const auto& t : sourceDoc.tags)
    {
        if (t.trim().isNotEmpty())
            tagsEl->createNewChildElement ("Tag")->setAttribute ("value", t.trim());
    }

    auto* clEl = root.createNewChildElement ("Checklist");
    for (const auto& item : sourceDoc.checklist)
    {
        if (item.text.trim().isNotEmpty())
            clEl->createNewChildElement ("Item")->setAttribute ("text", item.text.trim());
    }

    const auto targetFile = directory.getChildFile (sanitizeFileName (cleanName) + kTemplateExtension);
    if (! root.writeTo (targetFile))
        return false;

    if (outSavedFile != nullptr)
        *outSavedFile = targetFile;

    return true;
}

bool StudioTemplates::deleteUserTemplate (const juce::File& templateFile)
{
    if (! templateFile.existsAsFile())
        return false;
    return templateFile.deleteFile();
}

juce::StringArray StudioTemplates::getSuggestedQuickTags (Language lang)
{
    if (lang == Language::English)
        return { "Drums", "Guitar", "Bass", "Vocals", "Synth", "Outboard", "Overdub", "DI", "Mix", "Recall" };

    return { "Batteria", "Chitarra", "Basso", "Voce", "Synth", "Outboard", "Overdub", "DI", "Mix", "Recall" };
}

} // namespace tracknotes
