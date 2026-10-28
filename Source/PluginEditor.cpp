#include "PluginEditor.h"

using namespace orv;

namespace
{
    using ToText = std::function<juce::String(double)>;
    using FromText = std::function<double(const juce::String&)>;

    void fmt(juce::Slider& s, ToText toText, FromText fromText)
    {
        s.textFromValueFunction = std::move(toText);
        s.valueFromTextFunction = std::move(fromText);
        s.updateText();
    }
    const FromText plain = [](const juce::String& t) { return t.getDoubleValue(); };
    const FromText percent = [](const juce::String& t) { return t.getDoubleValue() / 100.0; };
    const FromText freqText = [](const juce::String& t) {
        auto v = t.trim().getDoubleValue();
        return t.containsIgnoreCase("k") ? v * 1000.0 : v;
    };
    const ToText dB1 = [](double v) { return juce::String(v, 1) + " dB"; };
    const ToText pct = [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + " %"; };
    const ToText ms0 = [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; };
}

OhRightVoxAudioProcessorEditor::OhRightVoxAudioProcessorEditor(OhRightVoxAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p),
      eqGraph(p), gateGraph(p), deessGraph(p), pultGraph(p),
      ratioButtons(p, "c76Ratio", juce::StringArray { "4", "8", "12", "20", "ALL" }, col::teal),
      modeButtons(p, "laMode", juce::StringArray { "COMPRESS", "LIMIT" }, col::teal, true),
      delayTypeList(p, "delayType", juce::StringArray { "Tape", "Analog", "Digital", "Ping-Pong" }, col::teal),
      reverbTypeList(p, "reverbType", juce::StringArray { "Plate", "Hall", "Room", "Ambience" }, col::magenta),
      pultLowFreqButtons(p, "pultLowFreq", juce::StringArray { "20", "30", "60", "100" }, col::amber, false, 11.0f),
      pultHiFreqButtons(p, "pultHiFreq", juce::StringArray { "3k", "4k", "5k", "8k", "10k", "12k", "16k" }, col::amber, false, 10.0f),
      pultAttFreqButtons(p, "pultAttFreq", juce::StringArray { "5k", "10k", "20k" }, col::amber, false, 11.0f),
      vtLoCutFB(p, "vtLoCutF", juce::StringArray { "30", "40", "100", "400" }, col::coral, false, 10.0f),
      vtLoBoostFB(p, "vtLoBoostF", juce::StringArray { "20", "40", "60", "100", "140" }, col::coral, false, 10.0f),
      vtMidFB(p, "vtMidF", juce::StringArray { "200", "300", "400", "500", "600", "700", "1.5k", "3k" }, col::coral, false, 8.5f),
      vtHiBoostFB(p, "vtHiBoostF", juce::StringArray { "4k", "5k", "8k", "10k", "12k", "16k" }, col::coral, false, 10.0f),
      vtHiCutFB(p, "vtHiCutF", juce::StringArray { "1.7k", "4k", "10k", "28k" }, col::coral, false, 10.0f)
{
    setLookAndFeel(&lnf);

    setupPower(c76On, col::teal);
    setupPower(densOn, col::magenta);
    setupPower(vtOn, col::coral);
    setupPower(laOn, col::teal);
    setupPower(deessOn, col::amber);
    setupPower(pultOn, col::amber);
    setupPower(delayOn, col::teal);
    setupPower(sfxOn, col::coral);
    setupPower(reverbOn, col::magenta);
    deessSolo.setButtonText("SOLO");
    deessSolo.setColour(juce::ToggleButton::tickColourId, col::amber);
    deessSolo.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    deessSolo.onClick = [this] { audioProcessor.deessListen = deessSolo.getToggleState(); };
    addAndMakeVisible(deessSolo);
    delaySync.setButtonText("SYNC");
    delaySync.setColour(juce::ToggleButton::tickColourId, col::teal);
    delaySync.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(delaySync);
    gateBypass.setButtonText("Bypass");
    eqColor.setButtonText("COLOR");
    eqColor.setColour(juce::ToggleButton::tickColourId, col::teal);
    eqColor.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(eqColor);
    gateBypass.setColour(juce::ToggleButton::tickColourId, col::amber);
    gateBypass.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(gateBypass);

    setupFader(inGain);
    setupFader(output);
    for (auto* l : { &inGainLabel, &outputLabel })
    {
        l->setJustificationType(juce::Justification::centred);
        l->setFont(font(12.0f, true));
        l->setColour(juce::Label::textColourId, col::dim);
        addAndMakeVisible(*l);
    }
    inGainLabel.setText("INPUT GAIN", juce::dontSendNotification);
    outputLabel.setText("OUTPUT TRIM", juce::dontSendNotification);

    setupKnob(gateThr, gateThrLabel, "THRESHOLD", col::teal);
    setupKnob(gateRel, gateRelLabel, "RELEASE", col::teal);
    setupKnob(gateAtk, gateAtkLabel, "ATTACK", col::teal);
    setupKnob(eqFreq, eqFreqLabel, "FREQUENCY", col::teal);
    setupKnob(eqGain, eqGainLabel, "GAIN", col::teal);
    setupKnob(eqQ, eqQLabel, "Q", col::teal);
    setupKnob(c76In, c76InLabel, "Input", col::teal);
    setupKnob(c76Out, c76OutLabel, "Output", col::teal);
    setupKnob(c76Atk, c76AtkLabel, "Attack", col::teal);
    setupKnob(c76Rel, c76RelLabel, "Release", col::teal);
    setupKnob(laGain, laGainLabel, "GAIN", col::teal, true);
    setupKnob(laPeak, laPeakLabel, "PEAK REDUCTION", col::teal, true);
    setupKnob(delayTime, delayTimeLabel, "TIME", col::teal);
    setupKnob(sfxP2, sfxP2Label, "WIDTH", col::coral);
    setupKnob(sfxP3, sfxP3Label, "MOTION", col::coral);
    setupKnob(sfxTone, sfxToneLabel, "TONE", col::coral);
    setupKnob(delayLow, delayLowLabel, "LOW CUT", col::teal);
    setupKnob(delayDuck, delayDuckLabel, "DUCK", col::teal);
    setupKnob(vtLoCut, vtLoCutLabel, "LOW CUT", col::coral);
    setupKnob(vtLoBoost, vtLoBoostLabel, "LOW BOOST", col::coral);
    setupKnob(vtMid, vtMidLabel, "MID CUT", col::coral);
    setupKnob(vtHiBoost, vtHiBoostLabel, "HIGH BOOST", col::coral);
    setupKnob(vtHfQ, vtHfQLabel, "HF Q", col::coral);
    setupKnob(vtHiCut, vtHiCutLabel, "HIGH CUT", col::coral);
    setupKnob(vtIn, vtInLabel, "INPUT LEVEL", col::coral);
    for (auto* b : { &vtLoCutFB, &vtLoBoostFB, &vtMidFB, &vtHiBoostFB, &vtHiCutFB }) addAndMakeVisible(*b);
    setupKnob(densDepth, densDepthLabel, "DEPTH", col::magenta);
    setupKnob(densTime, densTimeLabel, "TIME", col::magenta);
    setupKnob(densMix, densMixLabel, "MIX", col::magenta);
    setupKnob(delayHigh, delayHighLabel, "HIGH CUT", col::teal);
    setupKnob(reverbLow, reverbLowLabel, "LOW CUT", col::magenta);
    setupKnob(reverbHigh, reverbHighLabel, "HIGH CUT", col::magenta);
    for (auto* k : { &delayLow, &delayHigh, &reverbLow, &reverbHigh, &delayDuck })
        k->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 62, 20);
    {
        static const char* names[7] = { "DOUBLE", "CHORUS", "WIDE", "SLAP", "LO-FI", "RADIO", "TAPE" };
        static const char* ids[7] = { "sfxDouble", "sfxChorus", "sfxWide", "sfxSlap", "sfxLofi", "sfxRadio", "sfxTape" };
        for (int i = 0; i < 7; ++i)
        {
            sfxBtn[i].setButtonText(names[i]);
            sfxBtn[i].setColour(juce::ToggleButton::tickColourId, col::coral);
            sfxBtn[i].setMouseCursor(juce::MouseCursor::PointingHandCursor);
            addAndMakeVisible(sfxBtn[i]);
            sfxBtnAttach[i] = std::make_unique<ButtonAttachment>(p.parameters, ids[i], sfxBtn[i]);

            sfxMix[i].setSliderStyle(juce::Slider::LinearBar);
            sfxMix[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            sfxMix[i].setColour(juce::Slider::trackColourId, col::coral);
            sfxMix[i].setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
            addAndMakeVisible(sfxMix[i]);
            sfxMixAttach[i] = std::make_unique<SliderAttachment>(p.parameters, juce::String(ids[i]) + "Mix", sfxMix[i]);
        }
        sfxDry.setButtonText("ORIGINAL");
        sfxDry.setColour(juce::ToggleButton::tickColourId, col::coral);
        sfxDry.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible(sfxDry);
        sfxDryAttach = std::make_unique<ButtonAttachment>(p.parameters, "sfxDry", sfxDry);
    }
    for (auto* k : { &sfxP2, &sfxP3, &sfxTone, &gateThr, &gateRel, &gateAtk })
        k->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 22);
    setupKnob(delayDiv, delayDivLabel, "NOTE", col::teal);
    setupKnob(delayFeedback, delayFeedbackLabel, "FEEDBACK", col::teal);
    setupKnob(delayMix, delayMixLabel, "MIX", col::teal);
    setupKnob(reverbSize, reverbSizeLabel, "SIZE", col::magenta);
    setupKnob(reverbDecay, reverbDecayLabel, "DECAY", col::magenta);
    setupKnob(reverbMix, reverbMixLabel, "MIX", col::magenta);
    setupKnob(deessAmount, deessAmountLabel, "AMOUNT", col::amber);
    setupKnob(deessFreq, deessFreqLabel, "FREQUENCY", col::amber);
    setupKnob(pultLowBoost, pultLowBoostLabel, "BOOST", col::amber);
    setupKnob(pultLowAtten, pultLowAttenLabel, "ATTEN", col::amber);
    setupKnob(pultHiBoost, pultHiBoostLabel, "BOOST", col::amber);
    setupKnob(pultHiBw, pultHiBwLabel, "BANDWIDTH", col::amber);
    setupKnob(pultHiAtten, pultHiAttenLabel, "ATTEN", col::amber);

    ratioLabel.setText("RATIO", juce::dontSendNotification);
    ratioLabel.setJustificationType(juce::Justification::centred);
    ratioLabel.setFont(font(11.0f, true));
    ratioLabel.setColour(juce::Label::textColourId, col::dim);
    addAndMakeVisible(ratioLabel);

    addAndMakeVisible(eqGraph);
    addAndMakeVisible(gateGraph);
    addAndMakeVisible(vu1176);
    addAndMakeVisible(vuLA);
    addAndMakeVisible(ratioButtons);
    addAndMakeVisible(modeButtons);
    addAndMakeVisible(delayTypeList);
    addAndMakeVisible(reverbTypeList);
    addAndMakeVisible(deessGraph);
    addAndMakeVisible(pultGraph);
    addAndMakeVisible(pultLowFreqButtons);
    addAndMakeVisible(pultHiFreqButtons);
    addAndMakeVisible(pultAttFreqButtons);
    addAndMakeVisible(inMeter);
    addAndMakeVisible(outMeter);

    auto& st = audioProcessor.parameters;
    gateBypassAttach = std::make_unique<ButtonAttachment>(st, "gateBypass", gateBypass);
    c76OnAttach = std::make_unique<ButtonAttachment>(st, "c76On", c76On);
    laOnAttach = std::make_unique<ButtonAttachment>(st, "laOn", laOn);
    deessOnAttach = std::make_unique<ButtonAttachment>(st, "deessOn", deessOn);
    delayOnAttach = std::make_unique<ButtonAttachment>(st, "delayOn", delayOn);
    sfxOnAttach = std::make_unique<ButtonAttachment>(st, "sfxOn", sfxOn);
    reverbOnAttach = std::make_unique<ButtonAttachment>(st, "reverbOn", reverbOn);
    delaySyncAttach = std::make_unique<ButtonAttachment>(st, "delaySync", delaySync);
    pultOnAttach = std::make_unique<ButtonAttachment>(st, "pultOn", pultOn);
    densOnAttach = std::make_unique<ButtonAttachment>(st, "densOn", densOn);
    vtOnAttach = std::make_unique<ButtonAttachment>(st, "vtOn", vtOn);
    eqColorAttach = std::make_unique<ButtonAttachment>(st, "eqColor", eqColor);
    auto att = [&st](const char* id, juce::Slider& s) { return std::make_unique<SliderAttachment>(st, id, s); };
    vtLoCutAttach = att("vtLoCut", vtLoCut);
    vtLoBoostAttach = att("vtLoBoost", vtLoBoost);
    vtMidAttach = att("vtMid", vtMid);
    vtHiBoostAttach = att("vtHiBoost", vtHiBoost);
    vtHfQAttach = att("vtHfQ", vtHfQ);
    vtHiCutAttach = att("vtHiCut", vtHiCut);
    vtInAttach = att("vtIn", vtIn);
    delayDuckAttach = att("delayDuck", delayDuck);
    densDepthAttach = att("densDepth", densDepth);
    densTimeAttach = att("densTime", densTime);
    densMixAttach = att("densMix", densMix);
    inGainAttach = att("inGain", inGain);
    outputAttach = att("output", output);
    gateThrAttach = att("gateThr", gateThr);
    gateRelAttach = att("gateRel", gateRel);
    gateAtkAttach = att("gateAtk", gateAtk);
    c76InAttach = att("c76In", c76In);
    c76OutAttach = att("c76Out", c76Out);
    c76AtkAttach = att("c76Atk", c76Atk);
    c76RelAttach = att("c76Rel", c76Rel);
    laGainAttach = att("laGain", laGain);
    laPeakAttach = att("laPeak", laPeak);
    delayTimeAttach = att("delayTime", delayTime);
    delayDivAttach = att("delayDiv", delayDiv);
    delayFeedbackAttach = att("delayFeedback", delayFeedback);
    delayMixAttach = att("delayMix", delayMix);
    reverbSizeAttach = att("reverbSize", reverbSize);
    reverbDecayAttach = att("reverbDecay", reverbDecay);
    reverbMixAttach = att("reverbMix", reverbMix);
    deessAmountAttach = att("deessAmount", deessAmount);
    sfxP2Attach = att("sfxP2", sfxP2);
    sfxP3Attach = att("sfxP3", sfxP3);
    sfxToneAttach = att("sfxTone", sfxTone);
    delayLowAttach = att("delayLow", delayLow);
    delayHighAttach = att("delayHigh", delayHigh);
    reverbLowAttach = att("reverbLow", reverbLow);
    reverbHighAttach = att("reverbHigh", reverbHigh);
    deessFreqAttach = att("deessFreq", deessFreq);
    pultLowBoostAttach = att("pultLowBoost", pultLowBoost);
    pultLowAttenAttach = att("pultLowAtten", pultLowAtten);
    pultHiBoostAttach = att("pultHiBoost", pultHiBoost);
    pultHiBwAttach = att("pultHiBw", pultHiBw);
    pultHiAttenAttach = att("pultHiAtten", pultHiAtten);

    // textos de los valores (después de los attachments, que si no los pisan)
    for (auto* k : { &vtLoCut, &vtMid, &vtHiCut })
        fmt(*k, [](double v) { return (v < 0.05 ? juce::String() : juce::String("-")) + juce::String(v, 1) + " dB"; }, plain);
    for (auto* k : { &vtLoBoost, &vtHiBoost })
        fmt(*k, [](double v) { return (v < 0.05 ? juce::String() : juce::String("+")) + juce::String(v, 1) + " dB"; }, plain);
    fmt(vtHfQ, [](double v) { return juce::String(v, 2); }, plain);
    fmt(vtIn, [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; }, plain);
    for (auto* k : { &delayDuck, &densDepth, &densTime, &densMix })
        fmt(*k, [](double v) { return juce::String(juce::roundToInt(v)) + " %"; }, plain);
    fmt(inGain, dB1, plain);
    fmt(output, dB1, plain);
    fmt(gateThr, [](double v) { return juce::String(juce::roundToInt(v)) + " dB"; }, plain);
    fmt(gateRel, ms0, plain);
    fmt(gateAtk, [](double v) { return juce::String(v, 1) + " ms"; }, plain);
    fmt(c76In, [](double v) { return juce::String(juce::roundToInt(v)) + " %"; }, plain);
    fmt(c76Out, dB1, plain);
    fmt(c76Atk, [](double v) { return juce::String(v, 2) + " ms"; }, plain);
    fmt(c76Rel, ms0, plain);
    fmt(laGain, [](double v) { return juce::String(juce::roundToInt(v)); }, plain);
    fmt(laPeak, [](double v) { return juce::String(juce::roundToInt(v)); }, plain);
    fmt(delayTime, ms0, plain);
    {
        static const juce::StringArray notes { "1/1", "1/2", "1/2 D", "1/2 T", "1/4", "1/4 D", "1/4 T", "1/8", "1/8 D", "1/8 T", "1/16", "1/16 D", "1/16 T", "1/32" };
        fmt(delayDiv, [](double v) { return notes[juce::jlimit(0, notes.size() - 1, juce::roundToInt(v))]; },
            [](const juce::String& t) { return (double) juce::jmax(0, notes.indexOf(t.trim().toUpperCase())); });
    }
    fmt(delayFeedback, pct, percent);
    fmt(delayMix, pct, percent);
    fmt(reverbSize, pct, percent);
    fmt(reverbDecay, pct, percent);
    fmt(reverbMix, pct, percent);
    for (auto& m : sfxMix) fmt(m, pct, percent);
    fmt(sfxP2, pct, percent);
    fmt(sfxP3, pct, percent);
    fmt(sfxTone, pct, percent);
    for (auto* k : { &delayLow, &delayHigh, &reverbLow, &reverbHigh })
        fmt(*k, [](double v) { return formatFreq((float) v); }, freqText);
    auto whole = [](double v) { return juce::String(juce::roundToInt(v)) + " %"; };
    fmt(deessAmount, whole, plain);
    fmt(deessFreq, [](double v) { return formatFreq((float) v); }, freqText);
    auto one = [](double v) { return juce::String(v, 1); };
    fmt(pultLowBoost, one, plain);
    fmt(pultLowAtten, one, plain);
    fmt(pultHiBoost, one, plain);
    fmt(pultHiBw, one, plain);
    fmt(pultHiAtten, one, plain);

    // los tres controles del EQ siguen al punto elegido en el gráfico
    eqGraph.onSelect = [this](int i) { selectEqNode(i); };
    selectEqNode(2);

    for (auto* b : { &gateBypass, &vtOn, &densOn, &c76On, &laOn, &deessOn, &pultOn, &delayOn, &reverbOn, &delaySync, &sfxOn })
        b->onClick = [this] { refreshModuleLook(); repaint(); };

    // barra de presets
    presetBox.setColour(juce::ComboBox::backgroundColourId, col::well);
    presetBox.setColour(juce::ComboBox::textColourId, col::text);
    presetBox.setColour(juce::ComboBox::outlineColourId, col::border);
    presetBox.setColour(juce::ComboBox::arrowColourId, col::teal);
    presetBox.setJustificationType(juce::Justification::centredLeft);
    presetBox.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    presetBox.onChange = [this] { const int id = presetBox.getSelectedId(); if (id > 0) selectPresetIndex(id - 1); };
    addAndMakeVisible(presetBox);
    for (auto* b : { &presetPrev, &presetNext, &presetSave, &presetDelete })
    {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible(*b);
    }
    presetPrev.onClick = [this] { const int n = (int) presetEntries.size(); if (n > 0) selectPresetIndex((currentPresetIndex() - 1 + n) % n); };
    presetNext.onClick = [this] { const int n = (int) presetEntries.size(); if (n > 0) selectPresetIndex((currentPresetIndex() + 1) % n); };
    presetSave.onClick = [this] { promptSavePreset(); };
    presetDelete.onClick = [this] { promptDeletePreset(); };
    refreshPresetList();

    // tamaño de la ventana (se recuerda entre sesiones)
    static const float scales[5] = { 1.0f, 0.9f, 0.8f, 0.7f, 0.6f };
    {
        for (int i = 0; i < 5; ++i)
            scaleBox.addItem("SIZE " + juce::String(juce::roundToInt(scales[i] * 100.0f)) + " %", i + 1);
        scaleBox.setColour(juce::ComboBox::backgroundColourId, col::well);
        scaleBox.setColour(juce::ComboBox::textColourId, col::text);
        scaleBox.setColour(juce::ComboBox::outlineColourId, col::border);
        scaleBox.setColour(juce::ComboBox::arrowColourId, col::teal);
        scaleBox.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        const auto scaleFile = audioProcessor.presetFolder().getParentDirectory().getChildFile("ui_scale.txt");
        int sel = 1;
        {
            // primera vez: elegir el tamaño más grande que entre en la pantalla
            const auto* disp = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            if (disp != nullptr)
                for (int i = 0; i < 5; ++i)
                {
                    sel = i + 1;
                    if (1844.0f * scales[i] <= (float) disp->userArea.getWidth() - 40.0f) break;
                }
        }
        if (scaleFile.existsAsFile())
        {
            const float saved = scaleFile.loadFileAsString().trim().getFloatValue();
            for (int i = 0; i < 5; ++i) if (std::abs(scales[i] - saved) < 0.01f) sel = i + 1;
        }
        scaleBox.setSelectedId(sel, juce::dontSendNotification);
        scaleBox.onChange = [this, scaleFile] {
            const float sc = scales[juce::jlimit(0, 4, scaleBox.getSelectedId() - 1)];
            scaleFile.getParentDirectory().createDirectory();
            scaleFile.replaceWithText(juce::String(sc));
            setScaleFactor(sc);
        };
        addAndMakeVisible(scaleBox);
    }

    // licencia (Gumroad): el boton solo aparece si el producto esta configurado en License.h
    licenseButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    licenseButton.onClick = [this] { promptLicense(); };
    addChildComponent(licenseButton);
    licenseButton.setVisible(audioProcessor.licensing.isEnabled());
    updateLicenseButton();

    refreshModuleLook();
    setSize(1844, 732);
    setScaleFactor(scales[juce::jlimit(0, 4, scaleBox.getSelectedId() - 1)]);
    startTimerHz(30);
}

OhRightVoxAudioProcessorEditor::~OhRightVoxAudioProcessorEditor()
{
    audioProcessor.deessListen = false;
    audioProcessor.eqSolo = -1;
    setLookAndFeel(nullptr);
}

void OhRightVoxAudioProcessorEditor::setupPower(juce::ToggleButton& b, juce::Colour accent)
{
    b.setButtonText({});
    b.setColour(juce::ToggleButton::tickColourId, accent);
    b.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(b);
}

void OhRightVoxAudioProcessorEditor::setupFader(juce::Slider& s)
{
    s.setSliderStyle(juce::Slider::LinearVertical);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 76, 22);
    s.setColour(juce::Slider::textBoxTextColourId, col::text);
    s.setColour(juce::Slider::textBoxOutlineColourId, col::border);
    s.setColour(juce::Slider::textBoxBackgroundColourId, col::well);
    s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(s);
}

void OhRightVoxAudioProcessorEditor::setupKnob(juce::Slider& s, juce::Label& l, const juce::String& name,
                                               juce::Colour accent, bool silver)
{
    l.setText(name, juce::dontSendNotification);
    l.setJustificationType(juce::Justification::centred);
    l.setFont(font(silver ? 12.0f : 11.5f, true));
    l.setColour(juce::Label::textColourId, silver ? col::ink : col::dim);
    addAndMakeVisible(l);

    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f,
                          juce::MathConstants<float>::pi * 2.8f, true);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 22);
    s.setColour(juce::Slider::rotarySliderFillColourId, accent);
    if (silver)
    {
        s.getProperties().set("silver", true);
        s.setColour(juce::Slider::textBoxTextColourId, col::ink);
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x00000000));
        s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0x00000000));
    }
    else
    {
        s.setColour(juce::Slider::textBoxTextColourId, col::text);
        s.setColour(juce::Slider::textBoxOutlineColourId, col::border);
        s.setColour(juce::Slider::textBoxBackgroundColourId, col::well);
    }
    s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(s);
}

void OhRightVoxAudioProcessorEditor::refreshPresetList()
{
    presetEntries.clear();
    presetBox.clear(juce::dontSendNotification);
    int id = 1;
    presetBox.addSectionHeading("FACTORY");
    for (auto& fp : OhRightVoxAudioProcessor::factoryPresets())
    {
        presetBox.addItem(fp.name, id++);
        presetEntries.push_back({ fp.name, true });
    }
    const auto users = audioProcessor.getUserPresetNames();
    if (users.size() > 0)
    {
        presetBox.addSectionHeading("USER");
        for (auto& u : users)
        {
            presetBox.addItem(u, id++);
            presetEntries.push_back({ u, false });
        }
    }
    syncPresetBox();
}

int OhRightVoxAudioProcessorEditor::currentPresetIndex() const
{
    const auto name = audioProcessor.getPresetName();
    for (size_t i = 0; i < presetEntries.size(); ++i)
        if (presetEntries[i].first == name) return (int) i;
    return -1;
}

void OhRightVoxAudioProcessorEditor::syncPresetBox()
{
    const int idx = currentPresetIndex();
    if (idx >= 0)
        presetBox.setSelectedId(idx + 1, juce::dontSendNotification);
    else
    {
        presetBox.setSelectedId(0, juce::dontSendNotification);
        const auto name = audioProcessor.getPresetName();
        presetBox.setTextWhenNothingSelected(name.isEmpty() ? juce::String("Sin preset") : name);
    }
    presetDelete.setEnabled(idx >= 0 && ! presetEntries[(size_t) idx].second);
}

void OhRightVoxAudioProcessorEditor::selectPresetIndex(int index)
{
    if (index < 0 || index >= (int) presetEntries.size()) return;
    const auto& e = presetEntries[(size_t) index];
    if (e.second) audioProcessor.loadFactoryPreset(index);   // los de fábrica van primero en la lista
    else          audioProcessor.loadUserPreset(e.first);
    syncPresetBox();
    refreshModuleLook();
    repaint();
}

void OhRightVoxAudioProcessorEditor::updateLicenseButton()
{
    const bool ok = audioProcessor.licensing.isUnlocked();
    licenseButton.setButtonText(ok ? "LICENCIA OK" : "DEMO - ACTIVAR");
    licenseButton.setColour(juce::TextButton::buttonColourId, ok ? col::well : col::amber.withAlpha(0.35f));
    licenseButton.setColour(juce::TextButton::textColourOffId, ok ? col::green : col::amber);
}

void OhRightVoxAudioProcessorEditor::promptLicense()
{
    juce::Component::SafePointer<OhRightVoxAudioProcessorEditor> safe(this);
    if (audioProcessor.licensing.isUnlocked())
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::NoIcon, "Licencia",
            "Plugin activado.\nCuenta: " + audioProcessor.licensing.getOwner(), "OK", this);
        return;
    }
    auto* aw = new juce::AlertWindow("Activar OhRightVox",
        "Pega la clave de licencia que recibiste con tu compra.\nSin licencia el plugin funciona en modo demo (el audio se corta 1 segundo cada 15).",
        juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor("key", juce::String(), "Clave de licencia:");
    aw->addButton("Activar", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Cancelar", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->enterModalState(true, juce::ModalCallbackFunction::create([safe, aw](int result)
    {
        if (result != 1 || safe == nullptr) return;
        const auto key = aw->getTextEditorContents("key");
        safe->audioProcessor.licensing.activate(key, [safe](bool ok, juce::String msg)
        {
            if (safe == nullptr) return;
            safe->updateLicenseButton();
            safe->repaint();
            juce::AlertWindow::showMessageBoxAsync(ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                   ok ? "Listo" : "No se pudo activar", msg, "OK", safe.getComponent());
        });
    }), true);
}

void OhRightVoxAudioProcessorEditor::promptSavePreset()
{
    auto* aw = new juce::AlertWindow("Guardar preset", "Nombre del preset:", juce::MessageBoxIconType::NoIcon, this);
    const auto current = audioProcessor.getPresetName();
    aw->addTextEditor("name", current == "Init" ? juce::String() : current, juce::String());
    aw->addButton("Guardar", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Cancelar", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<OhRightVoxAudioProcessorEditor> safe(this);
    aw->enterModalState(true, juce::ModalCallbackFunction::create([safe, aw](int result)
    {
        if (result != 1 || safe == nullptr) return;
        auto name = aw->getTextEditorContents("name").trim();
        if (name.isEmpty()) return;
        for (auto& fp : OhRightVoxAudioProcessor::factoryPresets())   // no pisar los de fábrica
            if (name.equalsIgnoreCase(fp.name)) { name << " (mio)"; break; }
        if (safe->audioProcessor.saveUserPreset(name))
            safe->refreshPresetList();
    }), true);
}

void OhRightVoxAudioProcessorEditor::promptDeletePreset()
{
    const int idx = currentPresetIndex();
    if (idx < 0 || presetEntries[(size_t) idx].second) return;
    const auto name = presetEntries[(size_t) idx].first;
    juce::Component::SafePointer<OhRightVoxAudioProcessorEditor> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                     .withIconType(juce::MessageBoxIconType::QuestionIcon)
                                     .withTitle("Borrar preset")
                                     .withMessage("Borrar el preset \"" + name + "\"?")
                                     .withButton("Borrar")
                                     .withButton("Cancelar")
                                     .withAssociatedComponent(this),
                                 [safe, name](int result)
    {
        if (result != 1 || safe == nullptr) return;
        safe->audioProcessor.deleteUserPreset(name);
        safe->audioProcessor.setPresetName(juce::String());
        safe->refreshPresetList();
    });
}

void OhRightVoxAudioProcessorEditor::selectEqNode(int index)
{
    selectedNode = index;
    eqGraph.setSelected(index);
    const auto& n = EqGraph::node(index);
    auto& st = audioProcessor.parameters;

    eqFreqAttach.reset(); eqGainAttach.reset(); eqQAttach.reset();
    eqFreqAttach = std::make_unique<SliderAttachment>(st, n.freq, eqFreq);
    fmt(eqFreq, [](double v) { return formatFreq((float) v); }, freqText);

    const bool hasBand = n.gain != nullptr;
    if (hasBand)
    {
        eqGainAttach = std::make_unique<SliderAttachment>(st, n.gain, eqGain);
        eqQAttach = std::make_unique<SliderAttachment>(st, n.q, eqQ);
        fmt(eqGain, [](double v) { return (v > 0.0 ? "+" : "") + juce::String(v, 1) + " dB"; }, plain);
        fmt(eqQ, [](double v) { return juce::String(v, 2); }, plain);
    }
    else   // el Low Cut solo tiene frecuencia
    {
        fmt(eqGain, [](double) { return juce::String("--"); }, plain);
        fmt(eqQ, [](double) { return juce::String("--"); }, plain);
    }
    for (auto* s : { &eqFreq, &eqGain, &eqQ })
        s->setColour(juce::Slider::rotarySliderFillColourId, n.colour);
    for (auto* c : std::initializer_list<juce::Component*> { &eqGain, &eqGainLabel, &eqQ, &eqQLabel })
        c->setAlpha(hasBand ? 1.0f : 0.35f);
    eqGain.setEnabled(hasBand);
    eqQ.setEnabled(hasBand);
    repaint();
}

void OhRightVoxAudioProcessorEditor::refreshModuleLook()
{
    auto apply = [](bool on, std::initializer_list<juce::Component*> comps) {
        for (auto* c : comps) c->setAlpha(on ? 1.0f : 0.40f);
    };
    apply(!gateBypass.getToggleState(), { &gateGraph, &gateThr, &gateThrLabel, &gateRel, &gateRelLabel, &gateAtk, &gateAtkLabel });
    apply(vtOn.getToggleState(), { &vtLoCut, &vtLoCutLabel, &vtLoBoost, &vtLoBoostLabel, &vtMid, &vtMidLabel, &vtHiBoost, &vtHiBoostLabel,
                                   &vtHfQ, &vtHfQLabel, &vtHiCut, &vtHiCutLabel, &vtIn, &vtInLabel,
                                   &vtLoCutFB, &vtLoBoostFB, &vtMidFB, &vtHiBoostFB, &vtHiCutFB });
    apply(densOn.getToggleState(), { &densDepth, &densDepthLabel, &densTime, &densTimeLabel, &densMix, &densMixLabel });
    apply(c76On.getToggleState(), { &vu1176, &c76In, &c76InLabel, &c76Out, &c76OutLabel, &c76Atk, &c76AtkLabel, &c76Rel, &c76RelLabel, &ratioButtons });
    {
        const bool sync = delaySync.getToggleState();   // en SYNC la perilla elige la nota; si no, milisegundos
        delayTime.setVisible(!sync);  delayTimeLabel.setVisible(!sync);
        delayDiv.setVisible(sync);    delayDivLabel.setVisible(sync);
    }
    apply(sfxOn.getToggleState(), { &sfxP2, &sfxP2Label, &sfxP3, &sfxP3Label, &sfxTone, &sfxToneLabel, &sfxDry,
                                    &sfxBtn[0], &sfxBtn[1], &sfxBtn[2], &sfxBtn[3], &sfxBtn[4], &sfxBtn[5], &sfxBtn[6],
                                    &sfxMix[0], &sfxMix[1], &sfxMix[2], &sfxMix[3], &sfxMix[4], &sfxMix[5], &sfxMix[6] });
    apply(delayOn.getToggleState(), { &delayTime, &delayTimeLabel, &delayDiv, &delayDivLabel, &delayFeedback, &delayFeedbackLabel,
                                      &delayMix, &delayMixLabel, &delayTypeList, &delaySync,
                                      &delayLow, &delayLowLabel, &delayHigh, &delayHighLabel, &delayDuck, &delayDuckLabel });
    apply(reverbOn.getToggleState(), { &reverbSize, &reverbSizeLabel, &reverbDecay, &reverbDecayLabel, &reverbMix, &reverbMixLabel, &reverbTypeList,
                                       &reverbLow, &reverbLowLabel, &reverbHigh, &reverbHighLabel });
    if (! deessOn.getToggleState() && deessSolo.getToggleState())
    {
        deessSolo.setToggleState(false, juce::dontSendNotification);
        audioProcessor.deessListen = false;
    }
    apply(deessOn.getToggleState(), { &deessGraph, &deessSolo, &deessAmount, &deessAmountLabel, &deessFreq, &deessFreqLabel });
    apply(pultOn.getToggleState(), { &pultGraph, &pultLowFreqButtons, &pultHiFreqButtons, &pultAttFreqButtons,
                                     &pultLowBoost, &pultLowBoostLabel, &pultLowAtten, &pultLowAttenLabel,
                                     &pultHiBoost, &pultHiBoostLabel, &pultHiBw, &pultHiBwLabel, &pultHiAtten, &pultHiAttenLabel });
    apply(laOn.getToggleState(), { &vuLA, &laGain, &laGainLabel, &laPeak, &laPeakLabel, &modeButtons });
}

void OhRightVoxAudioProcessorEditor::timerCallback()
{
    if (audioProcessor.licensing.isEnabled() && (audioProcessor.licensing.isUnlocked() != (licenseButton.getButtonText() == "LICENCIA OK")))
        updateLicenseButton();
    auto toDb = [](float lin) { return juce::Decibels::gainToDecibels(lin, -100.0f); };
    for (int c = 0; c < 2; ++c)
    {
        const float i = toDb(audioProcessor.inPeak[c].exchange(0.0f));
        const float o = toDb(audioProcessor.outPeak[c].exchange(0.0f));
        // subida rápida, bajada suave
        inShown[c] = i > inShown[c] ? i : juce::jmax(i, inShown[c] - 2.0f);
        outShown[c] = o > outShown[c] ? o : juce::jmax(o, outShown[c] - 2.0f);
    }
    const float g76 = audioProcessor.gr1176.exchange(0.0f);
    const float gLA = audioProcessor.grLA2A.exchange(0.0f);
    gr76Shown = g76 > gr76Shown ? g76 : juce::jmax(g76, gr76Shown - 1.0f);
    grLAShown = gLA > grLAShown ? gLA : juce::jmax(gLA, grLAShown - 0.5f);

    const float gDe = audioProcessor.grDeess.exchange(0.0f);
    grDeessShown = gDe > grDeessShown ? gDe : juce::jmax(gDe, grDeessShown - 0.7f);
    deessGraph.liveGrDb = grDeessShown;
    deessGraph.repaint();
    pultLowFreqButtons.repaint();
    pultHiFreqButtons.repaint();
    pultAttFreqButtons.repaint();
    pultGraph.repaint();

    inMeter.setLevels(inShown[0], inShown[1]);
    outMeter.setLevels(outShown[0], outShown[1]);
    vu1176.setGr(gr76Shown);
    vuLA.setGr(grLAShown);
    gateGraph.liveInDb = juce::jmax(inShown[0], inShown[1]);
    gateGraph.repaint();
    ratioButtons.repaint();
    modeButtons.repaint();
    delayTypeList.repaint();
    reverbTypeList.repaint();
    eqGraph.repaint();
    refreshModuleLook();   // por si el DAW automatiza un botón
}

void OhRightVoxAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff161c23), 0.0f, 0.0f, col::bg, 0.0f, (float) getHeight(), false));
    g.fillAll();

    // barra de título
    g.setColour(juce::Colour(0xff0b0f13));
    g.fillRect(0, 0, getWidth(), 52);
    g.setColour(col::border);
    g.drawLine(0.0f, 52.0f, (float) getWidth(), 52.0f, 1.0f);
    {
        const auto titleFont = font(34.0f, true).withExtraKerningFactor(0.10f);
        g.setFont(titleFont);
        const auto area = juce::Rectangle<int>(0, 0, getWidth(), 52);
        g.setColour(col::teal.withAlpha(0.16f));
        for (auto off : { juce::Point<int>(-2, 0), juce::Point<int>(2, 0), juce::Point<int>(0, -2), juce::Point<int>(0, 2) })
            g.drawText("OHRIGHTVOX", area.translated(off.x, off.y), juce::Justification::centred);
        g.setColour(col::teal);
        g.drawText("OHRIGHTVOX", area, juce::Justification::centred);
        g.setColour(col::dim);
        g.setFont(font(15.0f, true).withExtraKerningFactor(0.04f));
        g.drawText("by ohrightclass", 16, 0, 260, 52, juce::Justification::centredLeft);

    }

    auto panel = [&](juce::Rectangle<int> ri, bool silver) {
        const auto r = ri.toFloat();
        if (silver)
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe9ebee), r.getX(), 0.0f, juce::Colour(0xffb4b9bf), r.getRight(), 0.0f, false));
        else
            g.setGradientFill(juce::ColourGradient(col::panelTop, 0.0f, r.getY(), col::panelBot, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(silver ? juce::Colour(0xff8c939b) : col::border);
        g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
    };

    for (auto* r : { &inputRect, &gateRect, &eqRect, &deessRect, &fetRect, &vtRect, &densRect, &delayRect, &reverbRect, &pultRect, &sfxRect, &outputRect })
        panel(*r, false);
    panel(optoRect, true);

    // títulos: los módulos con botón de encendido usan el espacio a la derecha del botón
    auto titleC = [&](juce::Rectangle<int> ri, const juce::String& t, juce::Colour c) {
        g.setColour(c); g.setFont(font(16.0f, true));
        g.drawText(t, ri.getX(), ri.getY() + 6, ri.getWidth(), 26, juce::Justification::centred);
    };
    auto titleP = [&](juce::Rectangle<int> ri, const juce::String& t, const juce::String& sub, juce::Colour c, juce::Colour subC) {
        g.setColour(c); g.setFont(font(sub.isEmpty() ? 15.0f : 14.0f, true));
        g.drawText(t, ri.getX() + 38, ri.getY() + (sub.isEmpty() ? 9 : 5), ri.getWidth() - 44, 20, juce::Justification::centred);
        if (sub.isNotEmpty())
        {
            g.setColour(subC); g.setFont(font(9.0f, true));
            g.drawText(sub, ri.getX() + 38, ri.getY() + 23, ri.getWidth() - 44, 12, juce::Justification::centred);
        }
    };
    const auto subCol = col::dim;
    titleC(inputRect, "INPUT", col::text);
    titleC(outputRect, "OUTPUT", col::text);
    g.setColour(col::text);
    g.setFont(font(16.0f, true));
    g.drawText("NOISE GATE", gateRect.getX() + 14, gateRect.getY() + 6, 150, 26, juce::Justification::centredLeft);
    titleC(eqRect, "PARAMETRIC EQ", col::text);
    titleP(fetRect, "FET-76", "COMPRESSOR", c76On.getToggleState() ? col::text : col::off, subCol);
    titleP(vtRect, "TUBE-5 EQ", "", vtOn.getToggleState() ? col::text : col::off, subCol);
    titleP(densRect, "DENSITY", "MULTIBAND", densOn.getToggleState() ? col::text : col::off, subCol);
    titleP(optoRect, "OPTO-2A", "COMPRESSOR", laOn.getToggleState() ? col::ink : juce::Colour(0xff7a828a), juce::Colour(0xff5d656d));
    titleP(deessRect, "DE-ESSER", "", deessOn.getToggleState() ? col::text : col::off, subCol);
    titleP(pultRect, "TUBE-1A EQ", "", pultOn.getToggleState() ? col::text : col::off, subCol);
    titleP(sfxRect, "SFX", "", sfxOn.getToggleState() ? col::text : col::off, subCol);
    {
        g.setColour(col::amber.withAlpha(pultOn.getToggleState() ? 0.9f : 0.35f));
        g.setFont(font(10.0f, true));
        const auto m = pultRect;
        const int ex = juce::jmax(0, getHeight() - 58 - 8 - 606);
        g.drawText("LOW  (Hz)", m.getX() + 10, m.getY() + 140 + ex / 3, m.getWidth() - 20, 14, juce::Justification::centredLeft);
        g.drawText("HIGH  (kHz)", m.getX() + 10, m.getY() + 292 + 2 * (ex / 3), m.getWidth() - 20, 14, juce::Justification::centredLeft);
        g.drawText("ATTEN SEL  (kHz)", m.getX() + 10, m.getY() + 446 + ex, m.getWidth() - 20, 14, juce::Justification::centredLeft);
    }

    // Delay y Reverb: marco de color con brillo
    for (auto [r, c, name] : { std::tuple<juce::Rectangle<int>, juce::Colour, const char*>{ delayRect, col::teal, "DELAY" },
                               std::tuple<juce::Rectangle<int>, juce::Colour, const char*>{ reverbRect, col::magenta, "REVERB" } })
    {
        const auto rf = r.toFloat().reduced(1.5f);
        g.setColour(c.withAlpha(0.10f));
        g.fillRoundedRectangle(rf, 10.0f);
        g.setColour(c.withAlpha(0.25f));
        g.drawRoundedRectangle(rf.expanded(1.5f), 11.0f, 3.0f);
        g.setColour(c);
        g.drawRoundedRectangle(rf, 10.0f, 1.8f);
        g.setFont(font(15.0f, true));
        g.drawText(name, r.getX(), r.getY() + 6, r.getWidth(), 24, juce::Justification::centred);
    }
}

void OhRightVoxAudioProcessorEditor::resized()
{
    const int margin = 8, gap = 4, top = 58, h = getHeight() - top - 8;
    const int ex = juce::jmax(0, h - 606);   // espacio extra al agrandar la ventana
    const int widths[11] = { 104, 380, 112, 168, 176, 176, 112, 160, 136, 184, 80 };
    int xs[11]; int x = margin;
    for (int i = 0; i < 11; ++i) { xs[i] = x; x += widths[i] + gap; }

    inputRect = { xs[0], top, widths[0], h };
    const int gateH = 130;
    gateRect = { xs[1], top, widths[1], gateH };
    eqRect = { xs[1], top + gateH + 4, widths[1], h - gateH - 4 };
    deessRect = { xs[2], top, widths[2], h };
    fetRect = { xs[3], top, widths[3], h };
    pultRect = { xs[4], top, widths[4], h };
    vtRect = { xs[5], top, widths[5], h };
    densRect = { xs[6], top, widths[6], h };
    optoRect = { xs[7], top, widths[7], h };
    sfxRect = { xs[8], top, widths[8], h };
    const int dH = (h - 6) / 2;
    delayRect = { xs[9], top, widths[9], dH };
    reverbRect = { xs[9], top + dH + 6, widths[9], h - dH - 6 };
    outputRect = { xs[10], top, widths[10], h };

    scaleBox.setBounds(168, 10, 120, 32);
    licenseButton.setBounds(296, 10, 150, 32);

    // barra de presets (arriba a la derecha)
    {
        const int by = 10, bh = 32;
        int bx = getWidth() - 8 - 478;
        presetPrev.setBounds(bx, by, 28, bh);       bx += 32;
        presetBox.setBounds(bx, by, 250, bh);       bx += 254;
        presetNext.setBounds(bx, by, 28, bh);       bx += 38;
        presetSave.setBounds(bx, by, 76, bh);       bx += 80;
        presetDelete.setBounds(bx, by, 72, bh);
    }

    // INPUT / OUTPUT
    inMeter.setBounds(inputRect.getX() + 4, inputRect.getY() + 38, inputRect.getWidth() - 8, 336 + ex);
    inGainLabel.setBounds(inputRect.getX() + 2, inputRect.getY() + 382 + ex, inputRect.getWidth() - 4, 16);
    inGain.setBounds(inputRect.getX() + 6, inputRect.getY() + 400 + ex, inputRect.getWidth() - 12, 196);
    outMeter.setBounds(outputRect.getX() + 4, outputRect.getY() + 38, outputRect.getWidth() - 8, 336 + ex);
    outputLabel.setBounds(outputRect.getX() + 2, outputRect.getY() + 382 + ex, outputRect.getWidth() - 4, 16);
    output.setBounds(outputRect.getX() + 4, outputRect.getY() + 400 + ex, outputRect.getWidth() - 8, 196);

    // NOISE GATE
    gateBypass.setBounds(gateRect.getRight() - 84, gateRect.getY() + 8, 74, 24);
    gateGraph.setBounds(gateRect.getX() + 10, gateRect.getY() + 40, 130, 82);
    {
        juce::Slider* ks[3] = { &gateThr, &gateRel, &gateAtk };
        juce::Label* ls[3] = { &gateThrLabel, &gateRelLabel, &gateAtkLabel };
        for (int k = 0; k < 3; ++k)
        {
            const int kx = gateRect.getX() + 148 + k * 76;
            ls[k]->setBounds(kx, gateRect.getY() + 42, 76, 14);
            ks[k]->setBounds(kx, gateRect.getY() + 56, 76, 66);
        }
    }

    // PARAMETRIC EQ
    const int gx = 46;   // alto extra que gana el EQ al achicar el gate
    eqGraph.setBounds(eqRect.getX() + 12, eqRect.getY() + 34, eqRect.getWidth() - 24, 226 + ex / 2 + gx);
    eqColor.setBounds(eqRect.getRight() - 84, eqRect.getY() + 8, 74, 24);
    {
        juce::Slider* ks[3] = { &eqFreq, &eqGain, &eqQ };
        juce::Label* ls[3] = { &eqFreqLabel, &eqGainLabel, &eqQLabel };
        const int kw = (eqRect.getWidth() - 24) / 3;
        for (int k = 0; k < 3; ++k)
        {
            ls[k]->setBounds(eqRect.getX() + 12 + k * kw, eqRect.getY() + 266 + ex / 2 + gx, kw, 16);
            ks[k]->setBounds(eqRect.getX() + 12 + k * kw, eqRect.getY() + 282 + ex / 2 + gx, kw, 130 + ex / 2 + 10);
        }
    }

    // DE-ESSER
    {
        const auto m = deessRect;
        deessOn.setBounds(m.getX() + 6, m.getY() + 7, 28, 28);
        deessGraph.setBounds(m.getX() + 8, m.getY() + 42, m.getWidth() - 16, 90);
        deessSolo.setBounds(m.getX() + 8, m.getY() + 138, m.getWidth() - 16, 24);
        deessAmountLabel.setBounds(m.getX() + 8, m.getY() + 168, m.getWidth() - 16, 16);
        deessAmount.setBounds(m.getX() + 8, m.getY() + 184, m.getWidth() - 16, 176 + ex / 2);
        deessFreqLabel.setBounds(m.getX() + 8, m.getY() + 376 + ex / 2, m.getWidth() - 16, 16);
        deessFreq.setBounds(m.getX() + 12, m.getY() + 392 + ex / 2, m.getWidth() - 24, 130 + ex / 2);
    }

    // FET-76
    {
        const auto m = fetRect;
        c76On.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        vu1176.setBounds(m.getX() + 10, m.getY() + 42, m.getWidth() - 20, 170);
        const int kw = (m.getWidth() - 12) / 2;
        juce::Slider* ks[4] = { &c76In, &c76Out, &c76Atk, &c76Rel };
        juce::Label* ls[4] = { &c76InLabel, &c76OutLabel, &c76AtkLabel, &c76RelLabel };
        for (int k = 0; k < 4; ++k)
        {
            const int kx = m.getX() + 6 + (k % 2) * kw;
            const int ky = m.getY() + 222 + (k / 2) * (150 + ex / 2);
            ls[k]->setBounds(kx, ky, kw, 14);
            ks[k]->setBounds(kx, ky + 14, kw, 130 + ex / 2);
        }
        ratioLabel.setBounds(m.getX() + 10, m.getY() + 526 + ex, m.getWidth() - 20, 14);
        ratioButtons.setBounds(m.getX() + 10, m.getY() + 542 + ex, m.getWidth() - 20, 44);
    }

    // TUBE-5 EQ
    {
        const auto m = vtRect;
        vtOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        orv::ChoiceButtons* fb[5] = { &vtLoCutFB, &vtLoBoostFB, &vtMidFB, &vtHiBoostFB, &vtHiCutFB };
        juce::Slider* ks[5] = { &vtLoCut, &vtLoBoost, &vtMid, &vtHiBoost, &vtHiCut };
        juce::Label* ls[5] = { &vtLoCutLabel, &vtLoBoostLabel, &vtMidLabel, &vtHiBoostLabel, &vtHiCutLabel };
        const int secH = (m.getHeight() - 46) / 5;
        const int kw = (m.getWidth() - 12) / 2;
        for (int i = 0; i < 5; ++i)
        {
            const int y = m.getY() + 42 + i * secH;
            fb[i]->setBounds(m.getX() + 8, y, m.getWidth() - 16, 22);
            ls[i]->setBounds(m.getX() + 6, y + 26, kw, 14);
            ks[i]->setBounds(m.getX() + 6, y + 40, kw, secH - 44);
        }
        {
            const int y = m.getY() + 42 + 3 * secH;     // HF Q junto a HIGH BOOST
            vtHfQLabel.setBounds(m.getX() + 6 + kw, y + 26, kw, 14);
            vtHfQ.setBounds(m.getX() + 6 + kw, y + 40, kw, secH - 44);
            const int y2 = m.getY() + 42 + 4 * secH;    // INPUT LEVEL junto a HIGH CUT
            vtInLabel.setBounds(m.getX() + 6 + kw, y2 + 26, kw, 14);
            vtIn.setBounds(m.getX() + 6 + kw, y2 + 40, kw, secH - 44);
        }
    }

    // DENSITY
    {
        const auto m = densRect;
        densOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        const int blockH = (m.getHeight() - 52) / 3;
        juce::Slider* ks[3] = { &densDepth, &densTime, &densMix };
        juce::Label* ls[3] = { &densDepthLabel, &densTimeLabel, &densMixLabel };
        for (int k = 0; k < 3; ++k)
        {
            const int y = m.getY() + 46 + k * blockH;
            ls[k]->setBounds(m.getX() + 6, y, m.getWidth() - 12, 14);
            ks[k]->setBounds(m.getX() + 6, y + 14, m.getWidth() - 12, blockH - 18);
        }
    }

    // OPTO-2A
    {
        const auto m = optoRect;
        laOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        vuLA.setBounds(m.getX() + 8, m.getY() + 42, m.getWidth() - 16, 130);
        laGainLabel.setBounds(m.getX() + 8, m.getY() + 180, m.getWidth() - 16, 16);
        laGain.setBounds(m.getX() + 8, m.getY() + 196, m.getWidth() - 16, 162 + ex / 2);
        laPeakLabel.setBounds(m.getX() + 8, m.getY() + 364 + ex / 2, m.getWidth() - 16, 16);
        laPeak.setBounds(m.getX() + 8, m.getY() + 380 + ex / 2, m.getWidth() - 16, 162 + ex / 2);
        modeButtons.setBounds(m.getX() + 10, m.getY() + 548 + ex, m.getWidth() - 20, 40);
    }

    // TUBE-1A EQ
    {
        const auto m = pultRect;
        const int kw = 80;
        const int e1 = ex / 3, e2 = 2 * (ex / 3), e3 = ex;
        pultOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        pultGraph.setBounds(m.getX() + 10, m.getY() + 40, m.getWidth() - 20, 96 + ex / 3);
        pultLowFreqButtons.setBounds(m.getX() + 8, m.getY() + 156 + e1, m.getWidth() - 16, 24);
        pultLowBoostLabel.setBounds(m.getX() + 8, m.getY() + 184 + e1, kw, 14);
        pultLowAttenLabel.setBounds(m.getX() + 88, m.getY() + 184 + e1, kw, 14);
        pultLowBoost.setBounds(m.getX() + 8, m.getY() + 198 + e1, kw, 90);
        pultLowAtten.setBounds(m.getX() + 88, m.getY() + 198 + e1, kw, 90);
        pultHiFreqButtons.setBounds(m.getX() + 8, m.getY() + 308 + e2, m.getWidth() - 16, 24);
        pultHiBoostLabel.setBounds(m.getX() + 8, m.getY() + 336 + e2, kw, 14);
        pultHiBwLabel.setBounds(m.getX() + 88, m.getY() + 336 + e2, kw, 14);
        pultHiBoost.setBounds(m.getX() + 8, m.getY() + 350 + e2, kw, 90);
        pultHiBw.setBounds(m.getX() + 88, m.getY() + 350 + e2, kw, 90);
        pultAttFreqButtons.setBounds(m.getX() + 8, m.getY() + 462 + e3, m.getWidth() - 16, 24);
        pultHiAttenLabel.setBounds(m.getX() + 8, m.getY() + 490 + e3, m.getWidth() - 16, 14);
        pultHiAtten.setBounds(m.getX() + (m.getWidth() - kw) / 2, m.getY() + 504 + e3, kw, 98);
    }

    // SFX
    {
        const auto m = sfxRect;
        sfxOn.setBounds(m.getX() + 6, m.getY() + 7, 28, 28);
        sfxDry.setBounds(m.getX() + 8, m.getY() + 44, m.getWidth() - 16, 26);
        const int rowH = 34 + ex / 14;
        for (int i = 0; i < 7; ++i)
        {
            const int y = m.getY() + 78 + i * rowH;
            sfxBtn[i].setBounds(m.getX() + 8, y, 62, 28);
            sfxMix[i].setBounds(m.getX() + 74, y, m.getWidth() - 82, 28);
        }
        const int yk = m.getY() + 78 + 7 * rowH + 6;
        const int avail = m.getBottom() - 6 - yk;
        const int knobH = juce::jmax(60, (avail - 36) / 2);
        const int kw = (m.getWidth() - 12) / 2;
        sfxP2Label.setBounds(m.getX() + 6, yk, kw, 14);
        sfxP3Label.setBounds(m.getX() + 6 + kw, yk, kw, 14);
        sfxP2.setBounds(m.getX() + 6, yk + 14, kw, knobH);
        sfxP3.setBounds(m.getX() + 6 + kw, yk + 14, kw, knobH);
        sfxToneLabel.setBounds(m.getX() + 8, yk + 18 + knobH, m.getWidth() - 16, 14);
        sfxTone.setBounds(m.getX() + 8, yk + 32 + knobH, m.getWidth() - 16, knobH);
    }

    // DELAY
    {
        const auto m = delayRect;
        const int kw = 84;
        delayOn.setBounds(m.getX() + 8, m.getY() + 5, 28, 28);
        delaySync.setBounds(m.getRight() - 66, m.getY() + 8, 58, 24);
        delayTimeLabel.setBounds(m.getX() + 6, m.getY() + 36, kw, 14);
        delayTime.setBounds(m.getX() + 6, m.getY() + 50, kw, 84);
        delayDivLabel.setBounds(m.getX() + 6, m.getY() + 36, kw, 14);
        delayDiv.setBounds(m.getX() + 6, m.getY() + 50, kw, 84);
        delayTypeList.setBounds(m.getX() + 94, m.getY() + 52, m.getWidth() - 98, 80);
        delayFeedbackLabel.setBounds(m.getX() + 6, m.getY() + 138, kw, 14);
        delayFeedback.setBounds(m.getX() + 6, m.getY() + 152, kw, 78);
        delayMixLabel.setBounds(m.getX() + 94, m.getY() + 138, kw, 14);
        delayMix.setBounds(m.getX() + 94, m.getY() + 152, kw, 78);
        const int k3 = 60;
        delayLowLabel.setBounds(m.getX() + 4, m.getY() + 236, k3, 14);
        delayLow.setBounds(m.getX() + 4, m.getY() + 250, k3, m.getHeight() - 254);
        delayHighLabel.setBounds(m.getX() + 64, m.getY() + 236, k3, 14);
        delayHigh.setBounds(m.getX() + 64, m.getY() + 250, k3, m.getHeight() - 254);
        delayDuckLabel.setBounds(m.getX() + 124, m.getY() + 236, k3, 14);
        delayDuck.setBounds(m.getX() + 124, m.getY() + 250, k3, m.getHeight() - 254);
    }

    // REVERB
    {
        const auto m = reverbRect;
        const int kw = 84;
        reverbOn.setBounds(m.getX() + 8, m.getY() + 5, 28, 28);
        reverbSizeLabel.setBounds(m.getX() + 6, m.getY() + 36, kw, 14);
        reverbSize.setBounds(m.getX() + 6, m.getY() + 50, kw, 84);
        reverbDecayLabel.setBounds(m.getX() + 94, m.getY() + 36, kw, 14);
        reverbDecay.setBounds(m.getX() + 94, m.getY() + 50, kw, 84);
        reverbMixLabel.setBounds(m.getX() + 6, m.getY() + 138, kw, 14);
        reverbMix.setBounds(m.getX() + 6, m.getY() + 152, kw, 78);
        reverbTypeList.setBounds(m.getX() + 96, m.getY() + 154, m.getWidth() - 100, 76);
        reverbLowLabel.setBounds(m.getX() + 6, m.getY() + 236, kw, 14);
        reverbLow.setBounds(m.getX() + 6, m.getY() + 250, kw, m.getHeight() - 254);
        reverbHighLabel.setBounds(m.getX() + 94, m.getY() + 236, kw, 14);
        reverbHigh.setBounds(m.getX() + 94, m.getY() + 250, kw, m.getHeight() - 254);
    }
}
