#pragma once
#include "SettingsStore.h"
#include "Language.h"
#include "VmpPort.h"
class VmpPanel final : public juce::Component, private juce::Timer {
  AppSettings &config;
  vm::Settings &engine;
  VmpPort &port;
  std::function<bool()> dryLocked;
  juce::ToggleButton on{"VioLogic VMP aktivieren"},
      context{"Kontext und Ausdruck senden"},
      dry{"Direktsignal bei ausgeschaltetem Harmonizer"};
  juce::TextButton check{"Testimpuls"};
  juce::Label title, info, route, state, hint;
  void updateDry() {
    const bool locked = dryLocked();
    dry.setEnabled(!locked);
    dry.setToggleState(!locked && config.dryThrough, juce::dontSendNotification);
    hint.setText(juce::String::fromUTF8(
        config.buses.enabled ? (lang::english() ? "Monitor via Solo Dry under Settings > Audio." : "Direktsignal im Menü Einstellungen > Audio über Solo Dry zuweisen.") :
        locked ? "BlackHole ist als Ausgang gewählt. Der Direktmonitor ist "
                 "gesperrt. Die trockene Geige nur in MainStage abhören."
               : "Nur für diese Sitzung. Ausgang unter Einstellungen > Audio wählen. "
                 "Vor dem Einschalten Rückwege schließen und direktes "
                 "Monitoring am Interface abschalten."),
        juce::dontSendNotification);
  }
  void timerCallback() override {
    if (!isShowing())
      return;
    using namespace juce;
    on.setToggleState(config.vmp, dontSendNotification);
    updateDry();
    context.setToggleState(config.vmpContext, dontSendNotification);
    context.setEnabled(vmp::configured().valid());
    check.setEnabled(port.status == 1);
    String channel = engine.mpe ? juce::String::fromUTF8("MPE 2–16   /   ±48")
                                : ("Kanal " + String(engine.midiChannel) +
                                   juce::String::fromUTF8("   /   ±") +
                                   String(engine.bendRangeSemis, 1));
    if (engine.lowerZone())
      channel = engine.mpeTimbre ? "MPE Lower Zone + CC74" : "MPE Lower Zone";
    if (!engine.midiMain)
      channel = "Hauptstimme aus";
    else if (!engine.mpe && engine.triad &&
             engine.midiChannel == engine.triadChannel)
      channel = juce::String::fromUTF8("Gesperrt – getrennte Kanäle wählen");
    route.setText(juce::String::fromUTF8("Melodie    ·    ") + channel,
                  dontSendNotification);
    state.setText(
        String(port.status == 1 ? "Port offen"
               : port.status < 0
                   ? juce::String::fromUTF8("Portfehler – neuer Versuch")
                   : "Port geschlossen") +
            "    /    " + String(port.packets.load()) + " gesendet    /    " +
            String(port.drops.load()) + " verworfen",
        dontSendNotification);
  }

public:
  VmpPanel(AppSettings &s, VmpPort &p, std::function<void()> changed,
           std::function<bool()> locked)
      : config(s), engine(s.engine), port(p), dryLocked(std::move(locked)) {
    for (juce::Component *c : std::initializer_list<juce::Component *>{
             &on, &context, &dry, &check, &info, &route, &state, &title, &hint})
      addAndMakeVisible(c);
    title.setText("VioLogic VMP    /    1.0", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(23.f).withStyle("Bold")));
    info.setText(
        vmp::configured().valid()
            ? juce::String::fromUTF8(
                  "Nur diesen Port als Melodiequelle verbinden. Kanäle im "
                  "Hauptfenster einstellen.")
            : juce::String::fromUTF8(
                  "Standard-MIDI verfügbar. SysEx benötigt eine "
                  "Hersteller-ID. Nur einen Melodieport verbinden."),
        juce::dontSendNotification);
    updateDry();
    on.onClick = [this, changed] {
      config.vmp = on.getToggleState();
      changed();
    };
    context.onClick = [this, changed] {
      config.vmpContext = context.getToggleState();
      changed();
    };
    dry.onClick = [this, changed] {
      config.dryThrough = !dryLocked() && dry.getToggleState();
      changed();
      updateDry();
    };
    check.onClick = [this] { port.signal(); };
    startTimerHz(4);
  }
  void resized() override {
    auto r = getLocalBounds().reduced(26);
    title.setBounds(r.removeFromTop(48));
    info.setBounds(r.removeFromTop(66));
    auto row = r.removeFromTop(36);
    check.setBounds(row.removeFromRight(126));
    on.setBounds(row);
    route.setBounds(r.removeFromTop(42));
    context.setBounds(r.removeFromTop(36));
    state.setBounds(r.removeFromTop(44));
    r.removeFromTop(32);
    dry.setBounds(r.removeFromTop(40));
    hint.setBounds(r.removeFromTop(84));
  }
};
