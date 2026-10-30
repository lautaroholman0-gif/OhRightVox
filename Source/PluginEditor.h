#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UIComponents.h"

class OhRightVoxAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       public juce::TooltipClient,
                                       private juce::Timer
{
public:
    explicit OhRightVoxAudioProcessorEditor(OhRightVoxAudioProcessor&);
    juce::String getTooltip() override;
    ~OhRightVoxAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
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
    juce::ToggleButton bypassAll, deessWide;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> deessWideAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAllAttach;
    juce::ToggleButton sfxOn, deessSolo, gateBypass, vtOn, densOn, eqColor, c76On, laOn, deessOn, pultOn, delayOn, reverbOn, delaySync;
    juce::Slider inGain, output;
    juce::Slider gateThr, gateRel, gateAtk;
    juce::Slider eqFreq, eqGain, eqQ;
    juce::Slider c76In, c76Out, c76Atk, c76Rel;
    juce::Slider laGain, laPeak;
    juce::Slider delayTime, delayFeedback, delayMix;
    juce::Slider reverbSize, reverbDecay, reverbMix, delayDiv;
    juce::Slider sfxP2, sfxP3, sfxTone;
    juce::Slider sfxMix[7];
    juce::Slider delayLow, delayHigh, reverbLow, reverbHigh, delayDuck, reverbPre, reverbDuck;
    juce::Label reverbPreLabel, reverbDuckLabel;
    juce::TextButton delayTap { "TAP" };
    double lastTapMs = 0.0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbPreAttach, reverbDuckAttach;
    juce::Slider densAmt;
    orv::ChoiceButtons densSpeedB;
    juce::Slider vtLoCut, vtLoBoost, vtMid, vtHiBoost, vtHfQ, vtHiCut, vtIn;
    juce::Slider vtLoCutF, vtLoBoostF, vtMidF, vtHiBoostF, vtHiCutF;   // perillas de pasos (frecuencia)
    juce::Label vtLoCutLabel, vtLoBoostLabel, vtMidLabel, vtHiBoostLabel, vtHfQLabel, vtHiCutLabel, vtInLabel;
    juce::Label delayDuckLabel, densAmtLabel;
    juce::ToggleButton sfxBtn[7], sfxDry;
    juce::Slider deessAmount, deessFreq;
    juce::Slider pultLowBoost, pultLowAtten, pultHiBoost, pultHiBw, pultHiAtten;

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
    orv::VuMeter vu1176 { "GAIN REDUCTION" }, vuLA { "VU" };
    orv::ChoiceButtons ratioButtons, modeButtons;
    orv::RadioList delayTypeList, reverbTypeList;
    juce::Slider pultLowFreqS, pultHiFreqS, pultAttFreqS;   // selectores de frecuencia (perillas de pasos)
    juce::Label pultSecLabel[3];
    int pultSecY[3] = { 0, 0, 0 };
    juce::ComboBox presetBox, scaleBox;
    juce::TextButton licenseButton;
    void promptLicense();
    void updateLicenseButton();
    juce::TextButton presetPrev { "<" }, presetNext { ">" }, presetSave { "GUARDAR" }, presetDelete { "BORRAR" };
    std::vector<std::pair<juce::String, bool>> presetEntries;   // (nombre, es de fábrica)
    orv::StereoMeter inMeter { true }, outMeter { false };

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
