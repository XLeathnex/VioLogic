#include "Language.h"

#include <algorithm>
#include <atomic>
#include <unordered_map>

namespace lang
{
namespace
{
using String = juce::String;
std::atomic<bool> inEnglish { false };
std::function<void()> changed;
const juce::Identifier keep ("vlKeepText"), firstUser ("vlUserFirst"), lastUser ("vlUserLast");

struct Translation { const char* de; const char* en; };
constexpr Translation entries[] = {
   #include "English.inc"
};

struct Dictionary
{
    std::unordered_map<String, String> words;

    // Tooltips often combine two paragraphs, an axis range or a channel
    // number. Match whole catalogue fragments separated by boundaries.
    using Entry = std::pair<String, String>;
    std::unordered_map<juce::juce_wchar, std::vector<Entry>> phrases;

    void add (const String& from, const String& to)
    {
        if (! words.emplace (from, to).second) return;
        if (from.length() >= 4 && ! from.containsChar ('\n'))
            phrases[from[0]].emplace_back (from, to);
    }

    void order()
    {
        for (auto& group : phrases)
            std::stable_sort (group.second.begin(), group.second.end(), [] (const Entry& a, const Entry& b)
            {
                return a.first.length() > b.first.length();
            });
    }

    String translate (const String& source, bool composite) const
    {
        const auto key = source.trim();
        if (key.isEmpty()) return source;
        if (auto match = words.find (key); match != words.end())
        {
            if (source == key) return match->second;
            return source.replaceFirstOccurrenceOf (key, match->second);
        }
        if (! composite || ! source.containsAnyOf (" \n:·()")) return source;

        String result;
        const auto* start = source.toRawUTF8();
        auto p = source.getCharPointer();
        bool boundary = true;
        while (! p.isEmpty())
        {
            const auto group = phrases.find (*p);
            if (boundary && group != phrases.end())
            {
                bool consumed = false;
                for (const auto& pair : group->second)
                {
                    if (p.compareUpTo (pair.first.getCharPointer(), pair.first.length()) != 0)
                        continue;
                    auto end = p + pair.first.length();
                    if (juce::CharacterFunctions::isLetterOrDigit (*end)) continue;
                    result << String::fromUTF8 (start, (int) (p.getAddress() - start)) << pair.second;
                    p = end;
                    start = p.getAddress();
                    consumed = true;
                    break;
                }
                if (consumed) continue;
            }
            boundary = ! juce::CharacterFunctions::isLetterOrDigit (p.getAndAdvance());
        }
        return result.isEmpty() ? source : result + String::fromUTF8 (start);
    }
};

struct Catalogue
{
    Dictionary toEnglish, toGerman;
    Catalogue()
    {
        for (auto item : entries)
        {
            const auto de = String::fromUTF8 (item.de);
            const auto en = String::fromUTF8 (item.en);
            toEnglish.add (de, en);
            // An ellipsis is also the entire label of a menu button.
            if (en != String::fromUTF8 ("\xe2\x80\xa6")) toGerman.add (en, de);
        }
        toEnglish.order();
        toGerman.order();
    }
};

const Catalogue& catalogue()
{
    static const Catalogue data;
    return data;
}

// Keep the original when different controls share the same translated verb.
// Controls can be re-used for a different action while English is active.
String display (juce::Component& owner, const juce::Identifier& property, const String& value)
{
    auto& props = owner.getProperties();
    if (auto* stored = props.getVarPointer (property))
    {
        const auto original = stored->toString();
        if (value == catalogue().toEnglish.translate (original, true))
        {
            if (inEnglish) return value;
            props.remove (property);
            return original;
        }
        props.remove (property);
    }
    const auto& dict = inEnglish ? catalogue().toEnglish : catalogue().toGerman;
    const auto& other = inEnglish ? catalogue().toGerman : catalogue().toEnglish;
    if (other.words.count (value) != 0) return value;
    auto result = dict.translate (value, true);
    if (inEnglish && value != result) props.set (property, value);
    return result;
}

void visit (juce::Component& c, bool visibleOnly)
{
    static const juce::Identifier tipKey ("vlTip"), textKey ("vlText"), emptyKey ("vlEmpty");
    if (visibleOnly && ! c.isVisible()) return;
    if (auto* tip = dynamic_cast<juce::SettableTooltipClient*> (&c))
    {
        const auto old = tip->juce::SettableTooltipClient::getTooltip();
        const auto value = display (c, tipKey, old);
        if (value != old) tip->setTooltip (value);
    }
    if (c.getProperties().contains (keep) || dynamic_cast<juce::TextEditor*> (&c) != nullptr)
        return;
    if (auto* box = dynamic_cast<juce::ComboBox*> (&c))
    {
        const int selected = box->getSelectedId();
        auto& props = box->getProperties();
        const int first = props.getWithDefault (firstUser, 0), last = props.getWithDefault (lastUser, 0);
        const int count = box->getNumItems();
        for (int i = 0; i < count; ++i)
        {
            const int id = box->getItemId (i);
            if (id == 0 || (id >= first && id <= last)) continue;
            const auto old = box->getItemText (i);
            if (old.containsOnly ("0123456789 /.-")) continue;
            const auto value = display (c, juce::Identifier ("vlItem" + String (id)), old);
            if (value != old) box->changeItemText (id, value);
        }
        if (selected != 0 && box->getSelectedId() != selected)
            box->setSelectedId (selected, juce::dontSendNotification);
        const auto old = box->getTextWhenNothingSelected();
        const auto value = display (c, emptyKey, old);
        if (value != old) box->setTextWhenNothingSelected (value);
        return;
    }
    if (auto* button = dynamic_cast<juce::Button*> (&c))
    {
        const auto old = button->getButtonText();
        const auto value = display (c, textKey, old);
        if (value != old) button->setButtonText (value);
    }
    if (auto* label = dynamic_cast<juce::Label*> (&c); label && ! label->isEditable())
    {
        const auto old = label->getText();
        const auto value = display (c, textKey, old);
        if (value != old) label->setText (value, juce::dontSendNotification);
    }
    for (int i = c.getNumChildComponents(); --i >= 0;)
        if (auto* child = c.getChildComponent (i)) visit (*child, visibleOnly);
}

// Repopulated controls and newly opened panels live on the message thread.
struct Windows final : private juce::Timer, juce::DeletedAtShutdown
{
    static Windows*& instance()
    {
        static Windows* watcher = nullptr;
        return watcher;
    }
    ~Windows() override { stopTimer(); instance() = nullptr; }
    static void refresh (bool visibleOnly)
    {
        auto& desk = juce::Desktop::getInstance();
        for (int i = desk.getNumComponents(); --i >= 0;)
            if (auto* window = desk.getComponent (i))
            {
                visit (*window, visibleOnly);
                if (! visibleOnly) window->repaint();
            }
    }
    void start() { startTimer (350); }
    void timerCallback() override { refresh (true); }
};
}

bool english() noexcept { return inEnglish; }

void english (bool useEnglish)
{
    if (inEnglish.exchange (useEnglish) == useEnglish) return;
    if (! juce::MessageManager::getInstanceWithoutCreating()) return;
    if (changed) changed();
    if (useEnglish && Windows::instance() == nullptr)
    {
        Windows::instance() = new Windows;
        Windows::instance()->start();
    }
    else if (! useEnglish)
        delete Windows::instance();
    Windows::refresh (false);
}

String tr (const String& source)
{
    return inEnglish ? catalogue().toEnglish.translate (source, false) : source;
}

void onChange (std::function<void()> callback) { changed = std::move (callback); }
void keepText (juce::Component& c) { c.getProperties().set (keep, true); }
void keepItems (juce::ComboBox& c, int first, int last)
{
    c.getProperties().set (firstUser, first);
    c.getProperties().set (lastUser, last);
}
void translateTree (juce::Component& root) { if (inEnglish) visit (root, false); }
}
