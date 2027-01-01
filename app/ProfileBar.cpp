// The instrument profile in the main window (see ProfileBar.h).
#include "Language.h"
#include "ProfileBar.h"

#include "ProfileStore.h"

namespace
{
    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }
    juce::String U (const std::string& utf8) { return juce::String::fromUTF8 (utf8.c_str(), static_cast<int> (utf8.size())); }

    juce::String quoted (const juce::String& name)
    {
        return U ("\xe2\x80\x9e") + name + U ("\xe2\x80\x9c");
    }

    enum MenuItem { itemCreate = 1, itemRename, itemRemove, itemCalibrate, itemAdopt };
    enum StartValues { startLikeActive = 1, startFactory = 2 };
}

ProfileBar::ProfileBar()
{
    box.setWantsKeyboardFocus (false);   // the space bar belongs to the master switch
    box.setMouseClickGrabsKeyboardFocus (false);
    box.setTooltip (U ("Geigen-Preset: Speichert die Erkennung f\xc3\xbcr eine Geige mit ihrem Tonabnehmer \xe2\x80\x93 "
                       "Saitenzahl und tiefsten Ton, Eingangspegel, In-/Out-Schwelle, Sprungschutz, Tracking-Filter, "
                       "Pegel je Saite und Kamera-Totzone. Sound-Presets und Songwechsel lassen diese Werte unver\xc3\xa4ndert; "
                       "das automatische Einmessen stellt sie f\xc3\xbcr das gew\xc3\xa4hlte Geigen-Preset ein. "
                       "Lege f\xc3\xbcr jede Geige ein eigenes an."));
    box.onChange = [this]
    {
        const int id = box.getSelectedId();
        if (id > 0 && id != shown.activeId() && onSelect)
            onSelect (id);
    };

    menuButton.setButtonText (U ("\xe2\x80\xa6"));
    menuButton.setWantsKeyboardFocus (false);
    menuButton.setMouseClickGrabsKeyboardFocus (false);
    menuButton.setTooltip (U ("Ein neues Geigen-Preset anlegen, das gew\xc3\xa4hlte umbenennen oder l\xc3\xb6schen, "
                              "oder es automatisch einmessen."));
    menuButton.onClick = [this] { showMenu(); };

    lang::keepText (box);
    addAndMakeVisible (box);
    addAndMakeVisible (menuButton);
}

void ProfileBar::show (const vm::ProfileList& list, bool canAdopt, const juce::String& version)
{
    bool sameItems = box.getNumItems() == static_cast<int> (list.all().size());
    for (int i = 0; sameItems && i < box.getNumItems(); ++i)
        sameItems = box.getItemId (i) == list.all()[static_cast<size_t> (i)].id
                 && box.getItemText (i) == U (list.all()[static_cast<size_t> (i)].name);

    if (! sameItems)
    {
        box.clear (juce::dontSendNotification);
        for (const auto& p : list.all())
            box.addItem (U (p.name), p.id);
    }

    shown = list;
    adopt = canAdopt;
    adoptVersion = version;
    box.setSelectedId (list.activeId(), juce::dontSendNotification);
}

void ProfileBar::resized()
{
    auto r = getLocalBounds();
    menuButton.setBounds (r.removeFromRight (kMenuWidth));
    r.removeFromRight (kGap);
    box.setBounds (r);
}

//==============================================================================
void ProfileBar::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem (itemCreate, U ("Neues Geigen-Preset \xe2\x80\xa6"));
    menu.addItem (itemRename, U ("Umbenennen \xe2\x80\xa6"), shown.activeProfile() != nullptr);
    menu.addItem (itemRemove, U ("L\xc3\xb6schen \xe2\x80\xa6"), shown.all().size() >= 2);
    menu.addSeparator();
    menu.addItem (itemCalibrate, U ("Automatisch einmessen \xe2\x80\xa6"), onCalibrate != nullptr);
    if (adopt)
        menu.addItem (itemAdopt, U ("Werte aus Version ") + adoptVersion + U (" \xc3\xbc" "bernehmen"));

    juce::Component::SafePointer<ProfileBar> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuButton),
                        [safe] (int result)
                        {
                            auto* bar = safe.getComponent();
                            if (bar == nullptr)
                                return;

                            if (result == itemCreate)          bar->askCreate();
                            else if (result == itemRename)     bar->askRename();
                            else if (result == itemRemove)     bar->askRemove();
                            else if (result == itemCalibrate)  { if (bar->onCalibrate) bar->onCalibrate(); }
                            else if (result == itemAdopt)      { if (bar->onAdopt) bar->onAdopt(); }
                        });
}

/** Shows the window; `onConfirm` runs only for the confirming button (result 1). "Abbrechen",
    Escape or the window going away change nothing. */
void ProfileBar::showDialog (juce::AlertWindow* window, std::function<void (juce::AlertWindow&)> onConfirm)
{
    juce::Component::SafePointer<ProfileBar> safe (this);
    juce::Component::SafePointer<juce::AlertWindow> alert (window);

    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, alert, onConfirm] (int result)
    {
        if (result == 1 && safe.getComponent() != nullptr && alert.getComponent() != nullptr)
            onConfirm (*alert.getComponent());
    }), true);

    if (auto* editor = window->getTextEditor ("name"))
        editor->grabKeyboardFocus();
}

void ProfileBar::askCreate()
{
    const auto* active = shown.activeProfile();
    const auto suggestion = U (shown.uniqueName (U ("Neue Geige").toStdString()));

    auto* window = new juce::AlertWindow (U ("Neues Geigen-Preset"), {}, juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", suggestion, "Name");
    if (auto* editor = window->getTextEditor ("name"))
    {
        editor->setInputRestrictions (ProfileStore::kMaxNameLength);
        editor->selectAll();
    }

    juce::StringArray starts;
    starts.add (U ("Wie ") + quoted (active != nullptr ? U (active->name) : U ("aktuelle Werte")));
    starts.add (U ("Werkseinstellungen"));
    window->addComboBox ("start", starts, U ("Startwerte"));
    if (auto* startBox = window->getComboBoxComponent ("start"))
        startBox->setSelectedId (startLikeActive, juce::dontSendNotification);

    window->addButton (U ("Anlegen"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton (U ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showDialog (window, [this] (juce::AlertWindow& w)
    {
        auto name = ProfileStore::cleanName (w.getTextEditorContents ("name"));
        if (name.isEmpty())
            name = U ("Neue Geige");

        const auto* startBox = w.getComboBoxComponent ("start");
        const bool factory = startBox != nullptr && startBox->getSelectedId() == startFactory;
        if (onCreate)
            onCreate (name, factory);
    });
}

void ProfileBar::askRename()
{
    const auto* active = shown.activeProfile();
    if (active == nullptr)
        return;

    const int id = active->id;   // by id: a MIDI switch while the window is open cannot redirect it

    auto* window = new juce::AlertWindow (U ("Geigen-Preset umbenennen"), {}, juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", U (active->name), "Name");
    if (auto* editor = window->getTextEditor ("name"))
    {
        editor->setInputRestrictions (ProfileStore::kMaxNameLength);
        editor->selectAll();
    }

    window->addButton (U ("Umbenennen"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton (U ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showDialog (window, [this, id] (juce::AlertWindow& w)
    {
        const auto name = ProfileStore::cleanName (w.getTextEditorContents ("name"));
        if (name.isNotEmpty() && onRename)
            onRename (id, name);
    });
}

void ProfileBar::askRemove()
{
    const auto* active = shown.activeProfile();
    if (active == nullptr || shown.all().size() < 2)
        return;

    const int id = active->id;
    const auto message = U ("Geigen-Preset ") + quoted (U (active->name))
                       + U (" l\xc3\xb6schen? Seine Erkennungswerte gehen dabei verloren.");

    auto* window = new juce::AlertWindow (U ("L\xc3\xb6schen"), message, juce::MessageBoxIconType::QuestionIcon, this);
    window->addButton (U ("L\xc3\xb6schen"), 1);
    window->addButton (U ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showDialog (window, [this, id] (juce::AlertWindow&)
    {
        if (onRemove)
            onRemove (id);
    });
}
