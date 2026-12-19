#pragma once
#include <JuceHeader.h>

// En las pruebas automáticas no se abren ventanas: se elige una opción del menú directamente.
inline std::function<int (const juce::PopupMenu&)> orvMenuOverride;
inline void orvShowMenu (juce::PopupMenu& m, const juce::PopupMenu::Options& o, std::function<void (int)> cb)
{
    if (orvMenuOverride) { cb (orvMenuOverride (m)); return; }
    m.showMenuAsync (o, std::move (cb));
}
#include "PluginProcessor.h"
#include "UIComponents.h"
#include "ParticleUI.h"

// Dictado de macOS (voz → texto en el campo de comandos). En otros sistemas no hace nada.
void orvStartDictation();

//==============================================================================
// Página de un módulo: controles con la distribución del equipo original, dibujados con partículas.
class ModulePage : public juce::Component
{
public:
    ModulePage (OhRightVoxAudioProcessor& p, int id);
    void paint (juce::Graphics&) override;
    void updateMeters();

    juce::String title, sub, origin;
    int pageId;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    OhRightVoxAudioProcessor& proc;
    std::vector<std::unique_ptr<juce::Component>> comps;
    std::vector<std::unique_ptr<SA>> sas;
    std::vector<std::unique_ptr<BA>> bas;
    std::vector<std::pair<pui::PVu*, std::function<float()>>> vus;
    std::unique_ptr<orv::EqGraph> eq;
    std::unique_ptr<juce::Component> curveGraph;   // Pultec / TUBE-5
    std::vector<std::unique_ptr<juce::Component>> eqComps;
    std::vector<std::unique_ptr<SA>> eqSas;
    std::vector<std::unique_ptr<BA>> eqBas;
    std::function<void()> extraMeters;
    juce::String note;

    pui::PKnob& knob (const char* id, const juce::String& label, juce::StringArray scale, int x, int y, int w, int h, bool stepped = false, float a0 = -225.0f, float sweep = 270.0f);
    pui::PButton& toggle (const char* id, const juce::String& text, int x, int y, int w, int h);
    pui::PChoice& choice (const char* id, juce::StringArray labels, int x, int y, int w, int h, bool vertical = false);
    pui::PVu& vu (const juce::String& label, juce::StringArray scale, float maxDb, std::function<float()> src, int x, int y, int w, int h);
    void selectEqNode (int i);
    void build (int id);
};

//==============================================================================
// Lista de módulos (= orden de la cadena): clic = abrir, arrastrar = reordenar, punto = encender/apagar.
class ModuleList : public juce::Component
{
public:
    explicit ModuleList (OhRightVoxAudioProcessor& p) : proc (p) {}
    std::function<void (int)> onSelect;
    int selected = -1;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr int rowH = 24;
    static constexpr int fxIds[4] = { 20, 21, 22, 23 };
private:
    OhRightVoxAudioProcessor& proc;
    int dragFrom = -1, dragTo = -1;
    bool moved = false;
    juce::Array<int> dragChain;
    int rowAt (float y) const { return (int) std::floor ((y - 24.0f) / (float) rowH); }
    int fxRowY (int k, int chainN) const { return 24 + (chainN + 1) * rowH + 30 + k * 22; }
};

//==============================================================================
class OhRightVoxAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OhRightVoxAudioProcessorEditor (OhRightVoxAudioProcessor&);
    ~OhRightVoxAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void openPage (int id);
    void presetMenuResult (int r, const juce::StringArray& names);
    void runCommand (juce::String cmd);
    void showReply (const juce::String& s);
    juce::StringArray presetNames (juce::Array<bool>* isFactory = nullptr) const;
    void loadPresetByName (const juce::String& name);
    void stepPreset (int delta);
    void presetMenu();

    OhRightVoxAudioProcessor& proc;
    pui::Ring ring;
    ModuleList list;
    std::unique_ptr<ModulePage> page;
    std::unique_ptr<juce::Component> home;
    std::unique_ptr<juce::Component> matchPage;   // MI VOZ
    int currentPage = -1;

    pui::PButton talk { juce::String (juce::CharPointer_UTF8 ("[ ● HABLAR ]")) }, bypassBtn { "BYPASS" }, matchLvlBtn { "IGUALAR NIVEL" };
    juce::TextEditor cmd;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt, matchLvlAtt;
    juce::Rectangle<int> presetArea, prevArea, nextArea, logoArea, abArea[2], myVoiceArea, bigVoiceArea;

    juce::String reply, heard;
    float replyAlpha = 0.0f;
    bool listening = false;
    juce::int64 lastTyped = 0;
    juce::String lastText;
    float inLevel = -100.0f;
    float uiScale = 1.0f;
    bool sizeReady = false;   // ventana achicable: todo se dibuja en 1180x760 y se escala
    juce::Rectangle<int> scaled (juce::Rectangle<int> r) const { return r.toFloat().transformedBy (juce::AffineTransform::scale (uiScale)).getSmallestIntegerContainer(); }
    juce::Image noise;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OhRightVoxAudioProcessorEditor)
};
