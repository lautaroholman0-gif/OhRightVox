#include "PluginEditor.h"
#include "OrvAssets.h"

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

namespace
{
    constexpr bool kShowSignalWire = true;   // tira de señal: muestra qué módulos están activos
    juce::String T(const char* s) { return juce::String::fromUTF8(s); }
}

juce::String OhRightVoxAudioProcessorEditor::getTooltip()
{
    const auto p = getMouseXYRelative();
    if (p.y < 52)
        return T("Doble clic: apaga o prende la animación.");
    const auto bars = juce::Rectangle<float>((float) densRect.getX() + 12.0f, (float) densRect.getY() + 262.0f, 88.0f, 166.0f);
    if (bars.contains(p.toFloat()))
        return T("Muestran qué está haciendo en graves, medios y agudos. Hacia arriba sube, hacia abajo baja.");
    return {};
}

void OhRightVoxAudioProcessorEditor::setupTooltips()
{
    auto tip = [](juce::SettableTooltipClient& c, const char* txt) { c.setTooltip(T(txt)); };
    auto tipL = [](juce::SettableTooltipClient& c, juce::Label& l, const char* txt)
    {
        juce::ignoreUnused(l);
        c.setTooltip(T(txt));
    };

    // general
    tipL(inGain, inGainLabel, "Ajustá primero el preamplificador de tu placa hasta que la voz llegue a la zona indicada (-18 a -12 dB). Si le falta un poquito, terminá de ajustarlo con este fader.");
    tip(inMeter, "Nivel de la voz que entra. Si toca el rojo, bajá el INPUT GAIN.");
    tipL(output, outputLabel, "Volumen final de salida. Se aplica al final de toda la cadena.");

    // noise gate
    tipL(gateThr, gateThrLabel, "Volumen por debajo del cual el gate corta. Subilo hasta que desaparezca el ruido de fondo.");
    tipL(gateRel, gateRelLabel, "Cuánto tarda en cerrarse cuando dejás de cantar. Muy corto corta las colas.");
    tipL(gateAtk, gateAtkLabel, "Cuánto tarda en abrirse cuando empezás a cantar. Más corto = más natural.");

    // eq
    tip(eqGraph, "Doble clic en un lugar vacío: agranda el EQ. Otro doble clic: vuelve.");
    tip(eqColor, "Agrega saturación suave tipo consola. Da cuerpo y pegada.");
    tipL(eqFreq, eqFreqLabel, "En qué frecuencia trabaja el punto seleccionado. También podés arrastrar el punto en el gráfico.");
    tipL(eqGain, eqGainLabel, "Cuánto sube o baja ese punto. Hacia la derecha refuerza, hacia la izquierda recorta.");
    tipL(eqQ, eqQLabel, "Ancho de la campana. Más alto = más angosto y preciso.");

    // de-esser
    tip(deessWide, "Apagado: baja solo las eses. Prendido: baja toda la voz cuando hay una ese.");
    tip(deessSolo, "Escuchás solamente las eses que el de-esser está atacando. Así ves si agarra las eses y nada más.");
    tipL(deessAmount, deessAmountLabel, "Qué tan fuerte baja las eses. Subilo de a poco.");
    tipL(deessFreq, deessFreqLabel, "Dónde están tus eses. Casi siempre entre 5 y 8 kHz.");

    // FET-76
    tip(vu1176, "Muestra cuánto está comprimiendo la voz.");
    tip(vuLA, "Muestra cuánto está comprimiendo el OPTO-2A.");
    tipL(c76In, c76InLabel, "Cuánta señal entra al compresor. Más input = más compresión.");
    tipL(c76Out, c76OutLabel, "Volumen de salida del compresor, para compensar lo que comprimió.");
    tipL(c76Atk, c76AtkLabel, "Qué tan rápido empieza a comprimir. Más lento deja pasar el golpe de la voz.");
    tipL(c76Rel, c76RelLabel, "Qué tan rápido suelta la compresión. Más corto = más energía y pegada.");
    for (auto* t : { "Intensidad de la compresión. 4 suave, 20 casi limitador.", "Intensidad de la compresión. 4 suave, 20 casi limitador.",
                     "Intensidad de la compresión. 4 suave, 20 casi limitador.", "Intensidad de la compresión. 4 suave, 20 casi limitador.",
                     "Todos los botones del 1176 a la vez: compresión muy agresiva y sucia." })
        ratioButtons.tips.add(T(t));

    // Pultec
    tipL(pultHiBw, pultHiBwLabel, "Ancho del refuerzo de agudos. Más bajo = más ancho y suave.");
    tipL(pultLowBoost, pultLowBoostLabel, "Refuerza los graves en la frecuencia elegida. Da cuerpo y peso a la voz.");
    tipL(pultLowAtten, pultLowAttenLabel, "Recorta los graves en la misma frecuencia. Junto con BOOST da el clásico graves gordos pero limpios.");
    tipL(pultHiBoost, pultHiBoostLabel, "Refuerza los agudos en la frecuencia elegida. Da brillo y aire.");
    tipL(pultHiAtten, pultHiAttenLabel, "Suaviza los agudos desde la frecuencia elegida. Útil para bajar aspereza.");
    tip(pultLowFreqS, "Elige en qué frecuencia actúan los controles de graves.");
    tip(pultHiFreqS, "Elige en qué frecuencia actúa el refuerzo de agudos.");
    tip(pultAttFreqS, "Elige desde qué frecuencia se suavizan los agudos.");

    // density
    tipL(densAmt, densAmtLabel, "Cuánto efecto aplica. Sube lo suave y baja lo fuerte, para una voz más pareja y presente.");
    for (int i = 0; i < 3; ++i) densSpeedB.tips.add(T("Velocidad de reacción. FAST es más marcado, SLOW más natural."));

    // TUBE-5
    tip(vtLoCutF, "Frecuencia desde la que corta los graves.");
    tipL(vtLoCut, vtLoCutLabel, "Cuánto corta de graves en esa frecuencia.");
    tip(vtLoBoostF, "Frecuencia de graves que se refuerza.");
    tipL(vtLoBoost, vtLoBoostLabel, "Cuánto refuerza los graves.");
    tip(vtMidF, "Frecuencia de medios que se recorta.");
    tipL(vtMid, vtMidLabel, "Cuánto recorta esos medios. Sirve para sacar nasalidad o aspereza.");
    tip(vtHiBoostF, "Frecuencia de agudos que se refuerza.");
    tipL(vtHiBoost, vtHiBoostLabel, "Cuánto refuerza los agudos.");
    tip(vtHiCutF, "Frecuencia desde la que corta los agudos.");
    tipL(vtHiCut, vtHiCutLabel, "Cuánto corta de agudos.");
    tipL(vtHfQ, vtHfQLabel, "Ancho del refuerzo de agudos. Más alto = más angosto.");
    tipL(vtIn, vtInLabel, "Cuánta señal entra a la válvula. Más nivel = más calor y color.");

    // OPTO-2A
    tipL(laGain, laGainLabel, "Volumen de salida, para compensar lo que comprimió.");
    tipL(laPeak, laPeakLabel, "Cuánto comprime. Más alto = más compresión.");
    modeButtons.tips.add(T("Modo compresor: suave y natural."));
    modeButtons.tips.add(T("Modo limitador: más firme y marcado."));

    // SFX
    tip(sfxDry, "Mantiene la voz original en la mezcla. Apagado, se escuchan solo los efectos.");
    static const char* sfxTips[7] = {
        "Doblaje: dos copias muy cercanas que simulan una segunda toma.",
        "Tres voces ligeramente movidas que ensanchan la voz.",
        "Ensancha la voz hacia los costados.",
        "Eco muy corto, tipo rebote de pared.",
        "Sonido sucio y degradado, estilo cassette viejo.",
        "Sonido de radio o teléfono, con los graves y los agudos recortados.",
        "Saturación cálida tipo cinta." };
    for (int i = 0; i < 7; ++i)
    {
        tip(sfxBtn[i], sfxTips[i]);
        tip(sfxMix[i], "Cuánto se mezcla este efecto con la voz.");
    }
    tipL(sfxP2, sfxP2Label, "Qué tan abierto hacia los costados quedan las copias.");
    tipL(sfxP3, sfxP3Label, "Cuánto se mueven las copias, para que suenen naturales.");
    tipL(sfxTone, sfxToneLabel, "Brillo de las copias. Más bajo = más oscuras, para que no compitan con la voz.");

    // delay
    tip(delaySync, "Prendido: el tiempo sigue el tempo del proyecto. Apagado: lo elegís en milisegundos.");
    delayTap.setTooltip(T("Tocalo al ritmo que quieras para marcar el tiempo del delay."));
    tipL(delayTime, delayTimeLabel, "Tiempo entre repeticiones, en milisegundos.");
    tipL(delayDiv, delayDivLabel, "Largo de la repetición en notas (1/4, 1/8, etc.) cuando SYNC está prendido.");
    for (auto* t : { "Delay cálido: las repeticiones se oscurecen y saturan.", "Delay oscuro y suave.", "Delay limpio y exacto.",
                     "Las repeticiones rebotan de un lado a otro." })
        delayTypeList.tips.add(T(t));
    tipL(delayFeedback, delayFeedbackLabel, "Cuántas veces se repite. Muy alto se acumula.");
    tipL(delayMix, delayMixLabel, "Cuánto delay se mezcla con la voz.");
    tipL(delayLow, delayLowLabel, "Saca graves de las repeticiones para que no ensucien.");
    tipL(delayHigh, delayHighLabel, "Saca agudos de las repeticiones para que queden más atrás.");
    tipL(delayDuck, delayDuckLabel, "El delay baja mientras cantás y sube en los silencios, para dejar la voz limpia.");

    // reverb
    tipL(reverbSize, reverbSizeLabel, "Tamaño del espacio. Más grande = más abierto y oscuro.");
    tipL(reverbDecay, reverbDecayLabel, "Cuánto dura la cola de la reverb.");
    tipL(reverbPre, reverbPreLabel, "Tiempo antes de que entre la reverb. Más tiempo separa la reverb de la voz y la deja más clara.");
    tipL(reverbMix, reverbMixLabel, "Cuánta reverb se mezcla con la voz.");
    for (auto* t : { "Brillante y densa. Muy usada en voces.", "Sala grande, cola larga.", "Cuarto chico y cálido.", "Ambiente corto, casi sin cola." })
        reverbTypeList.tips.add(T(t));
    tipL(reverbLow, reverbLowLabel, "Saca graves de la reverb para que no ensucie.");
    tipL(reverbHigh, reverbHighLabel, "Saca agudos de la reverb para que suene más oscura.");
    tipL(reverbDuck, reverbDuckLabel, "La reverb baja mientras cantás y sube en los silencios.");

    // botones de encendido y botones generales
    tip(c76On, "Prende o apaga el compresor FET-76.");
    tip(pultOn, "Prende o apaga este ecualizador.");
    tip(densOn, "Prende o apaga DENSITY.");
    tip(vtOn, "Prende o apaga este ecualizador.");
    tip(laOn, "Prende o apaga el compresor OPTO-2A.");
    tip(deessOn, "Prende o apaga el de-esser.");
    tip(sfxOn, "Prende o apaga todos los efectos de voz.");
    tip(delayOn, "Prende o apaga el delay.");
    tip(reverbOn, "Prende o apaga la reverb.");
    tip(gateBypass, "Apaga el gate.");
    tip(bypassAll, "Apaga todo el plugin. Pasa la voz original sin procesar.");
    tip(hqBtn, "Modo HQ: los saturadores trabajan al doble de calidad (menos ruido digital agudo). Usa algo más de CPU.");
    tip(presetBox, "Elegí un preset. Podés guardar los tuyos.");
    tip(presetPrev, "Preset anterior.");
    tip(presetNext, "Preset siguiente.");
    tip(presetSave, "Guarda la configuración actual como un preset nuevo.");
    tip(presetDelete, "Borra el preset elegido. Solo se pueden borrar los tuyos.");
    tip(scaleBox, "Tamaño de la ventana del plugin.");
    tip(eqExpand, "Agranda o achica el gráfico del EQ.");

    // botón "?"
    tipsBtn.setTooltip(T("Prende o apaga estos carteles de ayuda."));
}


OhRightVoxAudioProcessorEditor::OhRightVoxAudioProcessorEditor(OhRightVoxAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p),
      eqGraph(p), gateGraph(p), deessGraph(p), pultGraph(p),
      ratioButtons(p, "c76Ratio", juce::StringArray { "4", "8", "12", "20", "ALL" }, col::teal),
      modeButtons(p, "laMode", juce::StringArray { "COMP", "LIMIT" }, col::teal, true),
      delayTypeList(p, "delayType", juce::StringArray { "Tape", "Analog", "Digital", "Ping-Pong" }, col::teal),
      reverbTypeList(p, "reverbType", juce::StringArray { "Plate", "Hall", "Room", "Ambience" }, col::magenta),
      hpfSlopeB(p, "hpfSlope", juce::StringArray { "12", "24", "48" }, col::teal, false, 11.0f),
      densSpeedB(p, "densSpeed", juce::StringArray { "FAST", "MED", "SLOW" }, col::magenta, false, 10.0f)
{
    setLookAndFeel(&lnf);

    bypassAll.setButtonText("BYPASS");
    bypassAll.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xff9061ff));
    bypassAll.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(bypassAll);
    hqBtn.setButtonText("HQ");
    hqBtn.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xff9061ff));
    hqBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(hqBtn);
    hqAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(audioProcessor.parameters, "hq", hqBtn);
    bypassAllAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(audioProcessor.parameters, "bypass", bypassAll);
    setupPower(c76On, col::teal);
    setupPower(densOn, col::magenta);
    setupPower(vtOn, col::amber);
    setupPower(laOn, col::teal);
    setupPower(deessOn, col::amber);
    setupPower(pultOn, col::amber);
    setupPower(delayOn, col::teal);
    setupPower(sfxOn, col::coral);
    setupPower(reverbOn, col::magenta);
    addAndMakeVisible(delayTap);
    delayTap.setColour(juce::TextButton::buttonColourId, col::well);
    delayTap.setColour(juce::TextButton::textColourOffId, col::dim);
    delayTap.onClick = [this]
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double dt = now - lastTapMs;
        lastTapMs = now;
        if (dt < 120.0 || dt > 1500.0) return;   // primer toque (o muy lento): solo marca el tiempo
        if (auto* sy = audioProcessor.parameters.getParameter("delaySync"))
            if (sy->getValue() > 0.5f) sy->setValueNotifyingHost(0.0f);   // el tap usa tiempo libre
        if (auto* pt = audioProcessor.parameters.getParameter("delayTime"))
            pt->setValueNotifyingHost(pt->convertTo0to1((float) juce::jlimit(20.0, 1000.0, dt)));
    };
    deessWide.setButtonText("WIDE");
    deessWide.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xff9061ff));
    deessWide.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    deessWide.setTooltip("Apagado: baja solo las eses. Prendido (WIDE): baja toda la voz cuando hay una ese.");
    addAndMakeVisible(deessWide);
    deessWideAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(audioProcessor.parameters, "deessWide", deessWide);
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
    addAndMakeVisible(hpfSlopeB);
    hpfSlopeB.tips = juce::StringArray {
        T("Corte de graves suave: 12 dB por octava."),
        T("Corte de graves más firme: 24 dB por octava."),
        T("Corte de graves muy firme: 48 dB por octava. Limpia los graves como el Pro-Q.") };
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
    {
        const int gold = (int) 0xffe4def2;
        struct Sel { juce::Slider* s; const char* steps; };
        for (auto [k, steps] : { Sel { &vtLoCutF, "30|40|100|400" }, Sel { &vtLoBoostF, "20|40|60|100|140" },
                                 Sel { &vtMidF, "200|300|400|500|600|700|1.5k|3k" }, Sel { &vtHiBoostF, "4k|5k|8k|10k|12k|16k" },
                                 Sel { &vtHiCutF, "1.7k|4k|10k|28k" } })
        {
            k->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k->setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
            k->setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            k->getProperties().set("teardrop", true);
            k->getProperties().set("steps", steps);
            k->getProperties().set("inkcol", gold);
            k->getProperties().set("hilite", (int) 0xffffffff);
            k->setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
            addAndMakeVisible(*k);
        }
        auto marksFor = [](int mx, const char* sign) {
            juce::String m = "0:Flat";
            int last = 0;
            for (int v = 4; v <= mx; v += 4) { m << "|" << v << ":" << sign << v; last = v; }
            if (mx - last >= 3) m << "|" << mx << ":" << sign << mx;
            else if (mx != last) { m = m.upToLastOccurrenceOf("|", false, false); m << "|" << mx << ":" << sign << mx; }
            return m;
        };
        struct Kn { juce::Slider* s; juce::String marks; };
        for (auto& kn : { Kn { &vtLoCut, marksFor(18, "-") }, Kn { &vtLoBoost, marksFor(16, "+") }, Kn { &vtMid, marksFor(16, "-") },
                          Kn { &vtHiBoost, marksFor(14, "+") }, Kn { &vtHiCut, marksFor(14, "-") },
                          Kn { &vtHfQ, "0.6:0.6|1.0:1.0|1.4:1.4|1.7:1.7" }, Kn { &vtIn, "-9:-9|-6:-6|-3:-3|0:0|3:+3|6:+6|9:+9" } })
        {
            kn.s->getProperties().set("marks", kn.marks);
            kn.s->getProperties().set("inkcol", gold);
            kn.s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 18);
            kn.s->setColour(juce::Slider::textBoxTextColourId, juce::Colour((juce::uint32) gold));
            kn.s->setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x00000000));
            kn.s->setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0x33000000));
        }
        for (auto* l : { &vtLoCutLabel, &vtLoBoostLabel, &vtMidLabel, &vtHiBoostLabel, &vtHfQLabel, &vtHiCutLabel, &vtInLabel })
            l->setColour(juce::Label::textColourId, juce::Colour((juce::uint32) gold));
    }
    addAndMakeVisible(densAmt);
    addAndMakeVisible(densSpeedB);
    setupKnob(densAmt, densAmtLabel, "DENSITY", col::magenta);
    setupKnob(delayHigh, delayHighLabel, "HIGH CUT", col::teal);
    setupKnob(reverbLow, reverbLowLabel, "LOW CUT", col::magenta);
    setupKnob(reverbHigh, reverbHighLabel, "HIGH CUT", col::magenta);
    setupKnob(reverbPre, reverbPreLabel, "PRE-DLY", col::magenta);
    setupKnob(reverbDuck, reverbDuckLabel, "DUCK", col::magenta);
    for (auto* k : { &delayLow, &delayHigh, &reverbLow, &reverbHigh, &delayDuck, &reverbPre, &reverbDuck, &reverbSize, &reverbDecay })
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
    setupKnob(pultLowBoost, pultLowBoostLabel, "BOOST", col::amber, true);
    setupKnob(pultLowAtten, pultLowAttenLabel, "ATTEN", col::amber, true);
    setupKnob(pultHiBoost, pultHiBoostLabel, "BOOST", col::amber, true);
    setupKnob(pultHiBw, pultHiBwLabel, "BANDWIDTH", col::amber, true);
    setupKnob(pultHiAtten, pultHiAttenLabel, "ATTEN", col::amber, true);
    addAndMakeVisible(pultGraph);
    for (auto* k : { &pultLowBoost, &pultLowAtten, &pultHiBoost, &pultHiBw, &pultHiAtten })
    {
        k->getProperties().set("silver", false);
        k->getProperties().set("pultec", true);
        k->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 18);
    }
    {
        struct Sel { juce::Slider* s; const char* steps; };
        for (auto [s, steps] : { Sel { &pultLowFreqS, "20|30|60|100" }, Sel { &pultHiFreqS, "3|4|5|8|10|12|16" }, Sel { &pultAttFreqS, "5|10|20" } })
        {
            s->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s->setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
            s->setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            s->getProperties().set("pultec", true);
            s->getProperties().set("steps", steps);
            s->setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
            addAndMakeVisible(*s);
        }
        static const char* secNames[3] = { "LOW FREQUENCY  (CPS)", "HIGH FREQUENCY  (KCS)", "ATTEN SELECT  (KCS)" };
        for (int i = 0; i < 3; ++i)
        {
            pultSecLabel[i].setText(secNames[i], juce::dontSendNotification);
            pultSecLabel[i].setJustificationType(juce::Justification::centred);
            pultSecLabel[i].setFont(font(10.5f, true));
            pultSecLabel[i].setColour(juce::Label::textColourId, col::ink);
            addAndMakeVisible(pultSecLabel[i]);
        }
    }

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
    densAmtAttach = att("densAmt", densAmt);
    vtLoCutFAttach = att("vtLoCutF", vtLoCutF);
    vtLoBoostFAttach = att("vtLoBoostF", vtLoBoostF);
    vtMidFAttach = att("vtMidF", vtMidF);
    vtHiBoostFAttach = att("vtHiBoostF", vtHiBoostF);
    vtHiCutFAttach = att("vtHiCutF", vtHiCutF);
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
    reverbPreAttach = att("reverbPre", reverbPre);
    reverbDuckAttach = att("reverbDuck", reverbDuck);
    deessFreqAttach = att("deessFreq", deessFreq);
    pultLowFreqAttach = att("pultLowFreq", pultLowFreqS);
    pultHiFreqAttach = att("pultHiFreq", pultHiFreqS);
    pultAttFreqAttach = att("pultAttFreq", pultAttFreqS);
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
    {
        static const juce::StringArray lcF { "30 Hz", "40 Hz", "100 Hz", "400 Hz" };
        static const juce::StringArray lbF { "20 Hz", "40 Hz", "60 Hz", "100 Hz", "140 Hz" };
        static const juce::StringArray mF { "200 Hz", "300 Hz", "400 Hz", "500 Hz", "600 Hz", "700 Hz", "1.5 kHz", "3 kHz" };
        static const juce::StringArray hbF { "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" };
        static const juce::StringArray hcF { "1.7 kHz", "4 kHz", "10 kHz", "28 kHz" };
        auto steps = [](juce::Slider& s, const juce::StringArray& names) {
            fmt(s, [&names](double v) { return names[juce::jlimit(0, names.size() - 1, juce::roundToInt(v))]; },
                [&names](const juce::String& t) { return (double) juce::jmax(0, names.indexOf(t.trim())); });
        };
        steps(vtLoCutF, lcF); steps(vtLoBoostF, lbF); steps(vtMidF, mF); steps(vtHiBoostF, hbF); steps(vtHiCutF, hcF);
    }
    fmt(reverbPre, ms0, plain);
    for (auto* k : { &delayDuck, &densAmt, &reverbDuck })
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
    eqGraph.onToggleBig = [this] { eqBig = ! eqBig; resized(); repaint(); };
    addAndMakeVisible(eqExpand);
    eqExpand.setColour(juce::TextButton::buttonColourId, juce::Colour(0xcc131316));
    eqExpand.setColour(juce::TextButton::textColourOffId, col::text);
    eqExpand.onClick = [this] { eqBig = ! eqBig; resized(); repaint(); };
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
    static const float scales[5] = { 1.0f, 0.9f, 0.82f, 0.7f, 0.6f };
    {
        for (int i = 0; i < 5; ++i)
            scaleBox.addItem("SIZE " + juce::String(juce::roundToInt(scales[i] * 100.0f)) + " %", i + 1);
        scaleBox.setColour(juce::ComboBox::backgroundColourId, col::well);
        scaleBox.setColour(juce::ComboBox::textColourId, col::text);
        scaleBox.setColour(juce::ComboBox::outlineColourId, col::border);
        scaleBox.setColour(juce::ComboBox::arrowColourId, col::teal);
        scaleBox.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        const auto scaleFile = audioProcessor.presetFolder().getParentDirectory().getChildFile("ui_scale2.txt");   // archivo nuevo: así todos arrancan con el tamaño estándar nuevo
        int sel = 3;
        {
            // primera vez: tamaño estándar 82 % (entra en pantallas de 1470 px o más); si la pantalla es más chica, el siguiente que entre
            const auto* disp = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            if (disp != nullptr)
                for (int i = 2; i < 5; ++i)
                {
                    sel = i + 1;
                    if (1788.0f * scales[i] <= (float) disp->userArea.getWidth()) break;
                }
        }
        if (scaleFile.existsAsFile())
        {
            const float saved = scaleFile.loadFileAsString().trim().getFloatValue();
            for (int i = 0; i < 5; ++i) if (std::abs(scales[i] - saved) < 0.01f) sel = i + 1;
        }
        scaleBox.setSelectedId(sel, juce::dontSendNotification);
        curScale = scales[sel - 1];
        if (scaleFile.existsAsFile())
        {
            const float saved = scaleFile.loadFileAsString().trim().getFloatValue();
            if (saved >= 0.5f && saved <= 1.4f) { curScale = saved; if (sel == 0) scaleBox.setSelectedId(0, juce::dontSendNotification); }
        }
        {
            bool match = false;
            for (int i = 0; i < 5; ++i) if (std::abs(scales[i] - curScale) < 0.01f) match = true;
            if (! match) scaleBox.setSelectedId(0, juce::dontSendNotification);
        }
        scaleBox.onChange = [this, scaleFile] {
            const float sc = scales[juce::jlimit(0, 4, scaleBox.getSelectedId() - 1)];
            scaleFile.getParentDirectory().createDirectory();
            scaleFile.replaceWithText(juce::String(sc));
            curScale = sc;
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
    addAndMakeVisible(grip);
    grip.setMouseCursor(juce::MouseCursor::BottomRightCornerResizeCursor);
    grip.onDrag = [this](const juce::MouseEvent& e, int phase) {
        // tamaño libre: arrastrá la esquina de abajo a la derecha
        if (phase == 0) { gripStartScale = curScale; gripStartW = 1788.0f * gripStartScale; return; }
        const float dx = (float) (e.getScreenX() - e.getMouseDownScreenX());
        const float sc = juce::jlimit(0.5f, 1.4f, gripStartScale * (gripStartW + dx) / gripStartW);
        if (phase == 1 && std::abs(sc - curScale) >= 0.004f)
        {
            curScale = sc;
            setScaleFactor(sc);
            scaleBox.setSelectedId(0, juce::dontSendNotification);
        }
        if (phase == 2)
        {
            const auto f = audioProcessor.presetFolder().getParentDirectory().getChildFile("ui_scale2.txt");
            f.getParentDirectory().createDirectory();
            f.replaceWithText(juce::String(curScale));
        }
    };
    setSize(1788, 800);
    setScaleFactor(curScale);
    loadBarFrames();

    // carteles de ayuda (aparecen al dejar el mouse quieto sobre un control)
    setupTooltips();
    {
        const auto tipFile = audioProcessor.presetFolder().getParentDirectory().getChildFile("tooltips_off.txt");
        tipWin = std::make_unique<orv::OrvTooltipWindow>(this, 1500);
        tipWin->alwaysOn = &tipsBtn;
        tipWin->enabled = ! tipFile.existsAsFile();
        addAndMakeVisible(tipsBtn);
        auto paintTipsBtn = [this]
        {
            tipsBtn.setColour(juce::TextButton::buttonColourId, tipWin->enabled ? juce::Colour(0xff9061ff) : col::well);
            tipsBtn.setColour(juce::TextButton::textColourOffId, tipWin->enabled ? juce::Colours::white : col::dim);
            tipsBtn.repaint();
        };
        paintTipsBtn();
        tipsBtn.onClick = [this, tipFile, paintTipsBtn]
        {
            tipWin->enabled = ! tipWin->enabled;
            tipFile.getParentDirectory().createDirectory();
            if (tipWin->enabled) tipFile.deleteFile(); else tipFile.replaceWithText("off");
            tipWin->hideTip();
            paintTipsBtn();
        };
    }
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
    l.setFont(font(silver ? 12.0f : 11.0f, silver).withExtraKerningFactor(0.10f));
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
                                   &vtLoCutF, &vtLoBoostF, &vtMidF, &vtHiBoostF, &vtHiCutF });
    apply(densOn.getToggleState(), { &densAmt, &densAmtLabel, &densSpeedB });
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
                                       &reverbLow, &reverbLowLabel, &reverbHigh, &reverbHighLabel, &reverbPre, &reverbPreLabel, &reverbDuck, &reverbDuckLabel });
    if (! deessOn.getToggleState() && deessSolo.getToggleState())
    {
        deessSolo.setToggleState(false, juce::dontSendNotification);
        audioProcessor.deessListen = false;
    }
    apply(deessOn.getToggleState(), { &deessGraph, &deessSolo, &deessWide, &deessAmount, &deessAmountLabel, &deessFreq, &deessFreqLabel });
    apply(pultOn.getToggleState(), { &pultGraph, &pultLowFreqS, &pultHiFreqS, &pultAttFreqS, &pultSecLabel[0], &pultSecLabel[1], &pultSecLabel[2],
                                     &pultLowBoost, &pultLowBoostLabel, &pultLowAtten, &pultLowAttenLabel,
                                     &pultHiBoost, &pultHiBoostLabel, &pultHiBw, &pultHiBwLabel, &pultHiAtten, &pultHiAttenLabel });
    apply(laOn.getToggleState(), { &vuLA, &laGain, &laGainLabel, &laPeak, &laPeakLabel, &modeButtons });
}

void OhRightVoxAudioProcessorEditor::loadBarFrames()
{
    const auto sheet = juce::ImageFileFormat::loadFrom(OrvAssets::bar_png, (size_t) OrvAssets::bar_pngSize);
    if (! sheet.isValid()) return;
    const int w = sheet.getWidth(), h = 52, n = sheet.getHeight() / h;
    for (int f = 0; f < n; ++f)
    {
        juce::Image im(juce::Image::SingleChannel, w * 2, h, true);   // cuadro + su espejo, ya armado (dibujar es barato)
        juce::Image::BitmapData dst(im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto c = juce::Colour::fromRGBA(0, 0, 0, sheet.getPixelAt(x, f * h + y).getRed());
                dst.setPixelColour(x, y, c);
                dst.setPixelColour(2 * w - 1 - x, y, c);
            }
        barFrames.push_back(im);
    }
}

void OhRightVoxAudioProcessorEditor::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (e.y < 52) { barAnim = ! barAnim; repaint(0, 0, getWidth(), 52); }
}

void OhRightVoxAudioProcessorEditor::timerCallback()
{
    if (isShowing() && ++wireTick >= 2) { wireTick = 0; repaint(0, 49, getWidth(), 12); }
    if (barAnim && ! barFrames.empty() && isShowing() && ++barTick >= 2)
    {
        barTick = 0;
        barFrame = (barFrame + 1) % (int) barFrames.size();
        repaint(0, 0, getWidth(), 52);
    }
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

    inMeter.setLevels(inShown[0], inShown[1]);
    outMeter.setLevels(outShown[0], outShown[1]);
    vu1176.setGr(gr76Shown);
    vuLA.setGr(grLAShown);
    gateGraph.liveInDb = juce::jmax(inShown[0], inShown[1]);
    gateGraph.liveGrDb = audioProcessor.grGate.exchange(0.0f);
    gateGraph.repaint();
    ratioButtons.repaint();
    repaint(densRect);
    pultGraph.repaint();
    modeButtons.repaint();
    delayTypeList.repaint();
    reverbTypeList.repaint();
    eqGraph.repaint();
    refreshModuleLook();   // por si el DAW automatiza un botón
}

void OhRightVoxAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17171c), 0.0f, 0.0f, juce::Colour(0xff09090b), 0.0f, (float) getHeight(), false));
    g.fillAll();
    {   // viñeta: oscurece los bordes para que los paneles "floten" al centro
        juce::ColourGradient vg(juce::Colours::transparentBlack, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f,
                                juce::Colour(0x66000000), 0.0f, 0.0f, true);
        g.setGradientFill(vg);
        g.fillAll();
    }

    // barra de título
    g.setColour(juce::Colour(0xff0c0c0f));
    g.fillRect(0, 0, getWidth(), 52);
    {   // sombra de la barra superior sobre los paneles
        juce::ColourGradient sh(juce::Colour(0x99000000), 0.0f, 52.0f, juce::Colours::transparentBlack, 0.0f, 62.0f, false);
        g.setGradientFill(sh);
        g.fillRect(0, 53, getWidth(), 10);
    }
    if (barAnim && ! barFrames.empty())
    {
        g.setColour(juce::Colour(0xffb897ff));
        const auto& fr = barFrames[(size_t) barFrame];
        for (int x = 0; x < getWidth(); x += fr.getWidth())
            g.drawImageAt(fr, x, 0, true);
    }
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

    // hilo de señal: une los módulos en el orden real de la cadena; se ilumina entre módulos prendidos y lleva un pulso que sigue a la voz
    if (kShowSignalWire)
    {
        struct Node { float x; bool on; };
        const float cx1 = (float) gateRect.getX(), w1 = (float) gateRect.getWidth();
        const float cx8 = (float) delayRect.getX(), w8 = (float) delayRect.getWidth();
        const Node nodes[] = {
            { (float) inputRect.getCentreX(), true },
            { cx1 + w1 * 0.20f, ! gateBypass.getToggleState() },
            { cx1 + w1 * 0.50f, true },
            { cx1 + w1 * 0.80f, deessOn.getToggleState() },
            { (float) fetRect.getCentreX(), c76On.getToggleState() },
            { (float) pultRect.getCentreX(), pultOn.getToggleState() },
            { (float) densRect.getCentreX(), densOn.getToggleState() },
            { (float) vtRect.getCentreX(), vtOn.getToggleState() },
            { (float) optoRect.getCentreX(), laOn.getToggleState() },
            { (float) sfxRect.getCentreX(), sfxOn.getToggleState() },
            { cx8 + w8 * 0.30f, delayOn.getToggleState() },
            { cx8 + w8 * 0.70f, reverbOn.getToggleState() },
            { (float) outputRect.getCentreX(), true } };
        constexpr int nn = (int) (sizeof(nodes) / sizeof(nodes[0]));
        const float wy = 55.0f;
        const juce::Colour lit(0xff9061ff);
        for (int i = 0; i + 1 < nn; ++i)
        {
            const bool seg = nodes[i].on && nodes[i + 1].on && ! barBypassed();
            g.setColour(seg ? lit.withAlpha(0.28f) : juce::Colour(0x22ffffff));
            g.drawLine(nodes[i].x, wy, nodes[i + 1].x, wy, seg ? 3.0f : 1.0f);
            g.setColour(seg ? lit.brighter(0.4f) : juce::Colour(0x33ffffff));
            g.drawLine(nodes[i].x, wy, nodes[i + 1].x, wy, 1.0f);
        }
        for (int i = 0; i < nn; ++i)
        {
            const bool on = nodes[i].on && ! barBypassed();
            if (on) { g.setColour(lit.withAlpha(0.35f)); g.fillEllipse(nodes[i].x - 4.5f, wy - 4.5f, 9.0f, 9.0f); }
            g.setColour(on ? juce::Colours::white : juce::Colour(0xff4a4a54));
            g.fillEllipse(nodes[i].x - 2.2f, wy - 2.2f, 4.4f, 4.4f);
        }
        // pulso: viaja de INPUT a OUTPUT; cuanto más fuerte la voz, más brilla
        const float lvl = juce::jlimit(0.0f, 1.0f, (juce::jmax(inShown[0], inShown[1]) + 60.0f) / 40.0f);
        if (lvl > 0.02f && ! barBypassed())
        {
            const float ph = (float) (juce::Time::getMillisecondCounter() % 2600u) / 2600.0f;
            const float total = nodes[nn - 1].x - nodes[0].x;
            const float px = nodes[0].x + ph * total;
            juce::ColourGradient glow(juce::Colours::white.withAlpha(0.9f * lvl), px, wy, juce::Colours::transparentBlack, px - 26.0f, wy, false);
            g.setGradientFill(glow);
            g.fillRect(px - 26.0f, wy - 1.2f, 26.0f, 2.4f);
            g.setColour(juce::Colours::white.withAlpha(lvl));
            g.fillEllipse(px - 2.6f, wy - 2.6f, 5.2f, 5.2f);
        }
    }

    auto panel = [&](juce::Rectangle<int> ri, bool silver) {
        const auto r = ri.toFloat();
        for (int k = 5; k >= 1; --k)   // sombra proyectada: el panel queda levantado del fondo
        {
            g.setColour(juce::Colour((juce::uint8) 0, (juce::uint8) 0, (juce::uint8) 0, 0.13f));
            g.fillRoundedRectangle(r.expanded((float) k * 1.2f, (float) k * 1.2f).translated(0.0f, 2.5f + (float) k * 0.6f), 8.0f + (float) k);
        }
        if (silver)
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff1f2f4), r.getX(), r.getY(), juce::Colour(0xffa9aeb5), r.getRight(), r.getBottom(), false));
        else
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2f2f36), 0.0f, r.getY(), juce::Colour(0xff17171b), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle(r, 8.0f);
        // luz en el borde de arriba y sombra en el de abajo (bisel)
        {
            juce::ColourGradient hl(juce::Colours::white.withAlpha(silver ? 0.65f : 0.11f), 0.0f, r.getY(), juce::Colours::transparentWhite, 0.0f, r.getY() + 26.0f, false);
            g.setGradientFill(hl);
            g.fillRoundedRectangle(r.reduced(1.0f, 1.0f).withHeight(28.0f), 7.0f);
            juce::ColourGradient dk(juce::Colours::transparentBlack, 0.0f, r.getBottom() - 30.0f, juce::Colours::black.withAlpha(silver ? 0.16f : 0.30f), 0.0f, r.getBottom(), false);
            g.setGradientFill(dk);
            g.fillRoundedRectangle(r.reduced(1.0f).withTop(r.getBottom() - 30.0f), 7.0f);
        }
        g.setColour(silver ? juce::Colour(0xff6f757d) : juce::Colour(0xff060608));
        g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.2f);
        g.setColour(silver ? juce::Colours::white.withAlpha(0.55f) : juce::Colours::white.withAlpha(0.09f));
        g.drawRoundedRectangle(r.reduced(1.7f), 7.0f, 1.0f);
    };
    for (auto* r : { &inputRect, &gateRect, &eqRect, &deessRect, &fetRect, &densRect, &delayRect, &reverbRect, &sfxRect, &outputRect })
        panel(*r, false);
    panel(optoRect, true);
    {   // resplandor violeta suave en los módulos que están prendidos
        const juce::Colour vio(0xff9061ff);
        auto glow = [&](juce::Rectangle<int> ri, bool on) {
            if (! on || barBypassed()) return;
            const auto r = ri.toFloat();
            for (int k = 4; k >= 1; --k)
            {
                g.setColour(vio.withAlpha(0.05f + 0.02f * (float) (5 - k)));
                g.drawRoundedRectangle(r.expanded((float) k * 1.1f), 8.0f + (float) k, 1.6f);
            }
            g.setColour(vio.withAlpha(0.5f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.1f);
        };
        glow(gateRect, ! gateBypass.getToggleState());
        glow(deessRect, deessOn.getToggleState());
        glow(fetRect, c76On.getToggleState());
        glow(pultRect, pultOn.getToggleState());
        glow(densRect, densOn.getToggleState());
        glow(vtRect, vtOn.getToggleState());
        glow(optoRect, laOn.getToggleState());
        glow(sfxRect, sfxOn.getToggleState());
    }
    {   // TUBE-5: panel rojo con letras doradas
        const auto r = vtRect.toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff403b4a), r.getX(), r.getY(), juce::Colour(0xff26232d), r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(juce::Colour(0xff17151c));
        g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
        g.setColour(juce::Colour(0x33e3c27a));
        g.drawRoundedRectangle(r.reduced(4.0f), 6.0f, 1.0f);
    }
    {   // TUBE-1A: panel gris verdoso claro, estilo equalizador de válvulas clásico
        const auto r = pultRect.toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffdadcd2), r.getX(), r.getY(), juce::Colour(0xffb3b8ad), r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(juce::Colour(0xff7d8479));
        g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
        g.setColour(juce::Colour(0x44000000));
        for (int i = 1; i < 3; ++i)
            g.drawHorizontalLine(pultSecY[i] - 3, r.getX() + 10.0f, r.getRight() - 10.0f);
    }

    // títulos: los módulos con botón de encendido usan el espacio a la derecha del botón
    auto titleC = [&](juce::Rectangle<int> ri, const juce::String& t, juce::Colour c) {
        g.setColour(c); g.setFont(font(15.0f, false).withExtraKerningFactor(0.14f));
        g.drawText(t, ri.getX(), ri.getY() + 6, ri.getWidth(), 26, juce::Justification::centred);
    };
    auto titleP = [&](juce::Rectangle<int> ri, const juce::String& t, const juce::String& sub, juce::Colour c, juce::Colour subC) {
        g.setColour(c); g.setFont(font(sub.isEmpty() ? 14.0f : 13.0f, false).withExtraKerningFactor(0.14f));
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
    g.setFont(font(15.0f, false).withExtraKerningFactor(0.14f));
    g.drawText("NOISE GATE", gateRect.getX() + 14, gateRect.getY() + 6, 150, 26, juce::Justification::centredLeft);
    titleC(eqRect, "PARAMETRIC EQ", col::text);
    titleP(fetRect, "FET-76", "COMPRESSOR", c76On.getToggleState() ? col::text : col::off, subCol);
    titleP(vtRect, "TUBE-5 EQ", "VACUUM TUBE EQ", vtOn.getToggleState() ? juce::Colour(0xffe4def2) : juce::Colour(0xff8d8570), juce::Colour(0xffe4def2).withAlpha(0.7f));
    {   // DENSITY: lo que hace cada banda ahora mismo
        const bool on = densOn.getToggleState();
        const auto m = densRect;
        const float top0 = (float) m.getY() + 262.0f, hBar = 150.0f;
        const float mid = top0 + hBar * 0.5f;
        g.setFont(font(9.0f, true));
        static const char* names[3] = { "LOW", "MID", "HIGH" };
        for (int k = 0; k < 3; ++k)
        {
            const float bx = (float) m.getX() + 14.0f + (float) k * 30.0f;
            g.setColour(juce::Colour(0xff0d1014));
            g.fillRoundedRectangle(bx, top0, 22.0f, hBar, 4.0f);
            g.setColour(col::dim.withAlpha(0.5f));
            g.drawHorizontalLine((int) mid, bx, bx + 22.0f);
            const float db = on ? juce::jlimit(-18.0f, 18.0f, audioProcessor.densAct[k].load()) : 0.0f;
            const float len = std::abs(db) / 18.0f * (hBar * 0.5f - 2.0f);
            g.setColour((db >= 0.0f ? col::magenta : col::teal).withAlpha(on ? 0.95f : 0.3f));
            if (db >= 0.0f) g.fillRoundedRectangle(bx + 2.0f, mid - len, 18.0f, juce::jmax(1.0f, len), 2.0f);
            else            g.fillRoundedRectangle(bx + 2.0f, mid, 18.0f, juce::jmax(1.0f, len), 2.0f);
            g.setColour(col::dim);
            g.drawText(names[k], (int) bx - 4, (int) (top0 + hBar + 2.0f), 30, 12, juce::Justification::centred);
        }
        g.setColour(col::dim.withAlpha(0.8f));
        g.setFont(font(9.5f, false));
        g.drawFittedText(juce::String::fromUTF8("Arriba: sube lo suave.\nAbajo: baja lo fuerte.\nM\xc3\xa1s DENSITY = voz m\xc3\xa1s pareja y presente."),
                         m.getX() + 8, m.getBottom() - 112, m.getWidth() - 16, 54, juce::Justification::topLeft, 4);
        g.setColour(col::dim);
        g.setFont(font(9.0f, true));
        g.drawText("SPEED", m.getX(), m.getBottom() - 164, m.getWidth(), 12, juce::Justification::centred);
    }
    titleP(densRect, "DENSITY", "MULTIBAND", densOn.getToggleState() ? col::text : col::off, subCol);
    titleP(optoRect, "OPTO-2A", "COMPRESSOR", laOn.getToggleState() ? col::ink : juce::Colour(0xff7a828a), juce::Colour(0xff5d656d));
    titleP(deessRect, "DE-ESSER", "", deessOn.getToggleState() ? col::text : col::off, subCol);
    titleP(pultRect, "TUBE-1A EQ", "", pultOn.getToggleState() ? col::ink : juce::Colour(0xff7a828a), subCol);
    titleP(sfxRect, "SFX", "", sfxOn.getToggleState() ? col::text : col::off, subCol);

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
        g.setFont(font(14.0f, false).withExtraKerningFactor(0.14f));
        g.drawText(name, r.getX(), r.getY() + 6, r.getWidth(), 24, juce::Justification::centred);
    }
}

void OhRightVoxAudioProcessorEditor::resized()
{
    const int margin = 8, gap = 4, top = 58, h = getHeight() - top - 8;
    const int ex = juce::jmax(0, h - 606);   // espacio extra al agrandar la ventana
    const int widths[10] = { 104, 440, 168, 176, 112, 176, 160, 136, 184, 80 };
    int xs[10]; int x = margin;
    for (int i = 0; i < 10; ++i) { xs[i] = x; x += widths[i] + gap; }

    inputRect = { xs[0], top, widths[0], h };
    const int gateH = 130;
    gateRect = { xs[1], top, widths[1], gateH };
    deessRect = { xs[1], top + h - gateH, widths[1], gateH };
    eqRect = { xs[1], top + gateH + 4, widths[1], h - 2 * gateH - 8 };
    fetRect = { xs[2], top, widths[2], h };
    pultRect = { xs[3], top, widths[3], h };
    densRect = { xs[4], top, widths[4], h };
    vtRect = { xs[5], top, widths[5], h };
    optoRect = { xs[6], top, widths[6], h };
    sfxRect = { xs[7], top, widths[7], h };
    const int dH = (h - 6) / 2;
    delayRect = { xs[8], top, widths[8], dH };
    reverbRect = { xs[8], top + dH + 6, widths[8], h - dH - 6 };
    outputRect = { xs[9], top, widths[9], h };

    scaleBox.setBounds(168, 10, 120, 32);
    licenseButton.setBounds(296, 10, 150, 32);
    hqBtn.setBounds(audioProcessor.licensing.isEnabled() ? 454 : 296, 10, 78, 32);
    grip.setBounds(getWidth() - 22, getHeight() - 22, 22, 22);
    bypassAll.setBounds(getWidth() - 8 - 478 - 118, 10, 108, 32);
    tipsBtn.setBounds(getWidth() - 8 - 478 - 118 - 36, 10, 28, 32);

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
    gateGraph.setBounds(gateRect.getX() + 10, gateRect.getY() + 40, 150, 82);
    {
        juce::Slider* ks[3] = { &gateThr, &gateRel, &gateAtk };
        juce::Label* ls[3] = { &gateThrLabel, &gateRelLabel, &gateAtkLabel };
        for (int k = 0; k < 3; ++k)
        {
            const int kx = gateRect.getX() + 170 + k * 90;
            ls[k]->setBounds(kx, gateRect.getY() + 42, 90, 14);
            ks[k]->setBounds(kx, gateRect.getY() + 56, 90, 66);
        }
    }

    // PARAMETRIC EQ
    const int eqGraphH = eqRect.getHeight() - 34 - 166;
    if (eqBig)   // visor grande: tapa toda la zona de trabajo (doble clic en un lugar vacío para volver)
    {
        eqGraph.setBounds(margin, top, getWidth() - 2 * margin, h);
        eqGraph.toFront(false);
    }
    else eqGraph.setBounds(eqRect.getX() + 12, eqRect.getY() + 34, eqRect.getWidth() - 24, eqGraphH);
    eqExpand.setButtonText(eqBig ? "[ - ]" : "[ + ]");
    eqExpand.setBounds(eqGraph.getRight() - 44, eqGraph.getY() + 4, 40, 20);
    eqExpand.toFront(false);
    eqColor.setBounds(eqRect.getRight() - 84, eqRect.getY() + 8, 74, 24);
    hpfSlopeB.setBounds(eqRect.getX() + 12, eqRect.getY() + 8, 90, 24);
    {
        juce::Slider* ks[3] = { &eqFreq, &eqGain, &eqQ };
        juce::Label* ls[3] = { &eqFreqLabel, &eqGainLabel, &eqQLabel };
        const int kw = (eqRect.getWidth() - 24) / 3;
        for (int k = 0; k < 3; ++k)
        {
            ls[k]->setBounds(eqRect.getX() + 12 + k * kw, eqRect.getY() + 34 + eqGraphH + 6, kw, 16);
            ks[k]->setBounds(eqRect.getX() + 12 + k * kw, eqRect.getY() + 34 + eqGraphH + 22, kw, 138);
        }
    }

    // DE-ESSER (horizontal, igual que el gate)
    {
        const auto m = deessRect;
        deessOn.setBounds(m.getX() + 6, m.getY() + 7, 28, 28);
        deessSolo.setBounds(m.getRight() - 84, m.getY() + 8, 74, 24);
        deessWide.setBounds(m.getRight() - 162, m.getY() + 8, 74, 24);
        deessGraph.setBounds(m.getX() + 10, m.getY() + 40, 150, 82);
        juce::Slider* ks[2] = { &deessAmount, &deessFreq };
        juce::Label* ls[2] = { &deessAmountLabel, &deessFreqLabel };
        for (int k = 0; k < 2; ++k)
        {
            const int kx = m.getX() + 190 + k * 120;
            ls[k]->setBounds(kx, m.getY() + 42, 110, 14);
            ks[k]->setBounds(kx, m.getY() + 56, 110, 66);
        }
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

    // TUBE-5 EQ: perillas de pasos (frecuencia) + perillas de cantidad
    {
        const auto m = vtRect;
        vtOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        juce::Slider* fs[5] = { &vtLoCutF, &vtLoBoostF, &vtMidF, &vtHiBoostF, &vtHiCutF };
        juce::Slider* ks[5] = { &vtLoCut, &vtLoBoost, &vtMid, &vtHiBoost, &vtHiCut };
        juce::Label* ls[5] = { &vtLoCutLabel, &vtLoBoostLabel, &vtMidLabel, &vtHiBoostLabel, &vtHiCutLabel };
        const int rows = 6;
        const int rowH = (m.getHeight() - 44) / rows;
        const int kw = (m.getWidth() - 12) / 2;
        for (int i = 0; i < 5; ++i)
        {
            const int y = m.getY() + 42 + i * rowH;
            ls[i]->setBounds(m.getX() + 6, y, m.getWidth() - 12, 14);
            fs[i]->setBounds(m.getX() + 6, y + 14, kw, rowH - 16);
            ks[i]->setBounds(m.getX() + 6 + kw, y + 14, kw, rowH - 16);
        }
        {   // última fila: HF Q (ancho del high boost) e INPUT LEVEL (calor de la válvula)
            const int y = m.getY() + 42 + 5 * rowH;
            vtHfQLabel.setBounds(m.getX() + 6, y, kw, 14);
            vtHfQ.setBounds(m.getX() + 6, y + 14, kw, rowH - 16);
            vtInLabel.setBounds(m.getX() + 6 + kw, y, kw, 14);
            vtIn.setBounds(m.getX() + 6 + kw, y + 14, kw, rowH - 16);
        }
    }

    // DENSITY: una perilla grande, 3 barras en vivo (se dibujan en paint) y SPEED
    {
        const auto m = densRect;
        densOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        densAmtLabel.setBounds(m.getX() + 6, m.getY() + 44, m.getWidth() - 12, 14);
        densAmt.setBounds(m.getX() + 4, m.getY() + 58, m.getWidth() - 8, 190);
        densSpeedB.setBounds(m.getX() + 8, m.getBottom() - 150, m.getWidth() - 16, 28);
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

    // TUBE-1A EQ (estilo Pultec): selectores de frecuencia con valores impresos + perillas 0-10
    {
        const auto m = pultRect;
        pultOn.setBounds(m.getX() + 8, m.getY() + 7, 28, 28);
        const int graphH = 88;
        pultGraph.setBounds(m.getX() + 10, m.getY() + 40, m.getWidth() - 20, graphH);
        const int H = m.getHeight() - 46 - graphH - 4;
        const int gA = H * 33 / 100, gB = H * 33 / 100, gC = H - gA - gB;
        const int y0 = m.getY() + 42 + graphH + 4;
        const int gy[3] = { y0, y0 + gA, y0 + gA + gB };
        for (int i = 0; i < 3; ++i) { pultSecY[i] = gy[i]; pultSecLabel[i].setBounds(m.getX() + 4, gy[i] + 2, m.getWidth() - 8, 14); }
        const int kw = (m.getWidth() - 12) / 2;
        auto group = [&](int gi, int gh, juce::Slider& sel, juce::Slider& k1, juce::Label& l1, juce::Slider& k2, juce::Label& l2)
        {
            const int selH = (gh - 18) * 48 / 100;
            sel.setBounds(m.getX() + (m.getWidth() - 116) / 2, gy[gi] + 18, 116, selH);
            const int ry = gy[gi] + 18 + selH + 2;
            l1.setBounds(m.getX() + 6, ry, kw, 14);          k1.setBounds(m.getX() + 6, ry + 14, kw, gh - 18 - selH - 18);
            l2.setBounds(m.getX() + 6 + kw, ry, kw, 14);     k2.setBounds(m.getX() + 6 + kw, ry + 14, kw, gh - 18 - selH - 18);
        };
        group(0, gA, pultLowFreqS, pultLowBoost, pultLowBoostLabel, pultLowAtten, pultLowAttenLabel);
        group(1, gB, pultHiFreqS, pultHiBoost, pultHiBoostLabel, pultHiBw, pultHiBwLabel);
        // ATTEN SEL + ATTEN lado a lado
        const int ch = juce::jmin(gC - 22, 120);
        pultAttFreqS.setBounds(m.getX() + 4, gy[2] + 20, kw + 6, ch);
        pultHiAttenLabel.setBounds(m.getX() + 6 + kw, gy[2] + 20, kw, 14);
        pultHiAtten.setBounds(m.getX() + 6 + kw, gy[2] + 34, kw, ch - 14);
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
        delayTap.setBounds(m.getRight() - 52, m.getY() + 33, 44, 18);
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
        const int k3 = 60;
        reverbSizeLabel.setBounds(m.getX() + 4, m.getY() + 36, k3, 14);
        reverbSize.setBounds(m.getX() + 4, m.getY() + 50, k3, 84);
        reverbDecayLabel.setBounds(m.getX() + 64, m.getY() + 36, k3, 14);
        reverbDecay.setBounds(m.getX() + 64, m.getY() + 50, k3, 84);
        reverbPreLabel.setBounds(m.getX() + 124, m.getY() + 36, k3, 14);
        reverbPre.setBounds(m.getX() + 124, m.getY() + 50, k3, 84);
        reverbMixLabel.setBounds(m.getX() + 6, m.getY() + 138, kw, 14);
        reverbMix.setBounds(m.getX() + 6, m.getY() + 152, kw, 78);
        reverbTypeList.setBounds(m.getX() + 96, m.getY() + 154, m.getWidth() - 100, 76);
        reverbLowLabel.setBounds(m.getX() + 4, m.getY() + 236, k3, 14);
        reverbLow.setBounds(m.getX() + 4, m.getY() + 250, k3, m.getHeight() - 254);
        reverbHighLabel.setBounds(m.getX() + 64, m.getY() + 236, k3, 14);
        reverbHigh.setBounds(m.getX() + 64, m.getY() + 250, k3, m.getHeight() - 254);
        reverbDuckLabel.setBounds(m.getX() + 124, m.getY() + 236, k3, 14);
        reverbDuck.setBounds(m.getX() + 124, m.getY() + 250, k3, m.getHeight() - 254);
    }
}
