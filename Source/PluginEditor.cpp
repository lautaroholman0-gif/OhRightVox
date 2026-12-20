#include "PluginEditor.h"
#include "MatchPage.h"

#if ! JUCE_MAC
void orvStartDictation() {}
#endif

namespace
{
    constexpr int W = 1180, H = 760;
    const juce::Rectangle<int> pageArea { 240, 112, 900, 540 };

    juce::StringArray L10() { return { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" }; }

    juce::String norm (juce::String s)
    {
        s = s.toLowerCase();
        const char* from[] = { "á", "é", "í", "ó", "ú", "ñ", "ü" };
        const char* to[]   = { "a", "e", "i", "o", "u", "n", "u" };
        for (int i = 0; i < 7; ++i) s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
        juce::String out;
        for (auto c : s) out << (juce::CharacterFunctions::isLetterOrDigit (c) ? c : juce::juce_wchar (' '));
        return " " + out.trim().replace ("  ", " ") + " ";
    }

    // alias de artistas y canciones → nombre del preset
    struct Alias { const char* key; const char* preset; };
    const Alias aliases[] = {
        { "ian", "1AN" }, { "peep", "PEEP SHOW" }, { "xxx", "TRIPLE X" }, { "x tentacion", "TRIPLE X" }, { "yeat", "TWIZZY" }, { "twizzy", "TWIZZY" },
        { "brakence", "BRAKE" }, { "lithe", "LITH" }, { "esdeekid", "ES DEE" }, { "es dee", "ES DEE" }, { "bieber", "YUKON NIGHTS" }, { "yukon", "YUKON NIGHTS" },
        { "joji", "PINK GUY" }, { "pink guy", "PINK GUY" },
        { "default", "Default" }, { "por defecto", "Default" }, { "normal", "Default" }, { "inicial", "Default" }, { "limpio", "Default" } };

    int moduleFromText (const juce::String& t)
    {
        struct M { const char* k; int id; };
        static const M ms[] = { { "eq", OhRightVoxAudioProcessor::M_EQ }, { "ecualizador", OhRightVoxAudioProcessor::M_EQ },
            { "bus", OhRightVoxAudioProcessor::M_BUS }, { "vox", OhRightVoxAudioProcessor::M_BUS }, { "compresor de voz", OhRightVoxAudioProcessor::M_BUS },
            { "de esser", OhRightVoxAudioProcessor::M_DEESS }, { "deesser", OhRightVoxAudioProcessor::M_DEESS }, { "eses", OhRightVoxAudioProcessor::M_DEESS },
            { "fet", OhRightVoxAudioProcessor::M_FET }, { "1176", OhRightVoxAudioProcessor::M_FET },
            { "tube 1a", OhRightVoxAudioProcessor::M_PULT }, { "pultec", OhRightVoxAudioProcessor::M_PULT },
            { "multi", OhRightVoxAudioProcessor::M_DENS }, { "ott", OhRightVoxAudioProcessor::M_DENS },
            { "tube 5", OhRightVoxAudioProcessor::M_VT }, { "vt 5", OhRightVoxAudioProcessor::M_VT },
            { "opto", OhRightVoxAudioProcessor::M_LA }, { "la 2a", OhRightVoxAudioProcessor::M_LA },
            { "air", OhRightVoxAudioProcessor::M_AIR }, { "aire", OhRightVoxAudioProcessor::M_AIR },
            { "ruby", OhRightVoxAudioProcessor::M_VT },
            { "reverb", 20 }, { "delay", 21 }, { "doubler", 22 }, { "sfx", 22 } };
        for (auto& m : ms) if (t.contains (" " + juce::String (m.k) + " ")) return m.id;
        return -100;
    }
}

namespace
{
    // texto del valor de un parámetro: pocos decimales y la unidad que corresponde
    juce::String valueTextFor (juce::RangedAudioParameter* prm, const juce::String& id)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (prm)) return c->getCurrentChoiceName();
        if (auto* b = dynamic_cast<juce::AudioParameterBool*> (prm)) return b->get() ? "ON" : "OFF";
        const float v = prm->convertFrom0to1 (prm->getValue());
        auto num = [] (float x) { const float a = std::abs (x); return juce::String (x, a >= 100.0f ? 0 : (a >= 10.0f ? 1 : 2)); };
        const auto l = id.toLowerCase();
        if (l.endsWith ("freq") || l.endsWith ("hff") || l.endsWith ("hmff") || l.endsWith ("lmff") || l.endsWith ("lff") || l == "delaylow" || l == "delayhigh" || l == "reverblow" || l == "reverbhigh")
            return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        // FET-76: los números del equipo (perilla 1..7) y el valor real
        if (l == "c76in" || l == "nyin") return juce::String (-48.0f + 0.48f * v, 1) + " dB";
        if (l == "c76atk" || l == "nyatk") return juce::String (1.0f + 6.0f * std::log (v / 0.8f) / std::log (0.025f), 1) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + num (v * 1000.0f) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb5s"));
        if (l == "c76rel" || l == "nyrel") return juce::String (1.0f + 6.0f * std::log (v / 1100.0f) / std::log (50.0f / 1100.0f), 1) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + num (v) + " ms";
        // OPTO-2A: GAIN como el equipo (número de la perilla y la ganancia real)
        if (l == "lagain") { const float d = 7.94f + 0.4515f * (v - 30.0f); return juce::String (v, 1) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + (d >= 0.0f ? "+" : "") + juce::String (d, 1) + " dB"; }
        if (l == "deessthr") return juce::String (v, 1) + " dB";
        if (l == "vxcomp") return v < 0.05 ? juce::String ("OFF") : "-" + juce::String (v, 1) + " dB";
        if (l == "vxgain") return juce::String (v, 1) + " dB";
        if (l == "vxgate") return v <= -79.5 ? juce::String ("OFF") : juce::String (v, 1) + " dB";
        if (l == "deessrange") return "-" + juce::String (v, 1) + " dB";
        if (l == "delaytime" || l == "reverbpre" || l == "gaterel" || l == "gateatk") return num (v) + " ms";
        if (l == "busrel") return num (v) + " s";
        if (l == "sfxpitchsemi") { const int st = juce::roundToInt (v); return st == -12 ? juce::String ("-1 OCT") : st == 12 ? juce::String ("+1 OCT") : (st > 0 ? "+" : "") + juce::String (st) + " st"; }
        if (l == "stackdetune") return num (v) + " ct";
        if (l == "stacktime") return num (v) + " ms";
        if (l == "stacklow") return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        if (l == "stackwidth") return juce::String (juce::roundToInt (v)) + " %";
        if (l == "busratio") return v >= 19.9f ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1")) : num (v) + ":1";
        if (l.contains ("gain") || l == "output" || l.endsWith ("out") || l.endsWith ("thr") || l == "prehf" || l == "premid" || l == "prelf"
            || l == "bushf" || l == "bushmf" || l == "buslmf" || l == "buslf" || l == "airtrim" || l == "vtin" || l.endsWith ("g"))
            return (v > 0.04f ? "+" : "") + num (v) + " dB";
        if (l.endsWith ("mix") || l == "reverbsize" || l == "reverbdecay" || l == "delayfeedback" || l.startsWith ("sfxp") || l == "sfxtone")
            return juce::String (juce::roundToInt (v * (prm->getNormalisableRange().end <= 1.01f ? 100.0f : 1.0f))) + " %";
        return num (v);
    }
}

//==============================================================================
pui::PKnob& ModulePage::knob (const char* id, const juce::String& label, juce::StringArray scale, int x, int y, int w, int h, bool stepped, float a0, float sweep)
{
    auto k = std::make_unique<pui::PKnob> (label, scale, a0, sweep);
    k->setName (id);
    k->stepped = stepped;
    k->setBounds (x, y, w, h);
    addAndMakeVisible (*k);
    sas.push_back (std::make_unique<SA> (proc.parameters, id, *k));
    if (auto* prm = proc.parameters.getParameter (id)) k->setDefaultFrom (*prm);
    if (auto* prm = proc.parameters.getParameter (id))
        k->valueText = [prm, sid = juce::String (id)] (double) { return valueTextFor (prm, sid); };
    if (juce::String (id) == "reverbDecay")   // el decay se muestra en segundos reales (depende del tipo)
        if (auto* prm = proc.parameters.getParameter (id))
            k->valueText = [prm, &p = proc] (double) {
                const int ty = juce::roundToInt (p.parameters.getRawParameterValue ("reverbType")->load());
                return juce::String (OhRightVoxAudioProcessor::reverbSeconds (ty, prm->convertFrom0to1 (prm->getValue())), 2) + " s"; };
    auto& ref = *k;
    comps.push_back (std::move (k));
    return ref;
}

pui::PButton& ModulePage::toggle (const char* id, const juce::String& text, int x, int y, int w, int h)
{
    auto b = std::make_unique<pui::PButton> (text);
    b->setBounds (x, y, w, h);
    addAndMakeVisible (*b);
    bas.push_back (std::make_unique<BA> (proc.parameters, id, *b));
    auto& ref = *b;
    comps.push_back (std::move (b));
    return ref;
}

pui::PChoice& ModulePage::choice (const char* id, juce::StringArray labels, int x, int y, int w, int h, bool vertical)
{
    auto c = std::make_unique<pui::PChoice> (*proc.parameters.getParameter (id), labels, vertical);
    c->setBounds (x, y, w, h);
    addAndMakeVisible (*c);
    auto& ref = *c;
    comps.push_back (std::move (c));
    return ref;
}

pui::PVu& ModulePage::vu (const juce::String& label, juce::StringArray scale, float maxDb, std::function<float()> src, int x, int y, int w, int h)
{
    auto v = std::make_unique<pui::PVu> (label, scale, maxDb);
    v->setBounds (x, y, w, h);
    addAndMakeVisible (*v);
    vus.push_back ({ v.get(), std::move (src) });
    auto& ref = *v;
    comps.push_back (std::move (v));
    return ref;
}

ModulePage::ModulePage (OhRightVoxAudioProcessor& p, int id) : pageId (id), proc (p)
{
    setSize (pageArea.getWidth(), pageArea.getHeight());
    build (id);
}

void ModulePage::build (int id)
{
    using P = OhRightVoxAudioProcessor;
    auto takeGr = [] (std::atomic<float>& a) { return [&a] { const float v = a.load(); a.store (0.0f); return v; }; };
    const juce::StringArray pm12 { "-12", "", "-6", "", "0", "", "+6", "", "+12" };
    const juce::StringArray pct { "0", "", "", "", "50", "", "", "", "100" };

    if (const char* on = (id >= 0 && id < P::M_COUNT) ? P::moduleOnParam (id) : (id == 20 ? "reverbOn" : id == 21 ? "delayOn" : id == 22 ? "sfxOn" : id == 23 ? "stackOn" : nullptr))
        toggle (on, "ON", 800, 18, 70, 24);

    switch (id)
    {
        case -1:   // INICIO: el anillo ocupa el centro; a la derecha, entrada / salida / gate
            title = ""; sub = "";
            knob ("inGain", "INPUT", { "-24", "", "-12", "", "0", "", "+12", "", "+24" }, 740, 20, 150, 150);
            knob ("output", "OUTPUT", { "-18", "", "", "0", "", "+12" }, 740, 190, 150, 150);
            knob ("gateThr", "GATE", { "-80", "", "", "", "-10" }, 740, 360, 150, 130);
            toggle ("gateBypass", "SIN GATE", 755, 500, 120, 24);
            break;

        case P::M_PRE:
        {
            title = "PRE-73"; sub = juce::String (juce::CharPointer_UTF8 ("MIC/LINE AMP + EQ · CLASE A"));
            auto& mic = knob ("preMic", juce::String (juce::CharPointer_UTF8 ("INPUT · MIC")), { "-80", "-75", "-70", "-65", "-60", "-55", "-50", "-45", "-40", "-35", "-30", "-25", "-20" }, 30, 80, 280, 320, true, -240.0f, 300.0f);
            auto& line = knob ("preLine", juce::String (juce::CharPointer_UTF8 ("INPUT · LINE")), { "-20", "-15", "-10", "-5", "0", "+5", "+10" }, 30, 80, 280, 320, true, -210.0f, 240.0f);
            mic.radiusScale = line.radiusScale = 0.92f;
            choice ("preSrc", { "MIC", "LINE" }, 70, 420, 200, 26);
            knob ("preHf", "HF 12 kHz", { "-16", "", "", "", "0", "", "", "", "+16" }, 350, 80, 140, 160);
            knob ("preMidF", juce::String (juce::CharPointer_UTF8 ("MID · kHz")), { "OFF", ".36", ".7", "1.6", "3.2", "4.8", "7.2" }, 510, 80, 150, 160, true, -210.0f, 240.0f);
            knob ("preLfF", juce::String (juce::CharPointer_UTF8 ("LF · Hz")), { "OFF", "35", "60", "110", "220" }, 680, 80, 150, 160, true, -200.0f, 220.0f);
            knob ("preHpf", juce::String (juce::CharPointer_UTF8 ("HPF · Hz")), { "OFF", "50", "80", "160", "300" }, 350, 270, 140, 160, true, -200.0f, 220.0f);
            knob ("preMid", "MID GAIN", { "-18", "", "", "", "0", "", "", "", "+18" }, 515, 270, 140, 150);
            knob ("preLf", "LF GAIN", { "-16", "", "", "", "0", "", "", "", "+16" }, 685, 270, 140, 150);
            toggle ("preEq", "EQ IN", 845, 90, 50, 26);
            toggle ("prePhase", juce::String (juce::CharPointer_UTF8 ("Ø")), 845, 124, 50, 26);
            toggle ("prePad", "PAD", 845, 158, 50, 26);
            knob ("preOut", "OUTPUT", { "-24", "", "", "", "0", "+10" }, 812, 310, 90, 150);
            extraMeters = [this, &mic, &line]
            {
                const bool isMic = proc.parameters.getRawParameterValue ("preSrc")->load() < 0.5f;
                mic.setVisible (isMic); line.setVisible (! isMic);
            };
            note = juce::String (juce::CharPointer_UTF8 ("DRIVE: más ganancia = más color de transformador"));
            break;
        }

        case P::M_EQ:
        {
            title = "EQ"; sub = juce::String (juce::CharPointer_UTF8 ("PARAMÉTRICO · 8 PUNTOS + CORTES"));
            eq = std::make_unique<orv::EqGraph> (proc);
            eq->setBounds (20, 70, 860, 290);
            eq->onSelect = [this] (int i) { selectEqNode (i); };
            addAndMakeVisible (*eq);
            toggle ("eqColor", "COLOR", 790, 480, 90, 24);
            selectEqNode (1);
            note = juce::String (juce::CharPointer_UTF8 ("arrastrá los puntos · rueda = Q · clic derecho = escuchar solo ese punto"));
            break;
        }

        case P::M_BUS:
        {
            title = "VOX-1"; sub = juce::String (juce::CharPointer_UTF8 ("COMPRESOR DE VOZ · UNA PERILLA"));
            {   // anillo de reducción alrededor de COMPRESS
                auto ring = std::make_unique<pui::DsRing>();
                ring->setBounds (280, 125, 340, 340);
                ring->cx = 170.0f; ring->cy = 170.0f; ring->radius = 130.0f;
                addAndMakeVisible (*ring);
                auto* rp = ring.get();
                extraMeters = [rp, src = takeGr (proc.grBus)] { rp->setDb (src()); };
                comps.push_back (std::move (ring));
            }
            auto& cmp = knob ("vxComp", "COMPRESS", { "0", "", "", "", "40" }, 322, 173, 256, 278);
            cmp.radiusScale = 0.92f;
            knob ("vxGate", "GATE", { "OFF", "", "", "", "0" }, 60, 250, 170, 200);
            knob ("vxGain", "GAIN", { "-24", "", "", "0", "", "+12" }, 670, 250, 170, 200);
            note = juce::String (juce::CharPointer_UTF8 ("COMPRESS: girá a la derecha y comprime más; el nivel lo compensa solo · la salida del plugin nunca pasa de -0.5 dB (limitador limpio)"));
            break;
        }

        case P::M_DEESS:
        {
            title = "DE-ESSER"; sub = juce::String (juce::CharPointer_UTF8 ("DETECCIÓN DE SIBILANCIA · VOZ"));
            {   // anillo de reducción alrededor del THRESHOLD: se enciende con cada ese
                auto ring = std::make_unique<pui::DsRing>();
                ring->setBounds (40, 125, 340, 340);
                ring->cx = 170.0f; ring->cy = 170.0f; ring->radius = 130.0f;
                addAndMakeVisible (*ring);
                auto* rp = ring.get();
                extraMeters = [rp, src = takeGr (proc.grDeess)] { rp->setDb (src()); };
                comps.push_back (std::move (ring));
            }
            auto& thr = knob ("deessThr", "THRESHOLD", { "-72", "", "", "", "0" }, 82, 173, 256, 278);
            thr.radiusScale = 0.92f;
            knob ("deessDet", "DETECTION", pct, 410, 265, 160, 190);
            knob ("deessRange", "RANGE", { "2", "", "", "", "24" }, 570, 265, 160, 190);
            knob ("deessMode", "MODE", { "WIDE", "", "", "", "SPLIT" }, 730, 265, 160, 190);
            knob ("deessBoxy", "CAJA", pct, 440, 55, 130, 150);
            knob ("deessHarsh", "FILO", pct, 590, 55, 130, 150);
            {
                auto b = std::make_unique<pui::PButton> ("ESCUCHAR ESES");
                b->setBounds (735, 115, 150, 28);
                b->setToggleState (proc.deessListen.load(), juce::dontSendNotification);
                b->onClick = [this, bp = b.get()] { proc.deessListen = bp->getToggleState(); };
                addAndMakeVisible (*b); comps.push_back (std::move (b));
            }
            note = juce::String (juce::CharPointer_UTF8 ("solo actúa en las eses, no en vocales brillantes · DETECTION: desde dónde escucha eses · MODE: WIDE parejo, SPLIT más arriba"));
            break;
        }

        case P::M_FET:
        {
            title = "FET-76"; sub = juce::String (juce::CharPointer_UTF8 ("LIMITING AMPLIFIER · REV A"));
            { auto& m = vu ("GAIN REDUCTION", {}, 20.0f, takeGr (proc.gr1176), 15, 80, 270, 175); m.vintage = true; m.brand = "LIMITING AMPLIFIER"; }
            choice ("c76Ratio", { "4", "8", "12", "20", "ALL" }, 295, 80, 52, 200, true);
            knob ("c76In", "INPUT", { juce::String (juce::CharPointer_UTF8 ("∞")), "48", "42", "36", "30", "24", "18", "12", "6", "0" }, 370, 70, 200, 230);
            knob ("c76Out", "OUTPUT", { "-12", "", "-6", "", "0", "", "+6", "", "+12" }, 580, 70, 200, 230);
            knob ("c76Atk", "ATTACK", { "7", "6", "5", "4", "3", "2", "1" }, 780, 60, 115, 150);
            knob ("c76Rel", "RELEASE", { "7", "6", "5", "4", "3", "2", "1" }, 780, 230, 115, 150);
            note = "ALL = todos los botones apretados";
            break;
        }

        case P::M_NY:
        {
            title = "NY-76"; sub = juce::String (juce::CharPointer_UTF8 ("COMPRESIÓN PARALELA · NEW YORK"));
            { auto& m = vu ("GAIN REDUCTION", {}, 20.0f, takeGr (proc.grNy), 15, 80, 270, 175); m.vintage = true; m.brand = "PARALLEL"; }
            choice ("nyRatio", { "4", "8", "12", "20", "ALL" }, 295, 80, 52, 200, true);
            knob ("nyIn", "INPUT", { juce::String (juce::CharPointer_UTF8 ("∞")), "48", "42", "36", "30", "24", "18", "12", "6", "0" }, 370, 70, 200, 230);
            knob ("nyOut", "OUTPUT", { "-24", "", "-12", "", "0", "+12" }, 580, 70, 200, 230);
            knob ("nyAtk", "ATTACK", { "7", "6", "5", "4", "3", "2", "1" }, 780, 60, 115, 150);
            knob ("nyRel", "RELEASE", { "7", "6", "5", "4", "3", "2", "1" }, 780, 230, 115, 150);
            knob ("nyMix", "MIX", pct, 40, 280, 200, 200);
            note = juce::String (juce::CharPointer_UTF8 ("MIX = cuánto de la voz aplastada se suma a la voz sin comprimir"));
            break;
        }

        case P::M_PULT:
        {
            title = "TUBE-1A"; sub = "PROGRAM EQUALIZER";
            knob ("pultLowFreq", "LOW FREQ", { "20", "30", "60", "100" }, 10, 80, 135, 160, true, -200.0f, 220.0f);
            knob ("pultLowBoost", "BOOST", L10(), 155, 80, 135, 160);
            knob ("pultLowAtten", "ATTEN", L10(), 300, 80, 135, 160);
            knob ("pultHiFreq", "HIGH FREQ", { "3", "4", "5", "8", "10", "12", "16" }, 455, 80, 135, 160, true, -200.0f, 220.0f);
            knob ("pultHiBoost", "BOOST", L10(), 600, 80, 135, 160);
            knob ("pultHiBw", "BANDWIDTH", { "SHARP", "", "", "", "BROAD" }, 745, 80, 140, 160);
            knob ("pultAttFreq", "ATTEN SEL", { "5", "10", "20" }, 455, 300, 135, 160, true, -200.0f, 220.0f);
            knob ("pultHiAtten", "ATTEN", L10(), 600, 300, 135, 160);
            curveGraph = std::make_unique<orv::PultecGraph> (proc);
            curveGraph->setBounds (15, 290, 425, 220);
            addAndMakeVisible (*curveGraph);
            note = juce::String (juce::CharPointer_UTF8 ("truco: BOOST y ATTEN juntos en graves = realce abajo + pozo arriba (no se cancelan)"));
            break;
        }

        case P::M_DENS:
        {
            title = "MULTI"; sub = juce::String (juce::CharPointer_UTF8 ("MULTIBANDA · ARRIBA / ABAJO"));
            knob ("densAmt", "DEPTH", pct, 560, 60, 170, 190);
            knob ("densSpeed", "TIME", { "FAST", "MED", "SLOW" }, 740, 60, 150, 170, true, -200.0f, 220.0f);
            knob ("densThr", "THRESHOLD", pm12, 560, 270, 130, 140);
            knob ("densUp", "UPWARD", pct, 690, 270, 100, 120);
            knob ("densDown", "DOWNWARD", pct, 790, 270, 100, 120);
            knob ("densLowG", "LOW", pm12, 30, 400, 120, 130);
            knob ("densMidG", "MID", pm12, 180, 400, 120, 130);
            knob ("densHighG", "HIGH", pm12, 330, 400, 120, 130);
            knob ("densOut", "OUT GAIN", pm12, 640, 410, 130, 125);
            break;
        }

        case P::M_VT:
        {
            title = "TUBE-5"; sub = "TUBE EQUALIZER";
            knob ("vtLoCutF", "LOW CUT", { "30", "40", "100", "400" }, 0, 60, 130, 130, true, -200.0f, 220.0f);
            knob ("vtLoCut", "CUT", { "0", "", "", "", "18" }, 128, 60, 120, 130);
            knob ("vtLoBoostF", "LOW BOOST", { "20", "40", "60", "100", "140" }, 256, 60, 130, 130, true, -200.0f, 220.0f);
            knob ("vtLoBoost", "BOOST", { "0", "", "", "", "16" }, 384, 60, 120, 130);
            knob ("vtMidF", "MID CUT", { "200", "300", "400", "500", "600", "700", "1.5k", "3k" }, 512, 60, 140, 130, true, -210.0f, 240.0f);
            knob ("vtMid", "CUT", { "0", "", "", "", "16" }, 650, 60, 120, 130);
            knob ("vtIn", "INPUT LEVEL", { "-9", "", "0", "", "+9" }, 775, 60, 120, 130);
            knob ("vtHiBoostF", "HIGH BOOST", { "1.5k", "3k", "4k", "5k", "8k", "10k", "12k", "16k" }, 0, 200, 140, 130, true, -210.0f, 240.0f);
            knob ("vtHiBoost", "BOOST", { "0", "", "", "", "14" }, 140, 200, 120, 130);
            knob ("vtHfQ", "HF Q", { ".6", "", "", "", "1.7" }, 270, 200, 120, 130);
            knob ("vtHiCutF", "HIGH CUT", { "1.7k", "4k", "10k", "28k" }, 430, 200, 140, 130, true, -200.0f, 220.0f);
            knob ("vtHiCut", "CUT", { "0", "", "", "", "14" }, 570, 200, 120, 130);
            toggle ("vtTube", "TUBES", 775, 250, 120, 24);
            curveGraph = std::make_unique<orv::VtGraph> (proc);
            curveGraph->setBounds (20, 345, 860, 175);
            addAndMakeVisible (*curveGraph);
            note = "pasos de 2 dB, como el original";
            break;
        }

        case P::M_LA:
        {
            title = "OPTO-2A"; sub = "LEVELING AMPLIFIER";
            { auto& m = vu ("GAIN REDUCTION", {}, 20.0f, takeGr (proc.grLA2A), 300, 60, 300, 200); m.vintage = true; m.brand = "LEVELING AMPLIFIER"; }
            const juce::StringArray s100 { "0", "10", "20", "30", "40", "50", "60", "70", "80", "90", "100" };
            knob ("laGain", "GAIN", s100, 40, 200, 240, 290);
            knob ("laPeak", "PEAK REDUCTION", s100, 620, 200, 240, 290);
            choice ("laMode", { "COMPRESS", "LIMIT" }, 340, 300, 220, 28);
            note = juce::String (juce::CharPointer_UTF8 ("medido contra un LA-2A: ~4:1 suave en COMPRESS, plano en LIMIT · suelta en dos etapas, rápido primero y después lento"));
            break;
        }

        case P::M_VM:
        {
            title = "VARI-MU"; sub = "VARIABLE-MU LIMITER";
            vu ("GAIN REDUCTION", { "20", "14", "10", "6", "4", "2", "0" }, 20.0f, takeGr (proc.grVm), 320, 70, 260, 180);
            knob ("vmIn", "INPUT", L10(), 40, 70, 200, 220);
            knob ("vmThr", "THRESHOLD", L10(), 60, 310, 160, 190);
            knob ("vmTc", "TIME CONSTANT", { "1", "2", "3", "4", "5", "6" }, 660, 70, 200, 220, true, -200.0f, 220.0f);
            knob ("vmDc", "DC THRESHOLD", L10(), 680, 310, 160, 190);
            knob ("vmOut", "OUTPUT", pm12, 370, 300, 160, 190);
            note = "TC 5 y 6: soltado dependiente del programa";
            break;
        }

        case P::M_AIR:
        {
            title = "AIR"; sub = juce::String (juce::CharPointer_UTF8 ("EXCITADOR DINÁMICO DE AGUDOS"));
            knob ("airMid", "MID AIR", pct, 110, 90, 280, 300);
            knob ("airHigh", "HIGH AIR", pct, 510, 90, 280, 300);
            knob ("airTrim", "TRIM", pm12, 380, 380, 140, 150);
            break;
        }

        case P::M_RESO:
        {
            title = "RESO"; sub = "SUPRESOR DE RESONANCIAS";
            vu (juce::String (juce::CharPointer_UTF8 ("REDUCCIÓN DINÁMICA")), { "12", "9", "6", "3", "0" }, 12.0f, takeGr (proc.grReso), 300, 70, 300, 180);
            knob ("resoDepth", "DEPTH", L10(), 30, 290, 190, 210);
            knob ("resoSharp", "SHARPNESS", L10(), 240, 290, 190, 210);
            knob ("resoSel", "SELECTIVITY", L10(), 450, 290, 190, 210);
            knob ("resoMix", "MIX", pct, 660, 290, 190, 210);
            break;
        }

        case 20:
            title = "REVERB"; sub = juce::String (juce::CharPointer_UTF8 ("RETURN · FDN"));
            choice ("reverbType", { "PLATE", "HALL", "ROOM", "AMBIENCE", "CONCERT", "BRIGHT", "CHAMBER" }, 30, 80, 840, 28);
            knob ("reverbMix", "MIX", pct, 20, 140, 200, 220);
            knob ("reverbSize", "SIZE", pct, 240, 140, 170, 190);
            knob ("reverbDecay", "TIEMPO", { "CORTO", "", "", "", "LARGO" }, 430, 140, 170, 190);
            knob ("reverbPre", "PRE-DELAY", { "0", "", "", "", "250" }, 620, 140, 170, 190);
            knob ("reverbLow", "LOW CUT", { "20", "", "", "", "2k" }, 240, 360, 140, 160);
            knob ("reverbHigh", "HIGH CUT", { "500", "", "", "", "20k" }, 400, 360, 140, 160);
            knob ("reverbDuck", "DUCK", pct, 560, 360, 140, 160);
            break;

        case 21:
            title = "DELAY"; sub = juce::String (juce::CharPointer_UTF8 ("TAPE · ANALOG · DIGITAL · PING-PONG"));
            choice ("delayType", { "TAPE", "ANALOG", "DIGITAL", "PING-PONG" }, 30, 80, 480, 28);
            toggle ("delaySync", "SYNC", 520, 80, 80, 28);
            toggle ("delayLR", "L/R", 610, 80, 80, 28);
            knob ("delayMix", "MIX", pct, 20, 140, 200, 220);
            knob ("delayTime", "TIME", { "20", "", "", "", "1000" }, 240, 140, 170, 190);
            knob ("delayDiv", "NOTE", { "1/1", "", "", "", "1/4", "", "", "1/8", "", "", "1/16", "", "", "1/32" }, 430, 140, 170, 190, true);
            knob ("delayFeedback", "FEEDBACK", pct, 620, 140, 170, 190);
            knob ("delayLow", "LOW CUT", { "20", "", "", "", "2k" }, 240, 360, 140, 160);
            knob ("delayHigh", "HIGH CUT", { "500", "", "", "", "20k" }, 400, 360, 140, 160);
            knob ("delayDuck", "DUCK", pct, 560, 360, 140, 160);
            knob ("delayDrive", "DRIVE", pct, 720, 360, 140, 160);
            knob ("delayTimeR", "TIME R", { "20", "", "", "", "1000" }, 20, 380, 100, 130);
            knob ("delayDivR", "NOTE R", { "1/1", "", "", "", "1/4", "", "", "1/8", "", "", "1/16", "", "", "1/32" }, 120, 380, 100, 130, true);
            break;

        case 22:
        {
            title = "DOUBLER"; sub = "CAPAS DE VOZ";
            const char* ids[10] = { "sfxDry", "sfxDouble", "sfxChorus", "sfxFlange", "sfxWide", "sfxSlap", "sfxPitch", "sfxLofi", "sfxRadio", "sfxTape" };
            const char* nm[10]  = { "ORIGINAL", "DOUBLE", "CHORUS", "FLANGER", "WIDE", "SLAP", "PITCH", "LO-FI", "RADIO", "TAPE" };
            for (int i = 0; i < 10; ++i) toggle (ids[i], nm[i], 8 + i * 88, 80, 82, 26);
            break;
        }

        case 23:
            title = "STACK"; sub = juce::String (juce::CharPointer_UTF8 ("VOCES DOBLADAS · ANCHO"));
            choice ("stackVoices", { "2 VOCES", "4 VOCES", "6 VOCES" }, 30, 80, 420, 28);
            knob ("stackWidth", "ANCHO", pct, 60, 140, 220, 240);
            knob ("stackMix", "MIX", pct, 330, 140, 220, 240);
            knob ("stackDetune", "DESAFINAR", { "0", "", "", "", "25" }, 590, 150, 120, 140);
            knob ("stackTime", "TIEMPO", { "0", "", "", "", "30" }, 590, 310, 120, 140);
            knob ("stackLow", "LOW CUT", { "20", "", "", "", "1k" }, 720, 230, 120, 140);
            break;

        default: break;
    }

    if (id == 22)
    {   // las perillas de MIX de cada capa (ids con "Mix")
        static const char* mixIds[9] = { "sfxDoubleMix", "sfxChorusMix", "sfxFlangeMix", "sfxWideMix", "sfxSlapMix", "sfxPitchMix", "sfxLofiMix", "sfxRadioMix", "sfxTapeMix" };
        static const char* nm[9] = { "DOUBLE", "CHORUS", "FLANGER", "WIDE", "SLAP", "PITCH", "LO-FI", "RADIO", "TAPE" };
        for (int i = 0; i < 9; ++i) knob (mixIds[i], nm[i], { "0", "", "", "", "100" }, 96 + i * 88, 130, 88, 130);
        knob ("sfxP2", "WIDTH", { "0", "", "", "", "100" }, 110, 320, 150, 170);
        knob ("sfxP3", "MOTION", { "0", "", "", "", "100" }, 290, 320, 150, 170);
        knob ("sfxTone", "TONE", { "DARK", "", "", "", "BRIGHT" }, 470, 320, 150, 170);
        knob ("sfxPitchSemi", "SEMITONOS", { "-12", "", "", "", "0", "", "", "", "+12" }, 650, 320, 150, 170);
    }
}

void ModulePage::selectEqNode (int i)
{
    eqSas.clear(); eqBas.clear(); eqComps.clear();   // primero los attachments, después los controles (si no, crashea)
    if (eq) eq->setSelected (i);
    const auto& nd = orv::EqGraph::node (i);
    auto mk = [this] (const char* id, const juce::String& lab, juce::StringArray sc, int x)
    {
        auto k = std::make_unique<pui::PKnob> (lab, sc);
        k->setName (id);
        k->setBounds (x, 380, 140, 150);
        addAndMakeVisible (*k);
        eqSas.push_back (std::make_unique<SA> (proc.parameters, id, *k));
        if (auto* prm = proc.parameters.getParameter (id)) k->setDefaultFrom (*prm);
        if (auto* prm = proc.parameters.getParameter (id)) k->valueText = [prm, sid = juce::String (id)] (double) { return valueTextFor (prm, sid); };
        eqComps.push_back (std::move (k));
    };
    mk (nd.freq, juce::String (orv::EqGraph::isBand (i) ? "PUNTO " : "") + nd.name + juce::String (juce::CharPointer_UTF8 (" · FREQ")), { "20", "", "", "", "20k" }, 30);
    if (nd.gain) mk (nd.gain, "GAIN", { "-12", "", "", "", "0", "", "", "", "+12" }, 190);
    if (nd.q)
    {
        mk (nd.q, "Q", { ".3", "", "", "", "10" }, 350);
        // el número se muestra en la escala de los EQ de referencia (Q 1 = campana de ancho 0,71 analógico); el sonido no cambia
        if (auto* prm = proc.parameters.getParameter (nd.q))
        {
            auto* tp = nd.type != nullptr ? proc.parameters.getParameter (nd.type) : nullptr;
            static_cast<pui::PKnob*> (eqComps.back().get())->valueText = [prm, tp] (double)
            {
                const float q = prm->convertFrom0to1 (prm->getValue());
                const int t = tp != nullptr ? juce::roundToInt (tp->convertFrom0to1 (tp->getValue())) : 0;
                const float shown = t == 0 ? q * 1.41421f : std::pow (q / 0.70711f, 2.17f);
                return juce::String (shown, shown >= 10.0f ? 1 : 2);
            };
        }
    }
    if (nd.on)
    {
        auto b = std::make_unique<pui::PButton> ("ENCENDIDO");
        b->setBounds (520, 400, 130, 26);
        addAndMakeVisible (*b);
        eqBas.push_back (std::make_unique<BA> (proc.parameters, nd.on, *b));
        eqComps.push_back (std::move (b));
    }
    if (nd.type)
    {
        auto c = std::make_unique<pui::PChoice> (*proc.parameters.getParameter (nd.type), juce::StringArray { "BELL", "LOW SHELF", "HIGH SHELF" });
        c->setBounds (520, 440, 360, 26);
        addAndMakeVisible (*c);
        eqComps.push_back (std::move (c));
    }
    else
    {
        const char* slope = i == 0 ? "hpfSlope" : "lpfSlope";
        auto c = std::make_unique<pui::PChoice> (*proc.parameters.getParameter (slope), juce::StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" });
        c->setBounds (520, 440, 360, 26);
        addAndMakeVisible (*c);
        eqComps.push_back (std::move (c));
    }
}

void ModulePage::updateMeters()
{
    for (auto& v : vus) v.first->setDb (v.second());
    if (extraMeters) extraMeters();
    if (eq) eq->repaint();
    if (curveGraph) curveGraph->repaint();
    if (pageId == OhRightVoxAudioProcessor::M_DENS) repaint (20, 70, 520, 320);
}

void ModulePage::paint (juce::Graphics& g)
{
    if (pageId < 0) return;
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (pui::white (0.6f));
    const float cs[4][4] = { { 0, 0, 1, 1 }, { w - 1, 0, -1, 1 }, { 0, h - 1, 1, -1 }, { w - 1, h - 1, -1, -1 } };
    for (auto& q : cs)
    {
        const float x = q[0], y = q[1], sx = q[2], sy = q[3];
        g.drawLine (x, y, x + 22 * sx, y, 1.0f);
        g.drawLine (x, y, x, y + 22 * sy, 1.0f);
    }
    g.setColour (pui::white (0.12f));
    g.drawLine (30, 0.5f, w - 30, 0.5f); g.drawLine (30, h - 0.5f, w - 30, h - 0.5f);
    pui::text (g, title, 28, 44, 26.0f, 0.95f, juce::Justification::centredLeft, true, 400);
    pui::text (g, sub, 28, 62, 10.0f, 0.5f, juce::Justification::centredLeft, false, 500);
    pui::text (g, origin, w - 110, 38, 9.0f, 0.4f, juce::Justification::centredRight, false, 300);
    if (note.isNotEmpty()) pui::text (g, note, w * 0.5f, h - 8, 9.0f, 0.35f, juce::Justification::centred, false, 700);

    if (pageId == OhRightVoxAudioProcessor::M_DENS)
    {   // bandas: lo que sube y lo que baja cada una, en partículas
        const char* nm[3] = { "HIGH", "MID", "LOW" };
        for (int i = 0; i < 3; ++i)
        {
            const float y = 80.0f + i * 100.0f;
            g.setColour (pui::white (0.18f)); g.drawRect (60.0f, y, 460.0f, 80.0f, 1.0f);
            pui::text (g, nm[i], 50, y + 45, 10.0f, 0.7f, juce::Justification::centredRight, true, 60);
            const float act = proc.densAct[2 - i].load();
            const float cx = 60.0f + 230.0f, len = juce::jlimit (-1.0f, 1.0f, act / 12.0f) * 220.0f;
            pui::Rng rng ((uint32_t) (i + 1) * 99u + (uint32_t) std::abs (len));
            const int n = (int) (std::abs (len) * 40.0f);
            for (int k = 0; k < n; ++k)
                pui::dot (g, cx + (len > 0 ? 1.0f : -1.0f) * rng.next() * std::abs (len), y + 6 + rng.next() * 68.0f, 0.2f + 0.6f * rng.next());
            g.setColour (pui::white (0.5f)); g.drawLine (cx, y, cx, y + 80, 1.0f);
        }
        pui::text (g, juce::String (juce::CharPointer_UTF8 ("◂ BAJA          SUBE ▸")), 290, 390, 9.0f, 0.4f, juce::Justification::centred, false, 300);
    }
}

//==============================================================================
void ModuleList::paint (juce::Graphics& g)
{
    const auto chain = dragFrom >= 0 ? dragChain : proc.getChain();
    pui::text (g, juce::String (juce::CharPointer_UTF8 ("MÓDULOS")), 0, 12, 9.0f, 0.4f, juce::Justification::centredLeft, false, 200);
    for (int i = 0; i < chain.size(); ++i)
    {
        const int id = chain[i];
        const float y = 24.0f + i * rowH + 16.0f;
        const bool sel = id == selected;
        bool on = true;
        if (auto* op = proc.chainOnParam (id)) on = op->getValue() > 0.5f;
        if (sel) pui::text (g, juce::String (juce::CharPointer_UTF8 ("▸")), -12, y, 11.0f, 1.0f, juce::Justification::centredLeft, true, 20);
        pui::text (g, juce::String (i + 1).paddedLeft ('0', 2), 0, y, 11.0f, sel ? 1.0f : 0.4f, juce::Justification::centredLeft, sel, 30);
        pui::text (g, OhRightVoxAudioProcessor::chainName (id), 28, y, 12.0f, sel ? 1.0f : (on ? 0.75f : 0.3f), juce::Justification::centredLeft, sel, 120);
        // punto de encendido
        g.setColour (pui::white (on ? 0.95f : 0.3f));
        if (on) g.fillEllipse (138.0f, y - 8.0f, 6.0f, 6.0f); else g.drawEllipse (138.0f, y - 8.0f, 6.0f, 6.0f, 1.0f);
        if (dragFrom >= 0 && i == dragTo) { g.setColour (pui::white (0.5f)); g.drawLine (0, y - 15.0f, 150, y - 15.0f, 1.0f); }
    }
    if (chain.size() < 16)
        pui::text (g, "+ AGREGAR", 28, 24.0f + chain.size() * rowH + 16.0f, 10.0f, 0.45f, juce::Justification::centredLeft, false, 120);
    const int fy = 24 + (chain.size() + 1) * rowH + 22;
    pui::text (g, "FX", 0, (float) fy, 9.0f, 0.4f, juce::Justification::centredLeft, false, 100);
    const char* fx[4] = { "REVERB", "DELAY", "DOUBLER", "STACK" };
    const char* fxOn[4] = { "reverbOn", "delayOn", "sfxOn", "stackOn" };
    for (int k = 0; k < 4; ++k)
    {
        const float y = (float) fxRowY (k, chain.size()) + 14.0f;
        const bool sel = selected == fxIds[k];
        const bool on = proc.parameters.getRawParameterValue (fxOn[k])->load() > 0.5f;
        if (sel) pui::text (g, juce::String (juce::CharPointer_UTF8 ("▸")), -12, y, 11.0f, 1.0f, juce::Justification::centredLeft, true, 20);
        pui::text (g, juce::String (on ? juce::String (juce::CharPointer_UTF8 ("●  ")) : juce::String (juce::CharPointer_UTF8 ("○  "))) + fx[k], 0, y, 11.5f, sel ? 1.0f : 0.55f, juce::Justification::centredLeft, sel, 150);
    }
}

void ModuleList::mouseDown (const juce::MouseEvent& e)
{
    const auto chain = proc.getChain();
    const int r = rowAt (e.position.y);
    dragFrom = -1; moved = false;
    if (r >= 0 && r < chain.size())
    {
        const int id = chain[r];
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "Quitar de la cadena");
            orvShowMenu (m, juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<ModuleList> (this), id] (int res)
            {
                if (res != 1 || safe == nullptr) return;
                auto& proc = safe->proc; auto* self = safe.getComponent();
                auto c = proc.getChain(); c.removeFirstMatchingValue (id);
                if (c.isEmpty()) return;
                proc.setChain (c); self->repaint();
            });
            return;
        }
        if (e.position.x > 130.0f)
        {
            if (auto* prm = proc.chainOnParam (id))
                prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
            repaint();
            return;
        }
        dragFrom = dragTo = r; dragChain = chain;
        return;
    }
    if (r == chain.size() && chain.size() < 16)
    {
        // cada módulo se puede sumar hasta 3 veces (el original + 2 copias); la copia nueva va al final
        juce::PopupMenu m;
        for (int id = 0; id < OhRightVoxAudioProcessor::M_COUNT; ++id)
            for (int k = 0; k <= OhRightVoxAudioProcessor::numCopies; ++k)
                if (OhRightVoxAudioProcessor::isModuleAvailable (id + 100 * k) && ! chain.contains (id + 100 * k))
                {
                    m.addItem (id + 100 * k + 1, OhRightVoxAudioProcessor::chainName (id + 100 * k));
                    break;
                }
        orvShowMenu (m, juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<ModuleList> (this)] (int res)
        {
            if (res <= 0 || safe == nullptr) return;
            auto& proc = safe->proc;
            const int nid = res - 1;
            if (nid >= 100)   // copia nueva: arranca encendida y, si es un EQ, sin cortes (para no duplicar el HPF del primero)
            {
                if (auto* on = proc.chainOnParam (nid)) on->setValueNotifyingHost (1.0f);
                if (nid % 100 == OhRightVoxAudioProcessor::M_EQ)
                    if (auto* e = proc.copyEngine (nid / 100))
                        for (auto* pid : { "hpfOn", "lpfOn" }) if (auto* prm = e->parameters.getParameter (pid)) prm->setValueNotifyingHost (0.0f);
            }
            auto c = proc.getChain(); c.add (nid); proc.setChain (c); safe->repaint();
            if (safe->onSelect) safe->onSelect (nid);
        });
        return;
    }
    for (int k = 0; k < 4; ++k)
    {
        const int y = fxRowY (k, chain.size());
        if (e.position.y >= y && e.position.y < y + 22)
        {
            if (e.position.x < 16.0f)
            {
                const char* fxOn[4] = { "reverbOn", "delayOn", "sfxOn", "stackOn" };
                if (auto* prm = proc.parameters.getParameter (fxOn[k])) prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
                repaint(); return;
            }
            if (onSelect) onSelect (fxIds[k]);
            return;
        }
    }
}

void ModuleList::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0) return;
    if (e.getDistanceFromDragStart() > 4) moved = true;
    if (! moved) return;
    const int to = juce::jlimit (0, dragChain.size() - 1, rowAt (e.position.y));
    if (to != dragTo)
    {
        const int id = dragChain[dragTo];
        dragChain.remove (dragTo); dragChain.insert (to, id);
        dragTo = to;
        repaint();
    }
}

void ModuleList::mouseUp (const juce::MouseEvent&)
{
    if (dragFrom < 0) return;
    if (moved) proc.setChain (dragChain);
    else if (onSelect) onSelect (dragChain[dragFrom]);
    dragFrom = -1; moved = false;
    repaint();
}

//==============================================================================
OhRightVoxAudioProcessorEditor::OhRightVoxAudioProcessorEditor (OhRightVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), ring (p), list (p)
{
    // ventana achicable desde la esquina inferior derecha, siempre con la misma proporción
    const float savedScale = (float) (double) proc.parameters.state.getProperty ("uiScale", 1.0);   // leer ANTES de que resized() lo pise
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (W * 0.55f), juce::roundToInt (H * 0.55f), juce::roundToInt (W * 1.4f), juce::roundToInt (H * 1.4f));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / (double) H);
    {
        const float s0 = juce::jlimit (0.55f, 1.4f, std::isfinite (savedScale) ? savedScale : 1.0f);
        setSize (juce::roundToInt (W * s0), juce::roundToInt (H * s0));
    }
    sizeReady = true;
    setWantsKeyboardFocus (false);

    // fondo "Niebla": nubes blancas suaves sobre gris muy claro + grano finito
    noise = juce::Image (juce::Image::ARGB, W, H, true);
    {
        juce::Graphics ng (noise);
        auto blob = [&ng] (float x, float y, float rx, float ry, float a)
        {
            juce::ColourGradient cg (juce::Colours::white.withAlpha (a), x, y, juce::Colours::white.withAlpha (0.0f), x + rx, y, true);
            ng.setGradientFill (cg); ng.fillEllipse (x - rx, y - ry, rx * 2, ry * 2);
        };
        blob (260.0f, 640.0f, 520.0f, 360.0f, 0.95f);
        blob (900.0f, 690.0f, 520.0f, 300.0f, 0.90f);
        blob (980.0f, 40.0f, 380.0f, 240.0f, 0.70f);
        blob (590.0f, 380.0f, 420.0f, 300.0f, 0.55f);
        pui::Rng rng (5);
        for (int i = 0; i < 9000; ++i) pui::dot (ng, rng.next() * W, rng.next() * H, 0.05f * rng.next());
    }

    addAndMakeVisible (ring);
    addAndMakeVisible (list);
    list.onSelect = [this] (int id) { openPage (id); };

    addAndMakeVisible (talk);
    talk.setClickingTogglesState (false);
    talk.onClick = [this]
    {
        listening = true; heard.clear();
        cmd.clear(); lastText.clear();
        cmd.grabKeyboardFocus();
        lastTyped = juce::Time::currentTimeMillis();
        orvStartDictation();
        repaint();
    };

    cmd.setFont (pui::mono (13.0f));
    cmd.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    cmd.setColour (juce::TextEditor::outlineColourId, pui::white (0.2f));
    cmd.setColour (juce::TextEditor::focusedOutlineColourId, pui::white (0.6f));
    cmd.setColour (juce::TextEditor::textColourId, pui::white (0.95f));
    cmd.setColour (juce::CaretComponent::caretColourId, pui::kInk);
    cmd.setTextToShowWhenEmpty (juce::String (juce::CharPointer_UTF8 ("hablale o escribí: \"poné el preset de joji\"")), pui::white (0.3f));
    cmd.onReturnKey = [this] { runCommand (cmd.getText()); cmd.clear(); listening = false; };
    cmd.onTextChange = [this] { lastTyped = juce::Time::currentTimeMillis(); };
    addAndMakeVisible (cmd);

    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.parameters, "bypass", bypassBtn);
    addAndMakeVisible (matchLvlBtn);
    matchLvlBtn.setTooltip (juce::String (juce::CharPointer_UTF8 ("Iguala el volumen procesado al de la voz original: al comparar escuchás el sonido, no \"más fuerte\"")));
    matchLvlAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.parameters, "lvlMatch", matchLvlBtn);

    openPage (-1);
    startTimerHz (30);
}

OhRightVoxAudioProcessorEditor::~OhRightVoxAudioProcessorEditor() { stopTimer(); }

void OhRightVoxAudioProcessorEditor::openPage (int id)
{
    if (id >= 0 && id < OhRightVoxAudioProcessor::M_COUNT && ! OhRightVoxAudioProcessor::isModuleAvailable (id)) id = -1;
    currentPage = id;
    list.selected = id;
    if (id >= 100 && proc.copyEngine (id / 100) != nullptr)   // copia de un módulo: la página es la misma, con los controles de esa copia
    {
        page = std::make_unique<ModulePage> (*proc.copyEngine (id / 100), id % 100);
        page->title << " " << juce::String (id / 100 + 1);
    }
    else page = std::make_unique<ModulePage> (proc, id);
    page->setBounds (pageArea);
    addAndMakeVisible (*page);
    page->toBack();
    if (id == 30)   // MI VOZ
    {
        page->setVisible (false);
        matchPage = std::make_unique<MatchPage> (proc);
        matchPage->setBounds (pageArea);
        addAndMakeVisible (*matchPage);
        matchPage->toBack();
    }
    else matchPage.reset();
    ring.small = id >= -1 && id != -1;
    resized();
    list.repaint();
    repaint();
}

void OhRightVoxAudioProcessorEditor::resized()
{
    if (getWidth() > 0) uiScale = juce::jlimit (0.5f, 1.5f, (float) getWidth() / (float) W);
    if (sizeReady && std::abs ((float) (double) proc.parameters.state.getProperty ("uiScale", 1.0) - uiScale) > 0.001f)
        proc.parameters.state.setProperty ("uiScale", uiScale, nullptr);
    list.setBounds (44, 112, 170, 600);
    if (currentPage == -1) { ring.setBounds (240, 100, 680, 560); ring.small = false; ring.centreText = "VOZ"; }
    else { ring.setBounds (1078, 18, 84, 84); ring.small = true; ring.centreText = "VOZ"; }
    ring.toFront (false);
    talk.setBounds (44, 712, 120, 26);
    cmd.setBounds (176, 712, 420, 26);
    bypassBtn.setBounds (W - 44 - 90, 712, 90, 26);
    matchLvlBtn.setBounds (W - 44 - 90 - 10 - 130, 712, 130, 26);
    logoArea = { 40, 24, 220, 56 };
    presetArea = { W / 2 - 160, 30, 320, 26 };
    prevArea = { W / 2 - 190, 30, 30, 26 };
    nextArea = { W / 2 + 160, 30, 30, 26 };
    abArea[0] = { W / 2 + 205, 30, 26, 26 };
    abArea[1] = { W / 2 + 233, 30, 26, 26 };
    myVoiceArea = { W / 2 + 268, 27, 92, 32 };
    bigVoiceArea = currentPage == -1 ? juce::Rectangle<int> { W / 2 - 110, 662, 220, 42 } : juce::Rectangle<int>();
    // todo lo de adentro se escala igual (la esquina para achicar queda afuera de la escala)
    const auto tf = juce::AffineTransform::scale (uiScale);
    for (auto* c : { (juce::Component*) &list, (juce::Component*) &ring, (juce::Component*) &talk, (juce::Component*) &cmd, (juce::Component*) &bypassBtn, (juce::Component*) &matchLvlBtn })
        c->setTransform (tf);
    if (page) page->setTransform (tf);
    if (matchPage) matchPage->setTransform (tf);
}

void OhRightVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (pui::kPaper);
    g.addTransform (juce::AffineTransform::scale (uiScale));
    g.drawImageAt (noise, 0, 0);
    // logo
    pui::text (g, "OHRIGHTVOX", 44, 58, 24.0f, 0.95f, juce::Justification::centredLeft, true, 300);
    pui::text (g, "BY OHRIGHTCLASS", 44, 76, 9.0f, 0.4f, juce::Justification::centredLeft, false, 300);
    // preset
    auto name = proc.getPresetName(); if (name.isEmpty()) name = "Default";
    pui::text (g, juce::String (juce::CharPointer_UTF8 ("◂")), (float) prevArea.getCentreX(), 48, 12.0f, 0.7f);
    pui::text (g, juce::String (juce::CharPointer_UTF8 ("▸")), (float) nextArea.getCentreX(), 48, 12.0f, 0.7f);
    pui::text (g, juce::String (juce::CharPointer_UTF8 ("PRESET · ")) + name.toUpperCase(), (float) presetArea.getCentreX(), 48, 12.0f, 0.9f, juce::Justification::centred, true, 320);
    // A/B
    for (int k = 0; k < 2; ++k)
    {
        const bool on = proc.abCurrent() == k;
        g.setColour (pui::white (on ? 0.9f : 0.3f));
        g.drawRect (abArea[k].toFloat().reduced (2.0f), 1.0f);
        if (on) { g.setColour (pui::white (0.12f)); g.fillRect (abArea[k].reduced (3)); }
        pui::text (g, k == 0 ? "A" : "B", (float) abArea[k].getCentreX(), 48, 11.0f, on ? 0.95f : 0.45f);
    }
    // MI VOZ (ajuste del preset a tu micrófono y tu voz)
    {
        const bool mv = proc.parameters.getRawParameterValue ("matchOn")->load() > 0.5f;
        const auto r = myVoiceArea.toFloat().reduced (2.0f);
        // botón dorado bien visible (arriba en todas las pantallas y grande debajo del círculo en el inicio)
        auto drawVoice = [&g, mv, this] (juce::Rectangle<float> rr, bool big)
        {
            g.setColour (pui::kGold.withAlpha (currentPage == 30 || mv ? 1.0f : 0.88f));
            g.fillRoundedRectangle (rr, rr.getHeight() * 0.5f);
            if (currentPage == 30) { g.setColour (pui::kInk); g.drawRoundedRectangle (rr.reduced (1.0f), rr.getHeight() * 0.5f, 1.5f); }
            // micrófono
            const float s = big ? 1.3f : 1.0f, mx = rr.getX() + (big ? 26.0f : 17.0f), my = rr.getCentreY();
            g.setColour (pui::kInk);
            g.drawRoundedRectangle (mx - 3.5f * s, my - 8.0f * s, 7.0f * s, 11.0f * s, 3.5f * s, 1.6f);
            juce::Path u; u.addCentredArc (mx, my - 1.0f * s, 6.5f * s, 6.5f * s, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi * 3.0f, true);
            g.strokePath (u, juce::PathStrokeType (1.6f));
            g.drawLine (mx, my + 5.5f * s, mx, my + 8.5f * s, 1.6f);
            g.setFont (pui::mono (big ? 14.0f : 11.5f, true));
            g.drawText ("MI VOZ", rr.withTrimmedLeft (big ? 44.0f : 28.0f).withTrimmedRight (big ? 14.0f : 16.0f).withHeight (big ? rr.getHeight() * 0.62f : rr.getHeight()),
                        big ? juce::Justification::bottomLeft : juce::Justification::centredLeft);
            if (big)
            {
                g.setFont (pui::mono (9.5f));
                g.drawText (mv ? juce::String (juce::CharPointer_UTF8 ("ajustado a tu micrófono")) : juce::String (juce::CharPointer_UTF8 ("ajustá a tu micrófono")),
                            rr.withTrimmedLeft (44.0f).withTrimmedTop (rr.getHeight() * 0.58f), juce::Justification::topLeft);
            }
            if (mv) g.fillEllipse (rr.getRight() - (big ? 22.0f : 14.0f), rr.getCentreY() - 3.5f, 7.0f, 7.0f);   // activo
        };
        drawVoice (r, false);
        if (! bigVoiceArea.isEmpty()) drawVoice (bigVoiceArea.toFloat(), true);
    }
    // entrada
    pui::text (g, juce::String (juce::CharPointer_UTF8 ("● IN  ")) + (inLevel < -90.0f ? juce::String (juce::String (juce::CharPointer_UTF8 ("-∞"))) : juce::String (inLevel, 1)) + " dB", (float) (currentPage == -1 ? W - 44 : W - 120), 46, 10.0f, 0.55f, juce::Justification::centredRight, false, 220);
    // IA: escucha / respuesta (solo cuando le hablás)
    if (listening)
        pui::text (g, juce::String (juce::CharPointer_UTF8 ("● ESCUCHANDO")), W * 0.5f, 676, 10.0f, 0.85f, juce::Justification::centred, true, 300);
    if (replyAlpha > 0.01f)
    {
        pui::text (g, "CLASS.AI", W * 0.5f, 664, 9.0f, 0.5f * replyAlpha, juce::Justification::centred, false, 200);
        pui::text (g, reply, W * 0.5f, 690, 17.0f, replyAlpha, juce::Justification::centred, true, 600);
    }
    pui::text (g, juce::String (juce::CharPointer_UTF8 ("◂ ▸ arrastrá los módulos para cambiar el orden · clic derecho = quitar")), W * 0.5f + 120, 748, 9.0f, 0.3f, juce::Justification::centred, false, 600);
    // esquinas de visor
    g.setColour (pui::white (0.55f));
    const float cs[4][4] = { { 18, 18, 1, 1 }, { W - 18.0f, 18, -1, 1 }, { 18, H - 18.0f, 1, -1 }, { W - 18.0f, H - 18.0f, -1, -1 } };
    for (auto& q : cs)
    {
        const float x = q[0], y = q[1], sx = q[2], sy = q[3];
        g.drawLine (x, y, x + 20 * sx, y, 1.5f);
        g.drawLine (x, y, x, y + 20 * sy, 1.5f);
    }
}

void OhRightVoxAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = (e.position / juce::jmax (0.1f, uiScale)).toInt();
    if (prevArea.contains (pos)) stepPreset (-1);
    else if (nextArea.contains (pos)) stepPreset (1);
    else if (presetArea.contains (pos)) presetMenu();
    else if (abArea[0].contains (pos) || abArea[1].contains (pos))
    {
        proc.switchAB (abArea[0].contains (pos) ? 0 : 1);
        openPage (currentPage);
        repaint();
    }
    else if (myVoiceArea.contains (pos) || bigVoiceArea.contains (pos)) openPage (currentPage == 30 ? -1 : 30);
    else if (logoArea.contains (pos)) openPage (-1);
}

juce::StringArray OhRightVoxAudioProcessorEditor::presetNames (juce::Array<bool>* isFactory) const
{
    juce::StringArray n;
    for (auto& fp : OhRightVoxAudioProcessor::factoryPresets()) { n.add (fp.name); if (isFactory) isFactory->add (true); }
    for (auto& u : proc.getUserPresetNames()) { n.add (u); if (isFactory) isFactory->add (false); }
    return n;
}

void OhRightVoxAudioProcessorEditor::loadPresetByName (const juce::String& name)
{
    const auto& fl = OhRightVoxAudioProcessor::factoryPresets();
    for (int i = 0; i < (int) fl.size(); ++i)
        if (name == fl[(size_t) i].name) { proc.loadFactoryPreset (i); openPage (currentPage); return; }
    if (proc.loadUserPreset (name)) openPage (currentPage);
}

void OhRightVoxAudioProcessorEditor::stepPreset (int d)
{
    const auto names = presetNames();
    if (names.isEmpty()) return;
    int cur = names.indexOf (proc.getPresetName());
    cur = (cur + d + names.size()) % names.size();
    loadPresetByName (names[cur]);
}

void OhRightVoxAudioProcessorEditor::presetMenu()
{
    juce::Array<bool> fac;
    const auto names = presetNames (&fac);
    juce::PopupMenu m;
    // carpetas: (FAVORITOS) arriba, (ARTIST) dividido por estilo y (BACKVOCALS) para coros, dobles y adlibs
    const juce::StringArray bvNames { "QUAD", "DOBLES", "ADLIB GRAVE", "ADLIB TELEFONO", "ADLIB GRITO", "SUSURRO" };
    const juce::StringArray trapNames { "ROLO2", "1AN", "PEEP SHOW", "TRIPLE X", "TWIZZY", "ES DEE", "D3KO", "VAMP", "X MAN", "NO STYLIST", "XO TOUR",
                                        "LOVE SCARS", "999", "CACTUS", "6 GOD", "VULTURES", "GLOCK", "CALI", "SHINE", "BASED", "CAMO", "2093",
                                        "ABSTRACT", "CRYBABY", "CLEAN VERSE" };
    const juce::StringArray rnbNames { "YUKON NIGHTS", "PINK GUY", "TIMELESS", "MILLION", "NIGHTS LIKE THIS", "TWENTIES", "ACT II", "DAISIES",
                                       "DREAM POLICE", "WAY", "STAY", "GOLDEN HOUR", "STICK SEASON" };
    const auto favs = proc.getFavorites();
    juce::PopupMenu favM, trap, rnb, alt, backs;
    auto addFolders = [&]
    {
        if (favM.getNumItems() > 0) m.addSubMenu (juce::String (juce::CharPointer_UTF8 ("(FAVORITOS ★)")), favM);
        juce::PopupMenu artist;
        artist.addSubMenu ("TRAP / RAP", trap);
        artist.addSubMenu ("R&B / POP", rnb);
        artist.addSubMenu ("HYPER / ALT", alt);
        m.addSubMenu ("(ARTIST)", artist);
        m.addSubMenu ("(BACKVOCALS)", backs);
    };
    for (int i = 0; i < names.size(); ++i)
    {
        const bool cur = names[i] == proc.getPresetName();
        if (favs.contains (names[i])) favM.addItem (i + 1, names[i], true, cur);
        if (fac[i] && i > 0)
        {
            auto& dst = bvNames.contains (names[i]) ? backs : trapNames.contains (names[i]) ? trap : rnbNames.contains (names[i]) ? rnb : alt;
            dst.addItem (i + 1, names[i], true, cur);
            continue;
        }
        if (i > 0 && fac[i - 1] && ! fac[i]) { addFolders(); m.addSeparator(); }
        m.addItem (i + 1, names[i], true, cur);
    }
    if (names.size() > 0 && fac[names.size() - 1]) addFolders();
    if (proc.getPresetName().isNotEmpty() && proc.getPresetName() != "Default")
        m.addItem (1002, favs.contains (proc.getPresetName()) ? juce::String (juce::CharPointer_UTF8 ("QUITAR DE FAVORITOS ★"))
                                                               : juce::String (juce::CharPointer_UTF8 ("AGREGAR A FAVORITOS ★")));
    m.addSeparator();
    m.addItem (1000, "GUARDAR PRESET...");
    if (! fac[juce::jmax (0, names.indexOf (proc.getPresetName()))] && names.contains (proc.getPresetName()))
        m.addItem (1001, "BORRAR \"" + proc.getPresetName() + "\"");
    orvShowMenu (m, juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (scaled (presetArea))),
                     [safe = juce::Component::SafePointer<OhRightVoxAudioProcessorEditor> (this), names] (int r)
    {
        auto* self = safe.getComponent();
        if (self == nullptr) return;   // la ventana del plugin se cerró con el menú abierto
        self->presetMenuResult (r, names);
    });
}

void OhRightVoxAudioProcessorEditor::presetMenuResult (int r, const juce::StringArray& names)
{
    {
        if (r > 0 && r <= names.size()) loadPresetByName (names[r - 1]);
        else if (r == 1002) { proc.toggleFavorite (proc.getPresetName()); repaint(); }
        else if (r == 1000)
        {
            auto* w = new juce::AlertWindow ("Guardar preset", juce::String (juce::CharPointer_UTF8 ("Nombre del preset (podés usar el nombre del artista o la canción):")), juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("n", proc.getPresetName());
            w->addButton ("GUARDAR", 1); w->addButton ("CANCELAR", 0);
            juce::Component::SafePointer<OhRightVoxAudioProcessorEditor> safe (this);
            auto* pr = &proc;
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, pr, w] (int res)
            {
                if (res == 1) { pr->saveUserPreset (w->getTextEditorContents ("n")); if (safe != nullptr) safe->repaint(); }
            }), true);
        }
        else if (r == 1001) { proc.deleteUserPreset (proc.getPresetName()); repaint(); }
    }
}

void OhRightVoxAudioProcessorEditor::showReply (const juce::String& s)
{
    reply = s; replyAlpha = 1.0f; repaint();
}

void OhRightVoxAudioProcessorEditor::runCommand (juce::String c)
{
    listening = false;
    const auto t = norm (c);
    if (t.trim().isEmpty()) { repaint(); return; }

    // abrir un módulo: "abrí el fet", "mostrame el eq"
    if (t.contains (" abri ") || t.contains (" abre ") || t.contains (" abrir ") || t.contains (" mostra") || t.contains (" anda ") || t.contains (" ir al "))
    {
        const int m = moduleFromText (t);
        if (m != -100) { openPage (m); showReply ("listo"); return; }
    }

    // presets: primero por nombre exacto (incluye los tuyos), después por artista o canción
    const auto names = presetNames();
    juce::String best; int bestLen = 0;
    for (auto& n : names)
    {
        const auto k = norm (n).trim();
        if (k.isNotEmpty() && t.contains (" " + k + " ") && k.length() > bestLen) { best = n; bestLen = k.length(); }
    }
    if (best.isEmpty())
        for (auto& a : aliases)
            if (t.contains (" " + juce::String (a.key) + " ") && (int) strlen (a.key) > bestLen && names.contains (a.preset)) { best = a.preset; bestLen = (int) strlen (a.key); }
    if (best.isEmpty())   // también busca presets del usuario que contengan alguna palabra dicha (ej. "duki" → "DUKI LEAD")
        for (auto& n : names)
        {
            juce::StringArray words; words.addTokens (norm (n), " ", "");
            for (auto& wd : words) if (wd.length() >= 4 && t.contains (" " + wd + " ")) { best = n; break; }
            if (best.isNotEmpty()) break;
        }

    if (best.isNotEmpty()) { loadPresetByName (best); showReply ("listo"); }
    else
    {
        const int m = moduleFromText (t);
        if (m != -100) { openPage (m); showReply ("listo"); }
        else showReply (juce::String (juce::CharPointer_UTF8 ("no encontré ese preset")));
    }
}

void OhRightVoxAudioProcessorEditor::timerCallback()
{
    ring.tick();
    if (page) page->updateMeters();
    list.repaint();

    const float pk = juce::jmax (proc.inPeak[0].load(), proc.inPeak[1].load());
    proc.inPeak[0] = 0.0f; proc.inPeak[1] = 0.0f;
    proc.outPeak[0] = 0.0f; proc.outPeak[1] = 0.0f;
    const float db = juce::Decibels::gainToDecibels (pk, -100.0f);
    inLevel = db > inLevel ? db : inLevel - 0.8f;

    // dictado: cuando dejás de hablar ~1.3 s, se ejecuta lo que dijiste
    const auto txt = cmd.getText();
    if (listening && txt.trim().isNotEmpty() && juce::Time::currentTimeMillis() - lastTyped > 1300)
    {
        runCommand (txt); cmd.clear();
    }
    else if (listening && txt.trim().isEmpty() && juce::Time::currentTimeMillis() - lastTyped > 12000)
        listening = false;

    if (replyAlpha > 0.0f)
    {
        const float before = replyAlpha;
        replyAlpha = juce::jmax (0.0f, replyAlpha - 1.0f / 90.0f);   // ~3 s
        if (before > 0.0f) repaint (0, 640, W, 70);
    }
    repaint (0, 20, W, 50);
    if (listening) repaint (0, 660, W, 30);
}
