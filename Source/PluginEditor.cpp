#include "PluginEditor.h"
#include "OrvAssets.h"

static const int kTabOrder[13] = { 0, 1, 2, 12, 3, 4, 5, 6, 7, 8, 9, 10, 11 };   // orden visual de las pestañas (12 = SSL COMP)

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
    tip(eqGraph, "Clic en un lugar vacío: crea un punto. Doble clic en un punto: lo borra. Rueda sobre un punto: cambia su ancho (Q). Los rombos de las puntas son LOW CUT y HIGH CUT.");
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
    {
        static const char* tp2[10] = { "Qué tan a fondo trabajan las 3 bandas (100 % = como antes).", "Cuánto sube lo suave. 0 = no levanta nada.", "Cuánto baja lo fuerte. 0 = no baja nada.",
                                       "Mueve los dos umbrales: arriba comprime menos, abajo comprime más.", "Volumen de la banda de graves.", "Volumen de la banda de medios.", "Volumen de la banda de agudos.",
                                       "Dónde se cortan graves y medios.", "Dónde se cortan medios y agudos.", "Volumen de salida del efecto." };
        for (int i = 0; i < 10; ++i) tipL(dx[i], dxL[i], tp2[i]);
    }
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
      lpfSlopeB(p, "lpfSlope", juce::StringArray { "12", "24", "48" }, col::teal, false, 11.0f),
      eqTypeB(p, "eqMidType", juce::StringArray { "BELL", "LOW SHELF", "HIGH SHELF" }, col::teal, false, 10.0f),
      densSpeedB(p, "densSpeed", juce::StringArray { "FAST", "MED", "SLOW" }, col::magenta, false, 10.0f),
      sslRatioB(p, "sslRatio", juce::StringArray { "2", "4", "10" }, col::teal, false, 12.0f),
      sslAtkB(p, "sslAtk", juce::StringArray { "0.1", "0.3", "1", "3", "10", "30" }, col::teal, false, 12.0f),
      sslRelB(p, "sslRel", juce::StringArray { "0.1", "0.3", "0.6", "1.2", "AUTO" }, col::teal, false, 12.0f)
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
    setupPower(sslOn, col::teal);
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
    addAndMakeVisible(lpfSlopeB);
    addAndMakeVisible(eqTypeB);
    lpfSlopeB.tips = juce::StringArray {
        T("Corte de agudos suave: 12 dB por octava."),
        T("Corte de agudos más firme: 24 dB por octava."),
        T("Corte de agudos muy firme: 48 dB por octava.") };
    eqTypeB.tips = juce::StringArray {
        T("BELL: sube o baja una zona de frecuencias alrededor del punto."),
        T("LOW SHELF: sube o baja todos los graves desde este punto hacia abajo."),
        T("HIGH SHELF: sube o baja todos los agudos desde este punto hacia arriba.") };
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
    laGain.getProperties().set("silver", false); laPeak.getProperties().set("silver", false);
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
    {
        juce::String tipPending[10];
        static const char* nm[10] = { "DEPTH", "UPWARD", "DOWNWARD", "THRESHOLD", "LOW GAIN", "MID GAIN", "HIGH GAIN", "LOW X-OVER", "HIGH X-OVER", "OUTPUT" };
        static const char* tp[10] = { "Qué tan a fondo trabajan las 3 bandas (100 % = como antes).", "Cuánto sube lo suave. 0 = no levanta nada.", "Cuánto baja lo fuerte. 0 = no baja nada.",
                                      "Mueve los dos umbrales: arriba comprime menos, abajo comprime más.", "Volumen de la banda de graves.", "Volumen de la banda de medios.", "Volumen de la banda de agudos.",
                                      "Dónde se cortan graves y medios.", "Dónde se cortan medios y agudos.", "Volumen de salida del efecto." };
        for (int i = 0; i < 10; ++i) { setupKnob(dx[i], dxL[i], nm[i], col::magenta); tipPending[i] = T(tp[i]); }
    }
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
            pultSecLabel[i].setColour(juce::Label::textColourId, col::dim);
            addAndMakeVisible(pultSecLabel[i]);
        }
    }

    setupKnob(sslThr, sslThrLabel, "THRESHOLD", col::teal);
    setupKnob(sslMakeup, sslMakeupLabel, "MAKEUP", col::teal);
    setupKnob(sslMix, sslMixLabel, "MIX", col::teal);
    for (auto [l, t] : { std::pair<juce::Label*, const char*>{ &sslRatioLabel, "RATIO" }, { &sslAtkLabel, "ATTACK (ms)" }, { &sslRelLabel, "RELEASE (s)" } })
    {
        l->setText(t, juce::dontSendNotification); l->setJustificationType(juce::Justification::centred);
        l->setFont(font(11.0f, true)); l->setColour(juce::Label::textColourId, col::dim); addAndMakeVisible(*l);
    }
    addAndMakeVisible(vuSSL); addAndMakeVisible(sslRatioB); addAndMakeVisible(sslAtkB); addAndMakeVisible(sslRelB);
    sslOnA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(audioProcessor.parameters, "sslOn", sslOn);
    sslThrA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.parameters, "sslThr", sslThr);
    sslMakeupA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.parameters, "sslMakeup", sslMakeup);
    sslMixA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.parameters, "sslMix", sslMix);
    sslThr.setTooltip(T("Desde qué volumen empieza a comprimir. Más bajo = comprime más."));
    sslMakeup.setTooltip(T("Recupera el volumen que bajó el compresor."));
    sslMix.setTooltip(T("100 % = compresión normal. Menos = compresión paralela (queda más dinámica)."));
    sslRatioB.tips.add(T("Suave: 2 a 1.")); sslRatioB.tips.add(T("Medio: 4 a 1, el clásico para voces.")); sslRatioB.tips.add(T("Fuerte: 10 a 1, casi limita."));
    sslOn.setTooltip(T("Prende o apaga el compresor SSL."));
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
    {
        static const char* ids[10] = { "densDepth", "densUp", "densDown", "densThr", "densLowG", "densMidG", "densHighG", "densXLo", "densXHi", "densOut" };
        for (int i = 0; i < 10; ++i) dxA[i] = att(ids[i], dx[i]);
    }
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
    for (int i : { 0, 1, 2 }) fmt(dx[i], [](double v) { return juce::String(juce::roundToInt(v)) + " %"; }, plain);
    for (int i : { 3, 4, 5, 6, 9 }) fmt(dx[i], [](double v) { return juce::String(v, 1) + " dB"; }, plain);
    fmt(dx[7], [](double v) { return juce::String(juce::roundToInt(v)) + " Hz"; }, plain);
    fmt(dx[8], [](double v) { return juce::String(v / 1000.0, 2) + " kHz"; }, plain);
    fmt(inGain, dB1, plain);
    fmt(output, dB1, plain);
    fmt(gateThr, [](double v) { return juce::String(juce::roundToInt(v)) + " dB"; }, plain);
    fmt(gateRel, ms0, plain);
    fmt(gateAtk, [](double v) { return juce::String(v, 1) + " ms"; }, plain);
    fmt(sslThr, dB1, plain);
    fmt(sslMakeup, dB1, plain);
    fmt(sslMix, [](double v) { return juce::String(juce::roundToInt(v)) + " %"; }, plain);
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

    for (auto* b : { &sslOn, &gateBypass, &vtOn, &densOn, &c76On, &laOn, &deessOn, &pultOn, &delayOn, &reverbOn, &delaySync, &sfxOn })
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
    // ---- pestañas: todos los módulos pasan al "canvas" (tamaño original); la ventana muestra uno por vez, ampliado ----
    {
        barAnim = false;
        eqExpand.setVisible(false);
        const std::vector<juce::Component*> stay { &presetBox, &presetPrev, &presetNext, &presetSave, &presetDelete, &scaleBox, &licenseButton, &hqBtn, &grip, &bypassAll,
                                                   &inMeter, &outMeter, &inGain, &output, &inGainLabel, &outputLabel };
        std::vector<juce::Component*> move;
        for (int i = 0; i < getNumChildComponents(); ++i)
        {
            auto* c = getChildComponent(i);
            if (std::find(stay.begin(), stay.end(), c) == stay.end()) move.push_back(c);
        }
        addAndMakeVisible(view);
        view.addAndMakeVisible(canvas);
        for (auto* c : move) canvas.addChildComponent(c);
        canvas.setInterceptsMouseClicks(false, true);
        canvas.onPaint = [this](juce::Graphics& g) { paintCanvas(g); };
        autoPage = std::make_unique<orv::AutoMixPage>(audioProcessor);
        autoPage->onApplied = [this] { syncPresetBox(); refreshModuleLook(); selectEqNode(selectedNode); repaint(); };
        addAndMakeVisible(*autoPage);
        tabs.names = { "AUTO MIX", "GATE", "EQ", "SSL COMP", "DE-ESSER", "FET-76", "TUBE-1A", "DENSITY", "TUBE-5", "OPTO-2A", "SFX", "DELAY", "REVERB" };
        tabs.isOn = [this](int d) {
            const int i = kTabOrder[juce::jlimit(0, 12, d)];
            switch (i) {
                case 12: return sslOn.getToggleState();
                case 0: return ! barBypassed();
                case 1: return ! gateBypass.getToggleState();
                case 2: return true;
                case 3: return deessOn.getToggleState();
                case 4: return c76On.getToggleState();
                case 5: return pultOn.getToggleState();
                case 6: return densOn.getToggleState();
                case 7: return vtOn.getToggleState();
                case 8: return laOn.getToggleState();
                case 9: return sfxOn.getToggleState();
                case 10: return delayOn.getToggleState();
                default: return reverbOn.getToggleState();
            }
        };
        tabs.onSelect = [this](int d) { setTab(kTabOrder[juce::jlimit(0, 12, d)]); };
        addAndMakeVisible(tabs);
    }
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
    l.setColour(juce::Label::textColourId, col::dim);
    addAndMakeVisible(l);

    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f,
                          juce::MathConstants<float>::pi * 2.8f, true);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 22);
    s.setColour(juce::Slider::rotarySliderFillColourId, accent);
    if (silver)
    {
        s.getProperties().set("silver", true);
        s.setColour(juce::Slider::textBoxTextColourId, col::text);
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
    else   // los cortes solo tienen frecuencia
    {
        fmt(eqGain, [](double) { return juce::String("--"); }, plain);
        fmt(eqQ, [](double) { return juce::String("--"); }, plain);
    }
    for (auto* s : { &eqFreq, &eqGain, &eqQ })
        s->setColour(juce::Slider::rotarySliderFillColourId, n.colour);
    hpfSlopeB.setVisible(index == 0);
    lpfSlopeB.setVisible(index == EqGraph::numNodes - 1);
    eqTypeB.setVisible(EqGraph::isBand(index));
    if (EqGraph::isBand(index)) eqTypeB.setParamId(n.type);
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
    for (int i = 0; i < 10; ++i) apply(densOn.getToggleState(), { &dx[i], &dxL[i] });
    apply(sslOn.getToggleState(), { &vuSSL, &sslThr, &sslThrLabel, &sslMakeup, &sslMakeupLabel, &sslMix, &sslMixLabel, &sslRatioB, &sslAtkB, &sslRelB, &sslRatioLabel, &sslAtkLabel, &sslRelLabel });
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
    if (isShowing() && ++wireTick >= 6) { wireTick = 0; tabs.repaint(); }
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
    const float gSS = audioProcessor.grSSL.exchange(0.0f);
    grSSLShown = gSS > grSSLShown ? gSS : juce::jmax(gSS, grSSLShown - 0.8f);
    vuSSL.setGr(grSSLShown);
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
    if (curTab == 6) canvas.repaint();
    pultGraph.repaint();
    modeButtons.repaint();
    delayTypeList.repaint();
    reverbTypeList.repaint();
    eqGraph.repaint();
    refreshModuleLook();   // por si el DAW automatiza un botón
}


static const int kTabOrderDummy = 0;
static const char* const kTabTitle[13] = { "", "NOISE GATE", "PARAMETRIC EQ", "DE-ESSER", "FET-76", "TUBE-1A EQ", "DENSITY", "TUBE-5 EQ", "OPTO-2A", "SFX", "DELAY", "REVERB", "SSL COMP" };
static const char* const kTabInfo[13] = {
    "",
    "Corta el ruido de fondo y las respiraciones cuando no estás cantando. Si te come el final de las palabras, bajá THRESHOLD; si todavía se escucha ruido, subilo.",
    "Clic en un lugar vacío = punto nuevo (hasta 8).\nDoble clic en un punto = lo borra.\nRueda del mouse = ancho (Q).\nLos rombos de las puntas son LOW CUT y HIGH CUT (12, 24 o 48 dB por octava).\nClic derecho en un punto = escuchar solo esa zona.",
    "Baja las eses y las t cuando suenan filosas. AMOUNT es cuánto baja y FREQ dónde está la \"s\" de tu voz. Con 2 a 4 dB de reducción alcanza casi siempre.",
    "Compresor rápido, con carácter. Más INPUT = más compresión (mirá el medidor GAIN REDUCTION). Apuntá a 2–4 dB de reducción para no aplastar la voz.",
    "EQ de válvulas para sumar brillo y cuerpo sin que suene áspero. Subí BOOST de a poco; ATTEN calma lo filoso de los agudos.",
    "Parejiza la voz por bandas: sube lo suave y baja lo fuerte. Más DENSITY = voz más pareja y presente. SPEED decide qué tan rápido reacciona.",
    "EQ de válvulas con perillas de pasos. Sirve para el aire y la calidez finales de la voz.",
    "Compresor suave y musical. PEAK REDUCTION decide cuánto comprime y GAIN recupera volumen. No lo pases de 2–4 dB de reducción.",
    "Doubler, chorus y otras capas para ensanchar la voz. Subí el MIX de cada capa de a poco.",
    "Eco filtrado: LOW CUT y HIGH CUT lo dejan detrás de la voz y DUCK lo baja mientras cantás.",
    "Espacio. Elegí el tipo, ajustá SIZE y DECAY y subí el MIX. Filtrada y con DUCK queda limpia detrás de la voz.",
    "Compresor de canal tipo SSL: pega y controla la voz con un golpe rápido. Probá 4:1, ATTACK 1 o 3 y RELEASE AUTO, y bajá THRESHOLD hasta ver 2–4 dB de reducción." };

void OhRightVoxAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0a0a0c));
    // barra superior
    g.setColour(juce::Colour(0xff0c0c0f));
    g.fillRect(0, 0, getWidth(), 52);
    g.setColour(juce::Colour(0xff1f1f25));
    g.drawHorizontalLine(51, 0.0f, (float) getWidth());
    {
        const auto titleFont = font(26.0f, true).withExtraKerningFactor(0.34f);
        g.setFont(titleFont);
        const juce::String a = "OHRIGHT", b = "VOX";
        const float wa = juce::GlyphArrangement::getStringWidth(titleFont, a), wb = juce::GlyphArrangement::getStringWidth(titleFont, b);
        const float x0 = ((float) getWidth() - wa - wb) * 0.5f;
        g.setColour(juce::Colour(0xfff0f0f5));
        g.drawText(a, juce::Rectangle<float>(x0, 0.0f, wa + 4.0f, 52.0f), juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff9061ff));
        g.drawText(b, juce::Rectangle<float>(x0 + wa, 0.0f, wb + 4.0f, 52.0f), juce::Justification::centredLeft);
        g.setColour(col::dim);
        g.setFont(font(11.0f, false).withExtraKerningFactor(0.24f));
        g.drawText("BY OHRIGHTCLASS", 16, 0, 200, 52, juce::Justification::centredLeft);
    }
    // IN / OUT
    for (auto r : { juce::Rectangle<int>(8, 100, 104, 692), juce::Rectangle<int>(getWidth() - 8 - 104, 100, 104, 692) })
    {
        g.setColour(juce::Colour(0xff0e0e11)); g.fillRoundedRectangle(r.toFloat(), 3.0f);
        g.setColour(juce::Colour(0xff25252b)); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 3.0f, 1.0f);
    }
    g.setColour(col::dim); g.setFont(font(10.5f, false).withExtraKerningFactor(0.3f));
    g.drawText("IN", 8 + 14, 100 + 12, 60, 16, juce::Justification::centredLeft);
    g.drawText("OUT", getWidth() - 8 - 104 + 14, 100 + 12, 60, 16, juce::Justification::centredLeft);
}

void OhRightVoxAudioProcessorEditor::paintCanvas(juce::Graphics& g)
{
    const auto m = tabModuleRect(curTab);
    if (m.isEmpty()) return;
    const juce::Colour vio(0xff9061ff);
    const auto r = m.toFloat();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff141417), 0.0f, r.getY(), juce::Colour(0xff0e0e11), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(juce::Colour(0xff26262d));
    g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);

    bool on = true, hasBtn = true;
    switch (curTab)
    {
        case 1: on = ! gateBypass.getToggleState(); hasBtn = false; break;
        case 2: on = true; hasBtn = false; break;
        case 3: on = deessOn.getToggleState(); break;
        case 4: on = c76On.getToggleState(); break;
        case 12: on = sslOn.getToggleState(); break;
        case 5: on = pultOn.getToggleState(); break;
        case 6: on = densOn.getToggleState(); break;
        case 7: on = vtOn.getToggleState(); break;
        case 8: on = laOn.getToggleState(); break;
        case 9: on = sfxOn.getToggleState(); break;
        case 10: on = delayOn.getToggleState(); break;
        case 11: on = reverbOn.getToggleState(); break;
        default: break;
    }
    if (on && ! barBypassed())
    {
        g.setColour(vio.withAlpha(0.9f));
        g.fillRect(m.getX() + 1, m.getY(), m.getWidth() - 2, 2);
    }
    // título (a la derecha del botón de encendido si lo hay) + subtítulo
    static const char* const sub[13] = { "", "", "", "", "COMPRESSOR", "", "MULTIBAND", "VACUUM TUBE EQ", "COMPRESSOR", "", "", "", "CHANNEL COMPRESSOR" };
    g.setColour(on ? col::text : col::off);
    g.setFont(font(18.0f, false).withExtraKerningFactor(0.16f));
    const int tx = m.getX() + (hasBtn ? 54 : 24);
    g.drawText(juce::String(kTabTitle[curTab]), tx, m.getY() + 8, 320, 30, juce::Justification::centredLeft);
    if (sub[curTab][0] != 0)
    {
        g.setColour(col::dim); g.setFont(font(10.0f, true).withExtraKerningFactor(0.2f));
        g.drawText(sub[curTab], tx, m.getY() + 36, 320, 14, juce::Justification::centredLeft);
    }
    // línea de ayuda abajo
    g.setColour(col::dim.withAlpha(0.85f)); g.setFont(font(12.0f, false));
    juce::String help = juce::String::fromUTF8(kTabInfo[curTab]).replace("\n", juce::String::fromUTF8("   \xc2\xb7   "));
    g.drawFittedText(help, m.getX() + 24, m.getBottom() - 32, m.getWidth() - 48, 24, juce::Justification::centredLeft, 1);

    if (curTab == 5)   // TUBE-1A: separadores verticales
    {
        g.setColour(juce::Colour(0xff2a2a31));
        for (int i = 1; i < 3; ++i)
            g.drawVerticalLine(pultSecY[i] - 1, (float) m.getY() + 230.0f, (float) m.getBottom() - 44.0f);
    }
    if (curTab == 6)   // DENSITY: lo que hace cada banda ahora mismo
    {
        const auto b = densBars.translated(m.getX(), m.getY()).toFloat();
        const float top0 = b.getY() + 20.0f, hBar = b.getHeight() - 24.0f, mid = top0 + hBar * 0.5f;
        const float bw = juce::jmin(110.0f, b.getWidth() / 5.0f), gap = bw * 0.5f;
        const float x0 = b.getCentreX() - (3.0f * bw + 2.0f * gap) * 0.5f;
        static const char* names[3] = { "LOW", "MID", "HIGH" };
        g.setFont(font(12.0f, true).withExtraKerningFactor(0.2f));
        for (int k = 0; k < 3; ++k)
        {
            const float bx = x0 + (float) k * (bw + gap);
            g.setColour(juce::Colour(0xff0d1014));
            g.fillRoundedRectangle(bx, top0, bw, hBar, 5.0f);
            g.setColour(col::dim.withAlpha(0.5f));
            g.drawHorizontalLine((int) mid, bx, bx + bw);
            const float db = on ? juce::jlimit(-18.0f, 18.0f, audioProcessor.densAct[k].load()) : 0.0f;
            const float len = std::abs(db) / 18.0f * (hBar * 0.5f - 2.0f);
            g.setColour((db >= 0.0f ? col::magenta : col::teal).withAlpha(on ? 0.95f : 0.3f));
            if (db >= 0.0f) g.fillRoundedRectangle(bx + 3.0f, mid - len, bw - 6.0f, juce::jmax(1.0f, len), 3.0f);
            else            g.fillRoundedRectangle(bx + 3.0f, mid, bw - 6.0f, juce::jmax(1.0f, len), 3.0f);
        }
        g.setColour(col::dim); g.setFont(font(11.0f, true).withExtraKerningFactor(0.2f));
        g.drawText("SPEED", m.getRight() - 24 - 560, m.getY() + 64 + 6, 560, 14, juce::Justification::centred);
    }
}

void OhRightVoxAudioProcessorEditor::resized()
{
    contentArea = { 120, 100, getWidth() - 240, 692 };
    const int cw = contentArea.getWidth(), ch = contentArea.getHeight();
    // cada módulo ocupa TODA la pestaña; los que no están a la vista se estacionan fuera de pantalla
    auto at = [&](int t) { return juce::Rectangle<int>(curTab == t ? 0 : -20000, 0, cw, ch); };
    gateRect = at(1); eqRect = at(2); deessRect = at(3); fetRect = at(4); pultRect = at(5); densRect = at(6);
    vtRect = at(7); sslRect = at(12); optoRect = at(8); sfxRect = at(9); delayRect = at(10); reverbRect = at(11);
    inputRect = {}; outputRect = {};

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
    {
        const juce::Rectangle<int> sbL(8, 100, 104, 692), sbR(getWidth() - 8 - 104, 100, 104, 692);
        const int sx = 86;
        inMeter.setBounds(sbL.getX() + 4, sbL.getY() + 38, sbL.getWidth() - 8, 336 + sx);
        inGainLabel.setBounds(sbL.getX() + 2, sbL.getY() + 382 + sx, sbL.getWidth() - 4, 16);
        inGain.setBounds(sbL.getX() + 6, sbL.getY() + 400 + sx, sbL.getWidth() - 12, 196);
        outMeter.setBounds(sbR.getX() + 4, sbR.getY() + 38, sbR.getWidth() - 8, 336 + sx);
        outputLabel.setBounds(sbR.getX() + 2, sbR.getY() + 382 + sx, sbR.getWidth() - 4, 16);
        output.setBounds(sbR.getX() + 4, sbR.getY() + 400 + sx, sbR.getWidth() - 8, 196);
    }
    tabs.setBounds(0, 52, getWidth(), 42);

    const int PAD = 24, TOP = 64, BOT = 34;
    // filas de perillas repartidas parejo (cada celda: etiqueta arriba, perilla abajo)
    auto knobs = [&](juce::Rectangle<int> area, std::initializer_list<std::pair<juce::Label*, juce::Slider*>> items, int maxCell = 230)
    {
        const int n = (int) items.size();
        const int cell = juce::jmin(maxCell, area.getWidth() / juce::jmax(1, n));
        int x = area.getX() + (area.getWidth() - cell * n) / 2;
        for (auto& it : items)
        {
            it.first->setBounds(x, area.getY(), cell, 16);
            it.second->setBounds(x + 4, area.getY() + 18, cell - 8, area.getHeight() - 18);
            x += cell;
        }
    };
    auto body = [&](juce::Rectangle<int> m) { return juce::Rectangle<int>(m.getX() + PAD, m.getY() + TOP, m.getWidth() - 2 * PAD, m.getHeight() - TOP - BOT); };
    auto centred = [](juce::Rectangle<int> a, int maxH) { return a.withSizeKeepingCentre(a.getWidth(), juce::jmin(maxH, a.getHeight())); };

    // NOISE GATE: gráfico grande + 3 perillas
    {
        const auto m = gateRect;
        gateBypass.setBounds(m.getRight() - 98, m.getY() + 12, 74, 24);
        auto bd = body(m);
        gateGraph.setBounds(bd.removeFromLeft(bd.getWidth() * 56 / 100));
        bd.removeFromLeft(PAD);
        knobs(centred(bd, 330), { { &gateThrLabel, &gateThr }, { &gateRelLabel, &gateRel }, { &gateAtkLabel, &gateAtk } }, 210);
    }

    // PARAMETRIC EQ: gráfico a todo lo ancho + perillas del punto elegido
    {
        const auto m = eqRect;
        eqExpand.setBounds(0, 0, 0, 0);
        eqColor.setBounds(m.getRight() - 98, m.getY() + 12, 74, 24);
        hpfSlopeB.setBounds(m.getX() + 300, m.getY() + 12, 110, 28);
        lpfSlopeB.setBounds(m.getX() + 300, m.getY() + 12, 110, 28);
        eqTypeB.setBounds(m.getX() + 300, m.getY() + 12, 260, 28);
        auto bd = body(m);
        const auto kn = bd.removeFromBottom(205);
        bd.removeFromBottom(10);
        eqGraph.setBounds(bd);
        knobs(kn, { { &eqFreqLabel, &eqFreq }, { &eqGainLabel, &eqGain }, { &eqQLabel, &eqQ } }, 280);
    }

    // DE-ESSER: gráfico grande + AMOUNT / FREQ
    {
        const auto m = deessRect;
        deessOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        deessSolo.setBounds(m.getRight() - 98, m.getY() + 12, 74, 24);
        deessWide.setBounds(m.getRight() - 182, m.getY() + 12, 74, 24);
        auto bd = body(m);
        deessGraph.setBounds(bd.removeFromLeft(bd.getWidth() * 56 / 100));
        bd.removeFromLeft(PAD);
        knobs(centred(bd, 330), { { &deessAmountLabel, &deessAmount }, { &deessFreqLabel, &deessFreq } }, 250);
    }

    // SSL COMP: medidor grande + 3 perillas + botones RATIO / ATTACK / RELEASE
    {
        const auto m = sslRect;
        sslOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        vuSSL.setBounds(bd.removeFromLeft(bd.getWidth() * 36 / 100));
        bd.removeFromLeft(PAD * 2);
        knobs(bd.removeFromTop(bd.getHeight() * 50 / 100), { { &sslThrLabel, &sslThr }, { &sslMakeupLabel, &sslMakeup }, { &sslMixLabel, &sslMix } }, 230);
        bd.removeFromTop(14);
        const int rowH = (bd.getHeight() - 20) / 3;
        auto row = [&](juce::Label& l, juce::Component& b, int w) {
            l.setBounds(bd.getX(), bd.getY(), bd.getWidth(), 16);
            b.setBounds(bd.getX() + (bd.getWidth() - w) / 2, bd.getY() + 20, w, juce::jmin(52, rowH - 24));
            bd.removeFromTop(rowH);
        };
        row(sslRatioLabel, sslRatioB, juce::jmin(bd.getWidth(), 420));
        row(sslAtkLabel, sslAtkB, juce::jmin(bd.getWidth(), 600));
        row(sslRelLabel, sslRelB, juce::jmin(bd.getWidth(), 600));
    }

    // FET-76: medidor grande + 4 perillas + ratio
    {
        const auto m = fetRect;
        c76On.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        vu1176.setBounds(bd.removeFromLeft(bd.getWidth() * 36 / 100));
        bd.removeFromLeft(PAD * 2);
        knobs(bd.removeFromTop(bd.getHeight() * 58 / 100), { { &c76InLabel, &c76In }, { &c76OutLabel, &c76Out }, { &c76AtkLabel, &c76Atk }, { &c76RelLabel, &c76Rel } }, 230);
        bd.removeFromTop(14);
        ratioLabel.setBounds(bd.getX(), bd.getY(), bd.getWidth(), 16);
        ratioButtons.setBounds(bd.getX(), bd.getY() + 22, bd.getWidth(), juce::jmin(70, bd.getHeight() - 22));
    }

    // TUBE-5 EQ: una columna por banda (frecuencia arriba, cantidad abajo) + HF Q e INPUT
    {
        const auto m = vtRect;
        vtOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        const auto bd = body(m);
        const int cell = bd.getWidth() / 7, half = bd.getHeight() / 2;
        juce::Slider* fs[5] = { &vtLoCutF, &vtLoBoostF, &vtMidF, &vtHiBoostF, &vtHiCutF };
        juce::Slider* ks[5] = { &vtLoCut, &vtLoBoost, &vtMid, &vtHiBoost, &vtHiCut };
        juce::Label* ls[5] = { &vtLoCutLabel, &vtLoBoostLabel, &vtMidLabel, &vtHiBoostLabel, &vtHiCutLabel };
        for (int i = 0; i < 5; ++i)
        {
            const int x = bd.getX() + i * cell;
            ls[i]->setBounds(x, bd.getY(), cell, 16);
            fs[i]->setBounds(x + 4, bd.getY() + 18, cell - 8, half - 22);
            ks[i]->setBounds(x + 4, bd.getY() + half, cell - 8, half - 4);
        }
        vtHfQLabel.setBounds(bd.getX() + 5 * cell, bd.getY(), cell, 16);
        vtHfQ.setBounds(bd.getX() + 5 * cell + 4, bd.getY() + 18, cell - 8, half - 22);
        vtInLabel.setBounds(bd.getX() + 6 * cell, bd.getY(), cell, 16);
        vtIn.setBounds(bd.getX() + 6 * cell + 4, bd.getY() + 18, cell - 8, half - 22);
    }

    // DENSITY (tipo OTT): perilla grande + barras en vivo con ganancia por banda + panel de controles
    {
        const auto m = densRect;
        densOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        auto left = bd.removeFromLeft(310);
        densAmtLabel.setBounds(left.getX(), left.getY(), left.getWidth(), 16);
        densAmt.setBounds(left.getX(), left.getY() + 18, left.getWidth(), left.getHeight() - 18);
        auto right = bd.removeFromRight(560);
        bd.removeFromRight(PAD);
        bd.removeFromLeft(PAD);
        // panel derecho: SPEED arriba, 2 filas de 4 perillas
        densSpeedB.setBounds(right.getX() + (right.getWidth() - 360) / 2, right.getY() + 22, 360, 40);
        right.removeFromTop(78);
        const int rowH = right.getHeight() / 2;
        knobs(right.removeFromTop(rowH - 16), { { &dxL[0], &dx[0] }, { &dxL[1], &dx[1] }, { &dxL[2], &dx[2] }, { &dxL[3], &dx[3] } }, 140);
        right.removeFromTop(16);
        knobs(right, { { &dxL[7], &dx[7] }, { &dxL[8], &dx[8] }, { &dxL[9], &dx[9] } }, 140);
        // centro: barras + una perilla de ganancia por banda debajo
        const int kh = 150;
        densBars = bd.withTrimmedBottom(kh + 10).translated(-m.getX(), -m.getY());
        const float bw = juce::jmin(110.0f, (float) bd.getWidth() / 5.0f), gp = bw * 0.5f;
        const float x0 = (float) bd.getCentreX() - (3.0f * bw + 2.0f * gp) * 0.5f;
        for (int k = 0; k < 3; ++k)
        {
            const int cx = (int) (x0 + (float) k * (bw + gp) + bw * 0.5f), cw = (int) juce::jmax(bw, 100.0f);
            dxL[4 + k].setBounds(cx - cw / 2, bd.getBottom() - kh, cw, 16);
            dx[4 + k].setBounds(cx - cw / 2, bd.getBottom() - kh + 18, cw, kh - 18);
        }
    }

    // OPTO-2A: VU grande + GAIN / PEAK REDUCTION + modo
    {
        const auto m = optoRect;
        laOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        vuLA.setBounds(bd.removeFromLeft(bd.getWidth() * 38 / 100));
        bd.removeFromLeft(PAD * 2);
        auto kn = bd.removeFromTop(bd.getHeight() * 72 / 100);
        knobs(kn, { { &laGainLabel, &laGain }, { &laPeakLabel, &laPeak } }, 320);
        bd.removeFromTop(16);
        modeButtons.setBounds(bd.getX() + (bd.getWidth() - 400) / 2, bd.getY(), 400, juce::jmin(56, bd.getHeight()));
    }

    // TUBE-1A EQ: gráfico arriba + 3 secciones lado a lado
    {
        const auto m = pultRect;
        pultOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        pultGraph.setBounds(bd.removeFromTop(150));
        bd.removeFromTop(14);
        const int colW = bd.getWidth() / 3;
        for (int i = 0; i < 3; ++i)
        {
            pultSecY[i] = bd.getX() + i * colW;   // (x de cada columna)
            pultSecLabel[i].setBounds(pultSecY[i] + 10, bd.getY(), colW - 20, 16);
        }
        auto column = [&](int ci, juce::Slider& sel, juce::Label* l1, juce::Slider* k1, juce::Label* l2, juce::Slider* k2)
        {
            auto c = juce::Rectangle<int>(pultSecY[ci] + 10, bd.getY() + 22, colW - 20, bd.getHeight() - 22);
            const int selH = c.getHeight() * 46 / 100;
            sel.setBounds(c.getX() + (c.getWidth() - 170) / 2, c.getY(), 170, selH);
            c.removeFromTop(selH + 4);
            if (l2 != nullptr) knobs(c, { { l1, k1 }, { l2, k2 } }, 200);
            else knobs(c, { { l1, k1 } }, 200);
        };
        column(0, pultLowFreqS, &pultLowBoostLabel, &pultLowBoost, &pultLowAttenLabel, &pultLowAtten);
        column(1, pultHiFreqS, &pultHiBoostLabel, &pultHiBoost, &pultHiBwLabel, &pultHiBw);
        column(2, pultAttFreqS, &pultHiAttenLabel, &pultHiAtten, nullptr, nullptr);
    }

    // SFX: 7 capas con su MIX a la izquierda + 3 perillas a la derecha
    {
        const auto m = sfxRect;
        sfxOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        auto left = bd.removeFromLeft(bd.getWidth() * 54 / 100);
        bd.removeFromLeft(PAD * 2);
        sfxDry.setBounds(left.getX(), left.getY(), 260, 34);
        left.removeFromTop(48);
        const int rowH = left.getHeight() / 7;
        for (int i = 0; i < 7; ++i)
        {
            const int y = left.getY() + i * rowH;
            sfxBtn[i].setBounds(left.getX(), y + (rowH - 42) / 2, 170, 42);
            sfxMix[i].setBounds(left.getX() + 190, y + (rowH - 36) / 2, left.getWidth() - 190, 36);
        }
        knobs(centred(bd, 340), { { &sfxP2Label, &sfxP2 }, { &sfxP3Label, &sfxP3 }, { &sfxToneLabel, &sfxTone } }, 230);
    }

    // DELAY: tipos a la izquierda, 6 perillas en fila
    {
        const auto m = delayRect;
        delayOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        delaySync.setBounds(m.getRight() - 98, m.getY() + 12, 74, 24);
        delayTap.setBounds(m.getRight() - 170, m.getY() + 12, 60, 24);
        auto bd = body(m);
        auto left = bd.removeFromLeft(230);
        delayTypeList.setBounds(centred(left, 220));
        bd.removeFromLeft(PAD);
        delayDivLabel.setBounds(delayTimeLabel.getBounds());
        knobs(centred(bd, 340), { { &delayTimeLabel, &delayTime }, { &delayFeedbackLabel, &delayFeedback }, { &delayMixLabel, &delayMix },
                                  { &delayLowLabel, &delayLow }, { &delayHighLabel, &delayHigh }, { &delayDuckLabel, &delayDuck } }, 210);
        delayDiv.setBounds(delayTime.getBounds());
        delayDivLabel.setBounds(delayTimeLabel.getBounds());
    }

    // REVERB: tipos a la izquierda, 7 perillas en fila
    {
        const auto m = reverbRect;
        reverbOn.setBounds(m.getX() + 14, m.getY() + 10, 28, 28);
        auto bd = body(m);
        auto left = bd.removeFromLeft(230);
        reverbTypeList.setBounds(centred(left, 220));
        bd.removeFromLeft(PAD);
        knobs(centred(bd, 340), { { &reverbSizeLabel, &reverbSize }, { &reverbDecayLabel, &reverbDecay }, { &reverbPreLabel, &reverbPre }, { &reverbMixLabel, &reverbMix },
                                  { &reverbLowLabel, &reverbLow }, { &reverbHighLabel, &reverbHigh }, { &reverbDuckLabel, &reverbDuck } }, 200);
    }
    layoutStage();
}

juce::Rectangle<int> OhRightVoxAudioProcessorEditor::tabModuleRect(int tab) const
{
    switch (tab)
    {
        case 1: return gateRect;
        case 2: return eqRect;
        case 3: return deessRect;
        case 4: return fetRect;
        case 12: return sslRect;
        case 5: return pultRect;
        case 6: return densRect;
        case 7: return vtRect;
        case 8: return optoRect;
        case 9: return sfxRect;
        case 10: return delayRect;
        case 11: return reverbRect;
        default: return {};
    }
}

void OhRightVoxAudioProcessorEditor::setTab(int t)
{
    curTab = juce::jlimit(0, 12, t);
    for (int d = 0; d < 13; ++d) if (kTabOrder[d] == curTab) tabs.selected = d;
    tabs.repaint();
    resized();
    repaint();
}

void OhRightVoxAudioProcessorEditor::layoutStage()
{
    if (autoPage == nullptr) return;
    const bool isAuto = curTab == 0;
    autoPage->setVisible(isAuto);
    view.setVisible(! isAuto);
    if (isAuto) { autoPage->setBounds(contentArea); infoCard = {}; return; }
    view.setBounds(contentArea);
    canvas.setTransform(juce::AffineTransform());
    canvas.setBounds(0, 0, contentArea.getWidth(), contentArea.getHeight());
    infoCard = {};
}
