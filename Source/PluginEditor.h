#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UIComponents.h"
#include "AutoMixUI.h"

class OhRightVoxAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       public juce::TooltipClient,
                                       private juce::Timer
{
public:
    explicit OhRightVoxAudioProcessorEditor(OhRightVoxAudioProcessor&);
    juce::String getTooltip() override;
    ~OhRightVoxAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void paintCanvas(juce::Graphics&);
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob(juce::Slider&, juce::Label&, const juce::String& name, juce::Colour accent, bool silver = false);
    void setupFader(juce::Slider&);
    void setupPower(juce::ToggleButton&, juce::Colour accent);
    void selectEqNode(int index);
    void refreshModuleLook();
    void refreshPresetList();
    void syncPresetBox();
    int currentPresetIndex() const;
    void selectPresetIndex(int index);
    void promptSavePreset();
    void promptDeletePreset();

    OhRightVoxAudioProcessor& audioProcessor;
    orv::ORVLookAndFeel lnf;   // debe ir primero: se destruye al final

    bool eqBig = false;
    int wireTick = 0;
    bool barBypassed() const { return bypassAll.getToggleState(); }
    std::unique_ptr<orv::OrvTooltipWindow> tipWin;
    juce::TextButton tipsBtn { "?" };
    void setupTooltips();
    juce::TextButton eqExpand { "[ + ]" };
    juce::ToggleButton bypassAll, deessWide, hqBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> hqAttach;
    struct ResizeGrip : juce::Component
    {
        std::function<void(const juce::MouseEvent&, int)> onDrag;
        void paint(juce::Graphics& g) override
        {
            g.setColour(juce::Colour(0xff9061ff).withAlpha(isMouseOverOrDragging() ? 0.95f : 0.55f));
            for (int i = 0; i < 3; ++i) { const float o = 4.0f + 5.0f * (float) i; g.drawLine((float) getWidth() - o, (float) getHeight() - 2.0f, (float) getWidth() - 2.0f, (float) getHeight() - o, 1.6f); }
        }
        void mouseDown(const juce::MouseEvent& e) override { onDrag(e, 0); }
        void mouseDrag(const juce::MouseEvent& e) override { onDrag(e, 1); }
        void mouseUp(const juce::MouseEvent& e) override { onDrag(e, 2); }
    } grip;
    float gripStartScale = 1.0f, gripStartW = 1.0f, curScale = 0.82f;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> deessWideAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAllAttach;
    juce::ToggleButton sslOn;
    orv::OrvSlider sslThr, sslMakeup, sslMix;
    juce::Label sslThrLabel, sslMakeupLabel, sslMixLabel, sslRatioLabel, sslAtkLabel, sslRelLabel;
    orv::ChoiceButtons sslRatioB, sslAtkB, sslRelB;
    orv::VuMeter vuSSL { "GAIN REDUCTION" };
    float grSSLShown = 0.0f;
    juce::Rectangle<int> sslRect;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sslThrA, sslMakeupA, sslMixA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> sslOnA;
    juce::ToggleButton sfxOn, deessSolo, gateBypass, vtOn, densOn, eqColor, c76On, laOn, deessOn, pultOn, delayOn, reverbOn, delaySync;
    orv::OrvSlider inGain, output;
    orv::OrvSlider gateThr, gateRel, gateAtk;
    orv::OrvSlider eqFreq, eqGain, eqQ;
    orv::OrvSlider c76In, c76Out, c76Atk, c76Rel;
    orv::OrvSlider laGain, laPeak;
    orv::OrvSlider delayTime, delayFeedback, delayMix;
    orv::OrvSlider reverbSize, reverbDecay, reverbMix, delayDiv;
    orv::OrvSlider sfxP2, sfxP3, sfxTone;
    orv::OrvSlider sfxMix[7];
    orv::OrvSlider delayLow, delayHigh, reverbLow, reverbHigh, delayDuck, reverbPre, reverbDuck;
    juce::Label reverbPreLabel, reverbDuckLabel;
    juce::TextButton delayTap { "TAP" };
    double lastTapMs = 0.0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbPreAttach, reverbDuckAttach;
    orv::OrvSlider densAmt;
    orv::OrvSlider dx[10];   // DENSITY extra: depth, up, down, thr, lowG, midG, highG, xLo, xHi, out
    juce::Label dxL[10];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> dxA[10];
    orv::ChoiceButtons densSpeedB;
    orv::OrvSlider vtLoCut, vtLoBoost, vtMid, vtHiBoost, vtHfQ, vtHiCut, vtIn;
    orv::OrvSlider vtLoCutF, vtLoBoostF, vtMidF, vtHiBoostF, vtHiCutF;   // perillas de pasos (frecuencia)
    juce::Label vtLoCutLabel, vtLoBoostLabel, vtMidLabel, vtHiBoostLabel, vtHfQLabel, vtHiCutLabel, vtInLabel;
    juce::Label delayDuckLabel, densAmtLabel;
    juce::ToggleButton sfxBtn[7], sfxDry;
    orv::OrvSlider deessAmount, deessFreq;
    orv::OrvSlider pultLowBoost, pultLowAtten, pultHiBoost, pultHiBw, pultHiAtten;

    juce::Label inGainLabel, outputLabel, gateThrLabel, gateRelLabel, gateAtkLabel,
                eqFreqLabel, eqGainLabel, eqQLabel, c76InLabel, c76OutLabel, c76AtkLabel, c76RelLabel,
                ratioLabel, laGainLabel, laPeakLabel, delayTimeLabel, delayFeedbackLabel, delayMixLabel,
                reverbSizeLabel, reverbDecayLabel, reverbMixLabel,
                deessAmountLabel, deessFreqLabel, delayDivLabel, sfxP2Label, sfxP3Label, sfxToneLabel, delayLowLabel, delayHighLabel, reverbLowLabel, reverbHighLabel,
                pultLowBoostLabel, pultLowAttenLabel, pultHiBoostLabel, pultHiBwLabel, pultHiAttenLabel;

    orv::EqGraph eqGraph;
    orv::GateGraph gateGraph;
    orv::DeessGraph deessGraph;
    orv::PultecGraph pultGraph;
    orv::VuMeter vu1176 { "GAIN REDUCTION" }, vuLA { "GAIN REDUCTION" };
    orv::ChoiceButtons ratioButtons, modeButtons, hpfSlopeB, lpfSlopeB, eqTypeB;
    orv::RadioList delayTypeList, reverbTypeList;
    orv::OrvSlider pultLowFreqS, pultHiFreqS, pultAttFreqS;   // selectores de frecuencia (perillas de pasos)
    juce::Label pultSecLabel[3];
    int pultSecY[3] = { 0, 0, 0 };
    juce::ComboBox presetBox, scaleBox;
    juce::TextButton licenseButton;
    void promptLicense();
    void updateLicenseButton();
    juce::TextButton presetPrev { "<" }, presetNext { ">" }, presetSave { "GUARDAR" }, presetDelete { "BORRAR" };
    std::vector<std::pair<juce::String, bool>> presetEntries;   // (nombre, es de fábrica)
    orv::StereoMeter inMeter { true }, outMeter { false };

    // pestañas: "view" recorta el módulo elegido y "canvas" tiene todos los módulos en su tamaño original (se amplía con una transformación)
    struct CanvasC : juce::Component
    {
        std::function<void(juce::Graphics&)> onPaint;
        void paint(juce::Graphics& g) override { if (onPaint) onPaint(g); }
    };
    juce::Component view;
    CanvasC canvas;
    orv::TabStrip tabs;
    std::unique_ptr<orv::AutoMixPage> autoPage;
    int curTab = 0;
    juce::Rectangle<int> contentArea { 120, 100, 1548, 692 }, infoCard, densBars;
    void setTab(int);
    void layoutStage();
    juce::Rectangle<int> tabModuleRect(int) const;

    juce::Rectangle<int> sfxRect, inputRect, gateRect, eqRect, deessRect, fetRect, vtRect, densRect, optoRect, delayRect, reverbRect, pultRect, outputRect;
    float inShown[2] = { -100.0f, -100.0f }, outShown[2] = { -100.0f, -100.0f };
    float gr76Shown = 0.0f, grLAShown = 0.0f, grDeessShown = 0.0f;
    int selectedNode = -1;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<ButtonAttachment> sfxBtnAttach[7], sfxDryAttach;
    std::unique_ptr<SliderAttachment> sfxMixAttach[7];
    std::unique_ptr<ButtonAttachment> densOnAttach, eqColorAttach, vtOnAttach;
    std::unique_ptr<SliderAttachment> vtLoCutAttach, vtLoBoostAttach, vtMidAttach, vtHiBoostAttach, vtHfQAttach, vtHiCutAttach, vtInAttach,
        vtLoCutFAttach, vtLoBoostFAttach, vtMidFAttach, vtHiBoostFAttach, vtHiCutFAttach;
    std::unique_ptr<SliderAttachment> delayDuckAttach, densAmtAttach;
    std::unique_ptr<ButtonAttachment> gateBypassAttach, c76OnAttach, laOnAttach, deessOnAttach, pultOnAttach, sfxOnAttach, delayOnAttach, reverbOnAttach, delaySyncAttach;
    std::unique_ptr<SliderAttachment> inGainAttach, outputAttach, gateThrAttach, gateRelAttach, gateAtkAttach,
        eqFreqAttach, eqGainAttach, eqQAttach, c76InAttach, c76OutAttach, c76AtkAttach, c76RelAttach,
        laGainAttach, laPeakAttach, delayTimeAttach, delayFeedbackAttach, delayMixAttach,
        reverbSizeAttach, reverbDecayAttach, reverbMixAttach, deessAmountAttach, deessFreqAttach, sfxP2Attach, sfxP3Attach, sfxToneAttach, delayDivAttach, delayLowAttach, delayHighAttach, reverbLowAttach, reverbHighAttach,
        pultLowFreqAttach, pultHiFreqAttach, pultAttFreqAttach, pultLowBoostAttach, pultLowAttenAttach, pultHiBoostAttach, pultHiBwAttach, pultHiAttenAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OhRightVoxAudioProcessorEditor)

    // textura animada de la barra superior
    std::vector<juce::Image> barFrames;
    int barFrame = 0, barTick = 0;
    bool barAnim = true;
    void loadBarFrames();
    void mouseDoubleClick(const juce::MouseEvent&) override;
};
