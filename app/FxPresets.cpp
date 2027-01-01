#include "FxPresets.h"
#include "Language.h"
#include "EffectRack.h"
#include "SettingsText.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace
{
juce::String word (const char* de, const char* en)
{
    return juce::String::fromUTF8 (lang::english() ? en : de);
}

juce::String factoryName (int index)
{
    if (index == 0) return word ("Geige pur", "Pure violin");
    if (index == 1) return word ("Gitarre clean", "Clean guitar");
    return word ("Gitarre verzerrt", "Distorted guitar");
}

// Use the engine's on-disk keys for the four inserts and their compatibility
// controls. In particular, never apply arbitrary keys from a preset file.
using Field = vm::settingsfile::Field;
const std::vector<const Field*>& effectFields()
{
    static const auto result = []
    {
        std::vector<const Field*> fields;
        for (const auto& f : vm::settingsfile::table())
        {
            const std::string_view key (f.key);
            if (key == "rackEnabled" || key == "crazyGrains" || key.substr (0, 4) == "hall"
                || key.substr (0, 5) == "grain" || key.substr (0, 2) == "fx")
                fields.push_back (&f);
        }
        return fields;
    }();
    return result;
}

std::vector<double> capture (const vm::Settings& s)
{
    std::vector<double> values;
    values.reserve (effectFields().size());
    for (const auto* f : effectFields()) values.push_back (f->get (s));
    return values;
}

constexpr const char* format = "VioLogic-FX-1";
}

FxPresets::FxPresets (const juce::File& appFolder, vm::Settings& liveSettings, std::function<void()> changed)
    : folder (appFolder.getChildFile ("Effekt-Presets")), live (liveSettings), onChange (std::move (changed))
{
    for (auto* b : { &choose, &save, &more })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        lang::keepText (*b);
        addAndMakeVisible (*b);
    }
    choose.onClick = [this] { menu(); };
    save.onClick = [this] { if (selected.file == juce::File()) requestName (false); else confirm (false); };
    more.onClick = [this] { actions(); };
    sync();
}

void FxPresets::resized()
{
    auto r = getLocalBounds();
    more.setBounds (r.removeFromRight (30));
    r.removeFromRight (4);
    save.setBounds (r.removeFromRight (86));
    r.removeFromRight (4);
    choose.setBounds (r);
}

bool FxPresets::modified() const
{
    if (selected.values.empty()) return false;
    size_t i = 0;
    for (const auto* f : effectFields())
        if (std::abs (f->get (live) - selected.values[i++]) > 1.0e-8) return true;
    return false;
}

void FxPresets::sync()
{
    auto label = factoryIndex >= 0 ? factoryName (factoryIndex) : selected.label;
    if (label.isEmpty()) label = word ("Effekt-Preset", "Effect preset");
    if (modified()) label = "* " + label;
    choose.setButtonText (label + juce::String::fromUTF8 (" ▾"));
    choose.setTooltip (label + "\n" + word (
        "Lädt nur die Effektplätze 2–5. So bleiben Harmonizer, Instrument und Ausgänge unverändert. * zeigt Änderungen an.",
        "Loads effect slots 2–5 only, preserving the harmonizer, instrument and outputs. * marks changes."));
    save.setButtonText (word ("Speichern", "Save"));
    save.setTooltip (word ("Speichert nur die Effektkette. Werksklänge werden als eigene Kopie gesichert.",
                           "Save just the effects chain. Factory presets are saved as personal copies."));
    more.setButtonText (juce::String::fromUTF8 ("…"));
    more.setTooltip (word ("Effektkette unter neuem Namen speichern, eigenes Preset umbenennen oder löschen.",
                           "Save the chain under a new name, rename or delete your own preset."));
}

std::vector<FxPresets::Entry> FxPresets::list() const
{
    std::vector<Entry> entries;
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.vlfx"))
    {
        if (file.getSize() > 65536 || file.isSymbolicLink()) continue;
        const auto doc = juce::JSON::parse (file);
        if (doc["format"].toString() != format || ! doc["name"].isString()) continue;
        Entry entry { file, doc["name"].toString().trim(), {} };
        if (entry.label.isEmpty() || entry.label.length() > 54) continue;
        for (const auto* f : effectFields())
        {
            const auto v = doc[f->key];
            if (! v.isInt() && ! v.isInt64() && ! v.isDouble()) break;
            const auto number = (double) v;
            if (! std::isfinite (number) || number < f->low || number > f->high
                || (f->type != Field::Type::Number && std::abs (std::round (number) - number) > 1.0e-8)) break;
            entry.values.push_back (number);
        }
        if (entry.values.size() == effectFields().size()) entries.push_back (std::move (entry));
    }
    std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
        { return a.label.compareNatural (b.label) < 0; });
    return entries;
}

bool FxPresets::store (juce::String label, const juce::File& file, bool renameOnly)
{
    label = label.trim();
    if (label.isEmpty() || label.length() > 54 || label.containsAnyOf ("\r\n\t")) return false;
    const bool create = file == juce::File();
    Entry entry;
    for (auto& item : list())
    {
        if (item.file == file) entry = std::move (item);
        else if (item.label.equalsIgnoreCase (label)) return false;
    }
    if ((! create && entry.file != file) || (create && renameOnly)) return false;
    if (create) entry.file = folder.getChildFile (juce::Uuid().toString() + ".vlfx");
    entry.label = label;
    if (! renameOnly) entry.values = capture (live);

    juce::var doc (new juce::DynamicObject());
    auto* data = doc.getDynamicObject();
    data->setProperty ("format", format);
    data->setProperty ("name", label);
    size_t i = 0;
    for (const auto* f : effectFields()) data->setProperty (f->key, entry.values[i++]);
    if (folder.createDirectory().failed() || ! entry.file.replaceWithText (juce::JSON::toString (doc, false, 15),
                                                                           false, false, "\n")) return false;
    selected = std::move (entry);
    factoryIndex = -1;
    sync();
    return true;
}

bool FxPresets::removeSelected()
{
    for (const auto& item : list())
        if (item.file == selected.file && item.file.deleteFile())
        {
            selected = {};
            sync();
            return true;
        }
    return false;
}

void FxPresets::load (Entry entry)
{
    if (entry.values.size() != effectFields().size()) return;
    size_t i = 0;
    for (const auto* f : effectFields()) f->set (live, entry.values[i++]);
    entry.values = capture (live);
    selected = std::move (entry);
    factoryIndex = -1;
    sync();
    if (onChange) onChange();
}

void FxPresets::loadFactory (int index)
{
    vm::fx::factory (live, index);
    selected = { {}, {}, capture (live) };
    factoryIndex = index;
    sync();
    if (onChange) onChange();
}

void FxPresets::menu()
{
    auto entries = list();
    juce::PopupMenu popup;
    popup.addSectionHeader (word ("Werksklänge", "Factory presets"));
    for (int i = 0; i < 3; ++i) popup.addItem (i + 1, factoryName (i), true, i == factoryIndex);
    if (! entries.empty()) popup.addSectionHeader (word ("Eigene Effektketten", "My effect chains"));
    int id = 4;
    for (const auto& e : entries) popup.addItem (id++, e.label, true, e.file == selected.file);
    juce::Component::SafePointer<FxPresets> safe (this);
    popup.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (choose).withMinimumWidth (choose.getWidth()),
        [safe, entries = std::move (entries)] (int result)
        {
            if (! safe || result <= 0) return;
            if (result <= 3) safe->loadFactory (result - 1);
            else if ((size_t) (result - 4) < entries.size()) safe->load (entries[(size_t) (result - 4)]);
        });
}

void FxPresets::actions()
{
    const bool own = selected.file != juce::File();
    juce::PopupMenu popup;
    popup.addItem (1, word ("Speichern unter …", "Save as …"));
    popup.addItem (2, word ("Umbenennen …", "Rename …"), own);
    popup.addItem (3, word ("Löschen …", "Delete …"), own);
    juce::Component::SafePointer<FxPresets> safe (this);
    popup.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more), [safe] (int result)
    {
        if (! safe || result <= 0) return;
        if (result == 3) safe->confirm (true);
        else safe->requestName (result == 2);
    });
}

void FxPresets::requestName (bool renameOnly)
{
    const auto title = renameOnly ? word ("Effekt-Preset umbenennen", "Rename effect preset")
                                  : word ("Effekt-Preset speichern", "Save effect preset");
    auto* window = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", renameOnly ? selected.label : juce::String(), "Name");
    if (auto* e = window->getTextEditor ("name")) e->setInputRestrictions (54);
    window->addButton (renameOnly ? word ("Umbenennen", "Rename") : word ("Speichern", "Save"), 1,
                       juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton (word ("Abbrechen", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<FxPresets> safe (this);
    juce::Component::SafePointer<juce::AlertWindow> alert (window);
    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe, alert, renameOnly, file = selected.file] (int result)
        {
            if (! safe || ! alert || result != 1 || safe->selected.file != file) return;
            if (! safe->store (alert->getTextEditorContents ("name"), renameOnly ? file : juce::File(), renameOnly))
                safe->problem (word ("Bitte einen freien Namen wählen und die Schreibrechte prüfen.",
                                     "Choose an unused name and check write permissions."));
        }), true);
}

void FxPresets::confirm (bool deleting)
{
    if (selected.file == juce::File()) return;
    const auto title = deleting ? word ("Effekt-Preset löschen?", "Delete effect preset?")
                                : word ("Effekt-Preset überschreiben?", "Overwrite effect preset?");
    juce::Component::SafePointer<FxPresets> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
        .withTitle (title).withMessage (selected.label).withAssociatedComponent (this)
        .withButton (deleting ? word ("Löschen", "Delete") : word ("Überschreiben", "Overwrite"), 1)
        .withButton (word ("Abbrechen", "Cancel"), 0), [safe, deleting, file = selected.file] (int result)
        {
            if (! safe || result != 1 || safe->selected.file != file) return;
            if (! (deleting ? safe->removeSelected() : safe->store (safe->selected.label, file, false)))
                safe->problem (word ("Das Effekt-Preset konnte nicht geändert werden.", "Could not change the effect preset."));
        });
}

void FxPresets::problem (const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
        word ("Effekt-Preset", "Effect preset"), message, "OK", this);
}

bool FxPresets::selfTest (const juce::File& temporaryFolder)
{
    vm::Settings s;
    s.audioSolo = s.soloExplicit = true;
    s.midiHarmony = false;
    s.gateDb = -37;
    s.slot1Mix = .75f;
    s.stringCal[3] = { 196, 761 };
    int changed = 0;
    FxPresets panel (temporaryFolder, s, [&] { ++changed; });
    panel.setSize (320, 26);
    for (auto* b : { &panel.choose, &panel.save, &panel.more })
        if (b->getTooltip().isEmpty() || b->getWidth() <= 0) return false;
    for (int i = 0; i < 3; ++i)
    {
        panel.loadFactory (i);
        if (! s.rackEnabled || panel.modified() || panel.removeSelected()
            || ! panel.choose.getButtonText().startsWith (factoryName (i))) return false;
    }
    if (s.rack[1].type != vm::FxType::Distortion || std::abs (s.gateDb + 37) > 1.0e-5f || std::abs (s.slot1Mix - .75f) > 1.0e-5f
        || s.midiHarmony || ! s.audioSolo || std::abs (s.stringCal[3].decayMs - 761) > 1.0e-5f || changed != 3) return false;

    const auto name = juce::String::fromUTF8 ("Übung / kräftig");
    if (! panel.store (name, {}, false) || panel.store (name, {}, false) || panel.store (" ", {}, false)) return false;
    const auto file = panel.selected.file;
    if (file.getParentDirectory() != panel.folder) return false;
    s.gateDb = -31;
    if (panel.modified()) return false;
    s.rack[1].mix = .2f;
    panel.sync();
    if (! panel.choose.getButtonText().startsWith ("* ") || ! panel.store ("Probe", file, true)
        || ! panel.modified()) return false;

    auto doc = juce::JSON::parse (file);
    if (! doc.isObject() || doc.hasProperty ("gateDb") || doc.hasProperty ("midiHarmony")
        || doc.hasProperty ("stringCal") || doc.hasProperty ("slot1Mix")) return false;
    doc.getDynamicObject()->setProperty ("gateDb", -69);
    if (! file.replaceWithText (juce::JSON::toString (doc, false, 15))) return false;
    FxPresets reopened (temporaryFolder, s, [&] { ++changed; });
    auto items = reopened.list();
    if (items.size() != 1 || items[0].label != "Probe") return false;
    reopened.load (items[0]);
    if (changed != 4 || reopened.modified() || std::abs (s.rack[1].mix - .88f) > 1.0e-5f || std::abs (s.gateDb + 31) > 1.0e-5f
        || std::abs (s.slot1Mix - .75f) > 1.0e-5f || s.midiHarmony || ! s.audioSolo || std::abs (s.stringCal[3].decayMs - 761) > 1.0e-5f) return false;
    s.rack[1].mix = .42f;
    if (! reopened.store ("Probe", file, false) || reopened.modified() || ! reopened.removeSelected()
        || ! reopened.list().empty() || std::abs (s.rack[1].mix - .42f) > 1.0e-5f) return false;

    doc.getDynamicObject()->setProperty ("fx2Type", 999);
    return file.replaceWithText (juce::JSON::toString (doc, false, 15)) && reopened.list().empty()
        && file.deleteFile();
}
