#include "PresetManager.h"
#include "FactoryPresets.h"
#include "../Utilities/UserFolder.h"

namespace penta
{
using namespace juce;
namespace { constexpr const char* kRoot = "PentaforgePreset"; }

PresetManager::PresetManager (String stateType) : type (std::move (stateType))
{
    favourites = StringArray::fromLines (favouritesFile().loadFileAsString());
    favourites.removeEmptyStrings();
    scan();
}

File PresetManager::folder() { return userDataFolder ("Presets"); }
File PresetManager::favouritesFile() { return userDataFolder ("Favourites.txt"); }
File PresetManager::fileFor (const String& name) { return folder().getChildFile (File::createLegalFileName (name.trim()) + kExtension); }

bool PresetManager::readHeader (const File& file, PresetInfo& p)
{
    const auto xml = parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (kRoot)) return false;
    p.name = xml->getStringAttribute ("name", file.getFileNameWithoutExtension());
    p.category = xml->getStringAttribute ("category");
    p.tags = StringArray::fromTokens (xml->getStringAttribute ("tags"), ",", "");
    p.tags.trim();
    p.tags.removeEmptyStrings();
    p.file = file;
    return true;
}

void PresetManager::scan()
{
    presets.clear();
    const auto& own = FactoryPresets::all();
    for (size_t i = 0; i < own.size(); ++i)
    {
        PresetInfo p;
        p.name = own[i].name;
        p.category = own[i].category;
        p.tags = own[i].tags;
        p.factory = static_cast<int> (i);
        presets.push_back (std::move (p));
    }
    auto files = folder().findChildFiles (File::findFiles, false, String ("*") + kExtension);
    files.sort();
    for (const auto& f : files)
    {
        PresetInfo p;
        if (readHeader (f, p)) presets.push_back (std::move (p));
    }
    for (auto& p : presets) p.favourite = favourites.contains (p.key());
    ++revision;
}

ValueTree PresetManager::read (const PresetInfo& p, StringArray& problems) const
{
    if (p.isFactory()) return FactoryPresets::makeSound (FactoryPresets::all()[static_cast<size_t> (p.factory)], type, problems);
    const auto xml = parseXML (p.file);
    if (xml != nullptr && xml->hasTagName (kRoot))
        if (const auto* sound = xml->getChildByName (type)) return ValueTree::fromXml (*sound);
    problems.add ("\"" + p.name + "\" could not be read");
    return {};
}

String PresetManager::write (const File& file, const PresetInfo& p, const ValueTree& sound) const
{
    XmlElement xml (kRoot);
    xml.setAttribute ("name", p.name);
    xml.setAttribute ("category", p.category);
    xml.setAttribute ("tags", p.tags.joinIntoString (", "));
    if (auto child = sound.createXml()) xml.addChildElement (child.release());
    if (! file.getParentDirectory().createDirectory()) return "The preset folder could not be created";
    return xml.writeTo (file) ? String() : "\"" + file.getFileName() + "\" could not be written"; // writes a copy first, so a full disk cannot damage the old one
}

String PresetManager::save (const String& name, const String& category, const StringArray& tags, const ValueTree& sound, bool replace)
{
    PresetInfo p;
    p.name = name.trim();
    p.category = category.trim();
    p.tags = tags;
    if (p.name.isEmpty() || File::createLegalFileName (p.name).isEmpty()) return "Type a name first";
    if (! replace && exists (p.name)) return "There is already a preset with this name";
    const auto problem = write (fileFor (p.name), p, sound);
    if (problem.isEmpty()) scan();
    return problem;
}

String PresetManager::rename (const PresetInfo& p, const String& newName)
{
    if (p.isFactory()) return "Factory presets keep their names. Use SAVE AS for a copy.";
    const auto target = fileFor (newName);
    if (newName.trim().isEmpty()) return "Type a name first";
    if (target != p.file && target.existsAsFile()) return "There is already a preset with this name";
    StringArray problems;
    const auto sound = read (p, problems);
    if (! sound.isValid()) return problems.joinIntoString ("\n");
    auto renamed = p;
    renamed.name = newName.trim();
    if (const auto problem = write (target, renamed, sound); problem.isNotEmpty()) return problem;
    if (target != p.file) p.file.deleteFile();
    if (p.favourite) { favourites.removeString (p.key()); renamed.file = target; favourites.add (renamed.key()); favouritesFile().replaceWithText (favourites.joinIntoString ("\n")); }
    scan();
    return {};
}

String PresetManager::remove (const PresetInfo& p)
{
    if (p.isFactory()) return "Factory presets cannot be deleted";
    if (! p.file.moveToTrash()) return "\"" + p.name + "\" could not be moved to the bin";
    scan();
    return {};
}

String PresetManager::import (const File& file)
{
    PresetInfo p;
    if (! readHeader (file, p)) return "\"" + file.getFileName() + "\" is not a Pentaforge preset";
    if (! folder().createDirectory()) return "The preset folder could not be created";
    const auto target = folder().getNonexistentChildFile (File::createLegalFileName (p.name), kExtension, false);
    if (! file.copyFileTo (target)) return "\"" + file.getFileName() + "\" could not be copied";
    scan();
    return {};
}

String PresetManager::exportTo (const PresetInfo& p, const File& file) const
{
    StringArray problems;
    const auto sound = read (p, problems);
    return sound.isValid() ? write (file, p, sound) : problems.joinIntoString ("\n");
}

void PresetManager::setFavourite (const PresetInfo& p, bool on)
{
    const auto key = p.key();
    favourites.removeString (key);
    if (on) favourites.add (key);
    favouritesFile().getParentDirectory().createDirectory();
    favouritesFile().replaceWithText (favourites.joinIntoString ("\n"));
    for (auto& x : presets) if (x.key() == key) x.favourite = on;
    ++revision;
}

std::vector<int> PresetManager::find (const String& words, const String& category) const
{
    const auto wanted = StringArray::fromTokens (words, " ", "");
    std::vector<int> result;
    for (size_t i = 0; i < presets.size(); ++i)
    {
        const auto& p = presets[i];
        if (category == "*" ? ! p.favourite : category == "+" ? p.isFactory() : category.isNotEmpty() && p.category != category) continue;
        const auto text = p.name + " " + p.category + " " + p.tags.joinIntoString (" ");
        bool fits = true;
        for (const auto& w : wanted) fits = fits && (w.isEmpty() || text.containsIgnoreCase (w));
        if (fits) result.push_back (static_cast<int> (i));
    }
    return result;
}

int PresetManager::indexOf (const String& key) const
{
    for (size_t i = 0; i < presets.size(); ++i) if (presets[i].key() == key) return static_cast<int> (i);
    return -1;
}
}
