#include "FxPresets.h"
#include "Language.h"
#include "EffectRack.h"
#include "HallPresets.h"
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

using Kind = FxPresets::Kind;

juce::String factoryName (int index, Kind kind = Kind::chain)
{
    if (kind != Kind::chain)
    {
        const char* const names[] = { "Wood Hall", "Glass Rain", "Aurora", "Time Mirror" };
        static_assert (std::size (names) == std::size (vm::hallNames));
        return word (vm::hallNames[index], names[index]);
    }
    if (index == 0) return word ("Geige pur", "Pure violin");
    if (index == 1) return word ("Gitarre clean", "Clean guitar");
    return word ("Gitarre verzerrt", "Distorted guitar");
}

// Use the engine's on-disk keys for the four inserts and their compatibility
// controls. In particular, never apply arbitrary keys from a preset file.
using Field = vm::settingsfile::Field;
const std::vector<const Field*>& effectFields (Kind kind)
{
    struct Catalog
    {
        std::vector<const Field*> chain, grains, hall;
        Catalog()
        {
            for (const auto& f : vm::settingsfile::table())
            {
                const std::string_view key (f.key);
                const bool room = key.substr (0, 4) == "hall", grain = key.substr (0, 5) == "grain";
                if (room && key != "hallEnabled") hall.push_back (&f);
                if (grain) grains.push_back (&f);
                if (key == "rackEnabled" || key == "crazyGrains" || room || grain || key.substr (0, 2) == "fx")
                    chain.push_back (&f);
            }
        }
    };
    static const Catalog catalog;
    return kind == Kind::chain ? catalog.chain : kind == Kind::grains ? catalog.grains : catalog.hall;
}

const char* format (Kind kind)
{
    return kind == Kind::chain ? "VioLogic-FX-1" : kind == Kind::grains ? "VioLogic-Grains-1" : "VioLogic-Reverb-1";
}
}

FxPresets::FxPresets (const juce::File& appFolder, vm::Settings& liveSettings, std::function<void()> changed, Kind scope)
    : kind (scope), folder (appFolder.getChildFile (scope == Kind::chain ? "Effekt-Presets" :
                                                   scope == Kind::grains ? "Crazy-Grains-Presets" : "Hall-Presets")),
      live (liveSettings), onChange (std::move (changed))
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

void FxPresets::showSlot (int index)
{
    if (index != slot)
    {
        slot = index;
        selected = {};
        factoryIndex = -1;
    }
    sync();
}

bool FxPresets::correctSlot() const
{
    return kind == Kind::chain || vm::fx::slot (live, slot).type ==
           (kind == Kind::grains ? vm::FxType::Grains : vm::FxType::Hall);
}

std::vector<double> FxPresets::capture() const
{
    // Convert any instance into the existing, named fields. The first instance
    // and its MIDI bindings stay intact when working on a second one.
    vm::Settings local;
    if (kind != Kind::chain) vm::fx::applyAmbient (local, vm::fx::slot (live, slot));
    std::vector<double> values;
    values.reserve (effectFields (kind).size());
    for (const auto* f : effectFields (kind)) values.push_back (f->get (kind == Kind::chain ? live : local));
    return values;
}

void FxPresets::applySingle (vm::Settings& local) const
{
    // Read the parameter values only. Keep the current slot ID, bypass and sends.
    local.crazyGrains = kind == Kind::grains;
    local.hallEnabled = kind == Kind::hall;
    const auto source = vm::fx::slot (local, 0);
    auto dest = vm::fx::slot (live, slot);
    dest.mix = source.mix;
    std::copy (std::begin (source.params), std::end (source.params), std::begin (dest.params));
    vm::fx::setSlot (live, slot, dest);
}

bool FxPresets::modified() const
{
    if (selected.values.empty()) return false;
    const auto current = capture();
    return ! std::equal (current.begin(), current.end(), selected.values.begin(), selected.values.end(),
                         [] (double a, double b) { return std::abs (a - b) <= 1.0e-8; });
}

void FxPresets::sync()
{
    auto label = factoryIndex >= 0 ? factoryName (factoryIndex, kind) : selected.label;
    if (label.isEmpty())
        label = kind == Kind::chain ? word ("Effekt-Preset", "Effect preset") :
                kind == Kind::grains ? word ("Crazy-Grains-Preset", "Crazy Grains preset") : word ("Hall-Preset", "Reverb preset");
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
    if (kind != Kind::chain)
    {
        choose.setTooltip (label + "\n" + word ("Lädt Klang und Mischung dieses Platzes. Signalwege und Schalter bleiben unverändert.",
                                             "Load the sound and mix for this slot. Routing and bypass stay unchanged."));
        save.setTooltip (word ("Nur diesen Effekt speichern. Bei einem Werksklang entsteht eine eigene Kopie.",
                               "Save just this effect. Factory presets are saved as personal copies."));
        more.setTooltip (word ("Diesen Effekt unter neuem Namen sichern oder ein eigenes Preset umbenennen oder löschen.",
                               "Save this effect under a new name, or rename or delete your preset."));
    }
}

std::vector<FxPresets::Entry> FxPresets::list() const
{
    std::vector<Entry> entries;
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.vlfx"))
    {
        if (file.getSize() > 65536 || file.isSymbolicLink()) continue;
        const auto doc = juce::JSON::parse (file);
        if (doc["format"].toString() != format (kind) || ! doc["name"].isString()) continue;
        Entry entry { file, doc["name"].toString().trim(), {} };
        if (entry.label.isEmpty() || entry.label.length() > 54) continue;
        for (const auto* f : effectFields (kind))
        {
            const auto v = doc[f->key];
            if (! v.isInt() && ! v.isInt64() && ! v.isDouble()) break;
            const auto number = (double) v;
            if (! std::isfinite (number) || number < f->low || number > f->high
                || (f->type != Field::Type::Number && std::abs (std::round (number) - number) > 1.0e-8)) break;
            entry.values.push_back (number);
        }
        if (entry.values.size() == effectFields (kind).size()) entries.push_back (std::move (entry));
    }
    std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
        { return a.label.compareNatural (b.label) < 0; });
    return entries;
}

bool FxPresets::store (juce::String label, const juce::File& file, bool renameOnly)
{
    if (! correctSlot()) return false;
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
    if (! renameOnly) entry.values = capture();

    juce::var doc (new juce::DynamicObject());
    auto* data = doc.getDynamicObject();
    data->setProperty ("format", format (kind));
    data->setProperty ("name", label);
    size_t i = 0;
    for (const auto* f : effectFields (kind)) data->setProperty (f->key, entry.values[i++]);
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
    if (! correctSlot() || entry.values.size() != effectFields (kind).size()) return;
    vm::Settings local;
    size_t i = 0;
    for (const auto* f : effectFields (kind)) f->set (kind == Kind::chain ? live : local, entry.values[i++]);
    if (kind != Kind::chain) applySingle (local);
    entry.values = capture();
    selected = std::move (entry);
    factoryIndex = -1;
    sync();
    if (onChange) onChange();
}

void FxPresets::loadFactory (int index)
{
    if (! correctSlot()) return;
    if (kind == Kind::chain) vm::fx::factory (live, index);
    else
    {
        vm::Settings local;
        vm::applyHallPreset (local, index);
        applySingle (local);
    }
    selected = { {}, {}, capture() };
    factoryIndex = index;
    sync();
    if (onChange) onChange();
}

void FxPresets::menu()
{
    auto entries = list();
    juce::PopupMenu popup;
    popup.addSectionHeader (word ("Werksklänge", "Factory presets"));
    const int count = kind == Kind::chain ? 3 : (int) std::size (vm::hallNames);
    for (int i = 0; i < count; ++i) popup.addItem (i + 1, factoryName (i, kind), true, i == factoryIndex);
    if (! entries.empty()) popup.addSectionHeader (word ("Eigene Presets", "My presets"));
    int id = count + 1;
    for (const auto& e : entries) popup.addItem (id++, e.label, true, e.file == selected.file);
    juce::Component::SafePointer<FxPresets> safe (this);
    popup.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (choose).withMinimumWidth (choose.getWidth()),
        [safe, count, entries = std::move (entries), index = slot] (int result)
        {
            if (! safe || result <= 0 || safe->slot != index) return;
            if (result <= count) safe->loadFactory (result - 1);
            else if ((size_t) (result - count - 1) < entries.size()) safe->load (entries[(size_t) (result - count - 1)]);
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

    for (auto scope : { Kind::grains, Kind::hall })
    {
        vm::Settings sound;
        const auto type = scope == Kind::grains ? vm::FxType::Grains : vm::FxType::Hall;
        vm::fx::assign (sound, 0, type);
        vm::fx::assign (sound, 2, type);
        const auto first = vm::fx::slot (sound, 0);
        auto second = vm::fx::slot (sound, 2);
        second.enabled = false;
        second.as = second.ah = false;
        second.mh = true;
        vm::fx::setSlot (sound, 2, second);
        FxPresets ambient (temporaryFolder, sound, [] {}, scope);
        ambient.showSlot (2);
        for (int i = 0; i < (int) std::size (vm::hallNames); ++i)
        {
            ambient.loadFactory (i);
            if (ambient.modified() || ! ambient.choose.getButtonText().startsWith (factoryName (i, scope))) return false;
        }
        const auto expected = ambient.capture();
        if (! ambient.store ("Test", {}, false)) return false;
        const auto item = juce::JSON::parse (ambient.selected.file);
        if (! item.isObject() || item.hasProperty ("rackEnabled") || item.hasProperty ("fx2Type")
            || item.hasProperty ("crazyGrains") || item.hasProperty ("hallEnabled")
            || item.hasProperty ("grainTimeMs") != (scope == Kind::grains)
            || item.hasProperty ("hallMix") != (scope == Kind::hall)) return false;
        ambient.loadFactory (0);
        if (ambient.capture() == expected) return false;
        FxPresets again (temporaryFolder, sound, [] {}, scope);
        again.showSlot (2);
        const auto saved = again.list();
        if (saved.size() != 1) return false;
        again.load (saved.front());
        if (again.capture() != expected || again.modified()) return false;
        const auto loaded = vm::fx::slot (sound, 2);
        if (loaded.enabled || loaded.as || loaded.ah || ! loaded.mh || loaded.id != second.id
            || std::abs (first.mix - vm::fx::slot (sound, 0).mix) > .00001f || ! again.removeSelected()) return false;
    }

    doc.getDynamicObject()->setProperty ("fx2Type", 999);
    return file.replaceWithText (juce::JSON::toString (doc, false, 15)) && reopened.list().empty()
        && file.deleteFile();
}
