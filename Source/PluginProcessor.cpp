#include <cstring>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::NormalisableRange<float> logRange(float lo, float hi)
    {
        juce::NormalisableRange<float> r(lo, hi);
        r.setSkewForCentre(std::sqrt(lo * hi));
        return r;
    }
}

OhRightVoxAudioProcessor::OhRightVoxAudioProcessor(bool isCopyEngine)
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout(! isCopyEngine)),
      isCopy(isCopyEngine)
{
    parameters.state.setProperty ("fetv", 2, nullptr);    // escala del FET-76 (ver applyFullState)
    parameters.state.setProperty ("pultv", 2, nullptr);   // curvas del TUBE-1A (ver applyFullState)
    parameters.state.setProperty ("optv", 2, nullptr);    // escala del OPTO-2A (ver applyFullState)
    parameters.state.setProperty ("dsv", 2, nullptr);     // de-esser estilo Sibilance (ver applyFullState)
    parameters.state.setProperty ("busv", 2, nullptr);    // BUS-4K -> VOX-1 (ver applyFullState)
    setChain({});   // orden por defecto
    if (! isCopy)
    {
        for (int k = 0; k < numCopies; ++k)
        {
            auto& c = copies[(size_t) k];
            c = std::make_unique<OhRightVoxAudioProcessor>(true);
            c->paramParent = &parameters;
            c->copyPrefix = "c" + juce::String(k + 2) + "_";
            for (auto* prm : c->getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(prm))
                    if (isCopyableParam(rp->paramID))
                        if (auto* hp = parameters.getParameter(c->copyPrefix + rp->paramID))
                            links.push_back(std::make_unique<Link>(rp, hp));
        }
        syncCopiesFromHostParams();
    }
}

bool OhRightVoxAudioProcessor::isMatchParam(const juce::String& id)
{
    return id == "matchOn" || id == "matchTrim" || (id.startsWith("mG") && id.length() <= 3);
}

std::vector<std::pair<juce::String, float>> OhRightVoxAudioProcessor::matchSnapshot()
{
    std::vector<std::pair<juce::String, float>> v;
    for (auto* prm : getParameters())
        if (auto* ap = dynamic_cast<juce::AudioProcessorParameterWithID*>(prm))
            if (isMatchParam(ap->paramID)) v.push_back({ ap->paramID, prm->getValue() });
    return v;
}

void OhRightVoxAudioProcessor::restoreMatch(const std::vector<std::pair<juce::String, float>>& v)
{
    for (auto& kv : v) if (auto* p = parameters.getParameter(kv.first)) p->setValueNotifyingHost(kv.second);
}

bool OhRightVoxAudioProcessor::isCopyableParam(const juce::String& id)
{
    static const char* pre[] = { "hpf", "lpf", "eq", "deess", "c76", "la", "pult", "dens", "vt", "bus", "air" };
    static const juce::StringArray unused { "busHf", "busHfF", "busHmf", "busHmfF", "busHmfQ", "busLmf", "busLmfF", "busLmfQ", "busLf", "busLfF", "busRatio", "busRel", "busFast" };
    if (unused.contains(id)) return false;
    for (auto* p : pre)
    {
        const int n = (int) std::strlen(p);
        if (id.startsWith(p) && id.length() > n && (juce::CharacterFunctions::isUpperCase(id[n]) || juce::CharacterFunctions::isDigit(id[n]))) return true;
    }
    return false;
}

void OhRightVoxAudioProcessor::syncCopiesFromHostParams()
{
    for (auto& l : links) if (std::abs(l->up.src->getValue() - l->up.dst->getValue()) > 1.0e-7f) l->up.src->setValueNotifyingHost(l->up.dst->getValue());
}

void OhRightVoxAudioProcessor::processChainOnly(juce::AudioBuffer<float>& stage, int numCh, int numSamples, const int* chain, int len)
{
    chainOnly = true;
    coLen = juce::jlimit(0, 16, len);
    for (int i = 0; i < coLen; ++i) coChain[i] = chain[i];
    float* ptrs[2] = { stage.getWritePointer(0), stage.getWritePointer(numCh > 1 ? 1 : 0) };
    juce::AudioBuffer<float> b(ptrs, numCh, numSamples);
    juce::MidiBuffer m;
    processBlock(b, m);
}

// estado completo: el del motor principal + el de cada copia (va adentro, como COPY1 / COPY2)
juce::ValueTree OhRightVoxAudioProcessor::fullState()
{
    return parameters.copyState();   // las copias ya están adentro (parámetros c2_ / c3_)
}

void OhRightVoxAudioProcessor::applyFullState(juce::ValueTree vt)
{
    juce::ValueTree old[numCopies];
    for (int k = 0; k < numCopies; ++k)   // sesiones guardadas con la 0.3.8: las copias venían aparte
    {
        old[k] = vt.getChildWithName("COPY" + juce::String(k + 1));
        if (old[k].isValid()) vt.removeChild(old[k], nullptr);
    }
    // v0.8: el FET-76 pasó a la escala real del equipo (INPUT 0..100 = -48..0 dB). Las sesiones y presets
    // guardados antes se convierten para que compriman lo mismo que cuando se guardaron.
    if ((int) vt.getProperty ("fetv", 1) < 2)
    {
        auto conv = [] (juce::ValueTree pt)
        {
            const auto id = pt.getProperty ("id").toString();
            if (id == "c76In" || id == "nyIn" || id.endsWith ("_c76In") || id.endsWith ("_nyIn"))
                pt.setProperty ("value", juce::jlimit (0.0, 100.0, 0.9375 * (double) pt.getProperty ("value") - 35.8), nullptr);
        };
        for (auto pt : vt) conv (pt);
        for (int k = 0; k < numCopies; ++k)
            if (old[k].isValid() && old[k].getNumChildren() > 0)
                for (auto pt : old[k].getChild (0)) conv (pt);
    }
    // v0.9.1: el TUBE-1A pasó a las curvas medidas del equipo (mucho más anchas y fuertes). Las sesiones
    // guardadas antes se convierten para que suenen casi igual que cuando se guardaron.
    if ((int) vt.getProperty ("pultv", 1) < 2)
    {
        auto conv = [] (juce::ValueTree pt)
        {
            const auto id = pt.getProperty ("id").toString();
            auto is = [&id] (const char* n) { return id == n || id.endsWith (juce::String ("_") + n); };
            const double v = (double) pt.getProperty ("value", 0.0);
            double k = -1.0;
            if (is ("pultLowBoost")) k = 0.63; else if (is ("pultLowAtten")) k = 0.6;
            else if (is ("pultHiBoost")) k = 0.55; else if (is ("pultHiAtten")) k = 0.8;
            if (k > 0.0) pt.setProperty ("value", juce::jlimit (0.0, 10.0, v * k), nullptr);
            else if (is ("pultHiBw")) pt.setProperty ("value", juce::jlimit (0.0, 10.0, (v - 5.0) * 2.0), nullptr);
        };
        for (auto pt : vt) conv (pt);
        for (int k = 0; k < numCopies; ++k)
            if (old[k].isValid() && old[k].getNumChildren() > 0)
                for (auto pt : old[k].getChild (0)) conv (pt);
    }
    // v0.9.1: el OPTO-2A pasó a la escala real del LA-2A (PEAK REDUCTION y GAIN). Se convierten para que
    // compriman y suenen igual que cuando se guardaron.
    if ((int) vt.getProperty ("optv", 1) < 2)
    {
        auto newPeak = [] (double p) { return p <= 70.0 ? -0.003618 * p * p + 0.676721 * p + 5.31426 : 35.0 + 0.17 * (p - 70.0); };
        auto newGain = [] (double p, double g)
        {
            const double h = p <= 70.0 ? -0.006247 * p * p + 0.363459 * p + 19.547267 : 14.4 - 0.511 * (p - 70.0);
            return h + 0.439 * (g - 30.0);
        };
        auto conv = [&] (juce::ValueTree params)
        {
            juce::ValueTree pk, gn;
            for (auto pt : params)
            {
                const auto id = pt.getProperty ("id").toString();
                if (id == "laPeak" || id.endsWith ("_laPeak")) pk = pt;
                if (id == "laGain" || id.endsWith ("_laGain")) gn = pt;
            }
            const double p = pk.isValid() ? (double) pk.getProperty ("value") : 35.0;
            const double g = gn.isValid() ? (double) gn.getProperty ("value") : 15.0;
            if (pk.isValid()) pk.setProperty ("value", juce::jlimit (0.0, 100.0, newPeak (p)), nullptr);
            if (gn.isValid()) gn.setProperty ("value", juce::jlimit (0.0, 100.0, newGain (p, g)), nullptr);
        };
        conv (vt);
        for (int k = 0; k < numCopies; ++k)
            if (old[k].isValid() && old[k].getNumChildren() > 0)
                conv (old[k].getChild (0));
    }
    // v0.9.2: el de-esser pasó a ser estilo Sibilance (THRESHOLD en dB, DETECTION, MODE). Se convierte el ajuste viejo
    // (THRESHOLD relativo 0..100, FREQ, WIDE) a uno que saque parecido en las eses.
    if ((int) vt.getProperty ("dsv", 1) < 2)
    {
        auto conv = [] (juce::ValueTree params)
        {
            juce::ValueTree am, fq, wd, rg, th, de, mo;
            for (auto pt : params)
            {
                const auto id = pt.getProperty ("id").toString();
                auto is = [&id] (const char* n) { return id == n || id.endsWith (juce::String ("_") + n); };
                if (is ("deessAmount")) am = pt; else if (is ("deessFreq")) fq = pt; else if (is ("deessWide")) wd = pt;
                else if (is ("deessRange")) rg = pt; else if (is ("deessThr")) th = pt; else if (is ("deessDet")) de = pt; else if (is ("deessMode")) mo = pt;
            }
            const double a = am.isValid() ? (double) am.getProperty ("value") : 30.0;
            const double f = fq.isValid() ? (double) fq.getProperty ("value") : 6500.0;
            const bool wide = wd.isValid() && (double) wd.getProperty ("value") > 0.5;
            const double thr = juce::jlimit (-72.0, 0.0, 84.744 - 0.20972 * a - 13.5075 * std::log (f));
            const double det = juce::jlimit (0.0, 100.0, 100.0 - 50.0 * std::log (0.74 * f / 2488.35) / std::log (4801.32 / 2488.35));
            juce::String pre;   // los motores copia usan un prefijo en los ids
            if (am.isValid()) pre = am.getProperty ("id").toString().upToLastOccurrenceOf ("deessAmount", false, false);
            else if (rg.isValid()) pre = rg.getProperty ("id").toString().upToLastOccurrenceOf ("deessRange", false, false);
            auto put = [&params, &pre] (juce::ValueTree t, const char* id, double v)
            {
                if (! t.isValid()) { t = juce::ValueTree ("PARAM"); t.setProperty ("id", pre + id, nullptr); params.appendChild (t, nullptr); }
                t.setProperty ("value", v, nullptr);
            };
            put (th, "deessThr", thr); put (de, "deessDet", det); put (mo, "deessMode", wide ? 0.0 : 50.0);
            if (rg.isValid() && a >= 60.0) rg.setProperty ("value", juce::jmax (18.0, (double) rg.getProperty ("value")), nullptr);
        };
        conv (vt);
        for (int k = 0; k < numCopies; ++k)
            if (old[k].isValid() && old[k].getNumChildren() > 0)
                conv (old[k].getChild (0));
    }
    // v0.9.4: el BUS-4K pasó a ser VOX-1 (una perilla COMPRESS + GATE + GAIN). Se traduce el ajuste viejo a uno parecido.
    if ((int) vt.getProperty ("busv", 1) < 2)
    {
        auto conv = [] (juce::ValueTree params)
        {
            juce::ValueTree th, ra, ou, cp, gn;
            for (auto pt : params)
            {
                const auto id = pt.getProperty ("id").toString();
                auto is = [&id] (const char* n) { return id == n || id.endsWith (juce::String ("_") + n); };
                if (is ("busThr")) th = pt; else if (is ("busRatioSel")) ra = pt; else if (is ("busOut")) ou = pt;
                else if (is ("vxComp")) cp = pt; else if (is ("vxGain")) gn = pt;
            }
            if (! th.isValid()) return;
            const double t = (double) th.getProperty ("value"), r = ra.isValid() ? (double) ra.getProperty ("value") : 0.0;
            const double o = ou.isValid() ? (double) ou.getProperty ("value") : 0.0;
            const double comp = juce::jlimit (0.0, 40.0, 6.0 + 3.0 * r - t);
            const juce::String pre = th.getProperty ("id").toString().upToLastOccurrenceOf ("busThr", false, false);
            auto put = [&params, &pre] (juce::ValueTree x, const char* id, double v)
            {
                if (! x.isValid()) { x = juce::ValueTree ("PARAM"); x.setProperty ("id", pre + id, nullptr); params.appendChild (x, nullptr); }
                x.setProperty ("value", v, nullptr);
            };
            put (cp, "vxComp", comp); put (gn, "vxGain", juce::jlimit (-24.0, 12.0, o));
        };
        conv (vt);
        for (int k = 0; k < numCopies; ++k)
            if (old[k].isValid() && old[k].getNumChildren() > 0)
                conv (old[k].getChild (0));
    }
    vt.setProperty ("busv", 2, nullptr);
    vt.setProperty ("dsv", 2, nullptr);
    vt.setProperty ("optv", 2, nullptr);
    vt.setProperty ("pultv", 2, nullptr);
    vt.setProperty ("fetv", 2, nullptr);
    parameters.replaceState(vt);
    for (int k = 0; k < numCopies; ++k)
        if (old[k].isValid() && old[k].getNumChildren() > 0)
            for (auto pt : old[k].getChild(0))
                if (auto* rp = parameters.getParameter("c" + juce::String(k + 2) + "_" + pt.getProperty("id").toString()))
                    rp->setValueNotifyingHost(rp->convertTo0to1((float) pt.getProperty("value")));
    syncCopiesFromHostParams();
    syncChainFromState();
}

const char* OhRightVoxAudioProcessor::moduleName(int id)
{
    static const char* n[M_COUNT] = { "PRE-73", "EQ", "VOX-1", "DE-ESSER", "FET-76", "TUBE-1A", "MULTI", "TUBE-5", "OPTO-2A", "VARI-MU", "AIR", "RESO", "NY-76" };
    return (id >= 0 && id < M_COUNT) ? n[id] : "";
}

const char* OhRightVoxAudioProcessor::moduleOnParam(int id)
{
    static const char* n[M_COUNT] = { "preOn", nullptr, "busOn", "deessOn", "c76On", "pultOn", "densOn", "vtOn", "laOn", "vmOn", "airOn", "resoOn", "nyOn" };
    return (id >= 0 && id < M_COUNT) ? n[id] : nullptr;
}

juce::Array<int> OhRightVoxAudioProcessor::getChain() const
{
    juce::Array<int> a;
    const int n = chainLen.load();
    for (int i = 0; i < n; ++i) a.add(chainAtom[(size_t) i].load());
    return a;
}

void OhRightVoxAudioProcessor::setChain(const juce::Array<int>& order)
{
    juce::Array<int> o;
    for (int v : order) if (isModuleAvailable(v) && ! o.contains(v)) o.add(v);
    if (order.isEmpty())
        o = { M_EQ, M_BUS, M_DEESS, M_FET, M_PULT, M_DENS, M_VT, M_LA, M_AIR };
    juce::StringArray sa;
    for (int i = 0; i < o.size() && i < 16; ++i) { chainAtom[(size_t) i].store(o[i]); sa.add(juce::String(o[i])); }
    chainLen.store(juce::jmin(16, o.size()));
    parameters.state.setProperty("chain", sa.joinIntoString(","), nullptr);
}

void OhRightVoxAudioProcessor::syncChainFromState()
{
    const auto str = parameters.state.getProperty("chain").toString();
    juce::Array<int> o;
    if (str.isNotEmpty())
    {
        juce::StringArray sa; sa.addTokens(str, ",", "");
        for (auto& t : sa) o.add(t.getIntValue());
    }
    else o = { M_EQ, M_DEESS, M_FET, M_PULT, M_DENS, M_VT, M_LA };   // proyectos viejos: la cadena de antes
    setChain(o);
    if (getChain().isEmpty()) setChain({});
}

juce::AudioProcessorValueTreeState::ParameterLayout OhRightVoxAudioProcessor::createParameterLayout(bool withCopyParams)
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;
    struct Collector { std::vector<std::unique_ptr<juce::RangedAudioParameter>> v; void add(std::unique_ptr<juce::RangedAudioParameter> p) { v.push_back(std::move(p)); } } layout;

    // entrada y noise gate
    layout.add(std::make_unique<APF>("inGain", "Input Gain", juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("gateBypass", "Gate Bypass", false));
    layout.add(std::make_unique<APF>("gateThr", "Gate Threshold", juce::NormalisableRange<float>(-80.0f, -10.0f, 0.5f), -45.0f));
    layout.add(std::make_unique<APF>("gateRel", "Gate Release", logRange(10.0f, 1000.0f), 200.0f));
    layout.add(std::make_unique<APF>("gateAtk", "Gate Attack", logRange(0.5f, 50.0f), 5.0f));

    // EQ de 5 puntos
    layout.add(std::make_unique<APB>("hpfOn", "Low Cut On", true));
    layout.add(std::make_unique<APC>("hpfSlope", "Low Cut Slope", juce::StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 0));
    layout.add(std::make_unique<APF>("hpfFreq", "Low Cut Freq", logRange(20.0f, 400.0f), 80.0f));
    layout.add(std::make_unique<APF>("eqLowFreq", "Low Freq", logRange(20.0f, 20000.0f), 120.0f));
    layout.add(std::make_unique<APF>("eqLowGain", "Low Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqLowQ", "Low Q", logRange(0.3f, 10.0f), 0.7071f));
    layout.add(std::make_unique<APF>("eqMidFreq", "Mid Freq", logRange(20.0f, 20000.0f), 500.0f));
    layout.add(std::make_unique<APF>("eqMidGain", "Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqMidQ", "Mid Q", logRange(0.3f, 10.0f), 0.9f));
    layout.add(std::make_unique<APF>("eqHiMidFreq", "Hi-Mid Freq", logRange(20.0f, 20000.0f), 3000.0f));
    layout.add(std::make_unique<APF>("eqHiMidGain", "Hi-Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqHiMidQ", "Hi-Mid Q", logRange(0.3f, 10.0f), 1.0f));
    layout.add(std::make_unique<APF>("eqHighFreq", "High Freq", logRange(20.0f, 20000.0f), 10000.0f));
    layout.add(std::make_unique<APF>("eqHighGain", "High Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqHighQ", "High Q", logRange(0.3f, 10.0f), 0.7071f));
    layout.add(std::make_unique<APF>("eqLoMidFreq", "Lo-Mid Freq", logRange(20.0f, 20000.0f), 250.0f));
    layout.add(std::make_unique<APF>("eqLoMidGain", "Lo-Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqLoMidQ", "Lo-Mid Q", logRange(0.3f, 10.0f), 1.0f));
    layout.add(std::make_unique<APF>("eqPresFreq", "Presence Freq", logRange(20.0f, 20000.0f), 6000.0f));
    layout.add(std::make_unique<APF>("eqPresGain", "Presence Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqPresQ", "Presence Q", logRange(0.3f, 10.0f), 1.0f));
    // EQ de puntos libres: tipo y encendido de cada punto, 2 puntos extra y filtro de agudos
    {
        static const char* bid[8]  = { "eqLow", "eqMid", "eqHiMid", "eqHigh", "eqLoMid", "eqPres", "eqX1", "eqX2" };
        static const int   btype[8] = { 1, 0, 0, 2, 0, 0, 0, 0 };   // 0 campana, 1 repisa de graves, 2 repisa de agudos
        for (int b = 0; b < 8; ++b)
        {
            const juce::String id (bid[b]);
            if (b >= 6)
            {
                layout.add(std::make_unique<APF>(id + "Freq", "Band " + juce::String(b + 1) + " Freq", logRange(20.0f, 20000.0f), b == 6 ? 1200.0f : 4000.0f));
                layout.add(std::make_unique<APF>(id + "Gain", "Band " + juce::String(b + 1) + " Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
                layout.add(std::make_unique<APF>(id + "Q", "Band " + juce::String(b + 1) + " Q", logRange(0.3f, 10.0f), 1.0f));
            }
            layout.add(std::make_unique<APC>(id + "Type", "Band " + juce::String(b + 1) + " Type", juce::StringArray { "Bell", "Low Shelf", "High Shelf" }, btype[b]));
            layout.add(std::make_unique<APB>(id + "On", "Band " + juce::String(b + 1) + " On", b < 6));
        }
        layout.add(std::make_unique<APB>("lpfOn", "High Cut On", false));
        layout.add(std::make_unique<APC>("lpfSlope", "High Cut Slope", juce::StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 0));
        layout.add(std::make_unique<APF>("lpfFreq", "High Cut Freq", logRange(1000.0f, 20000.0f), 20000.0f));
    }

    // de-esser (antes del compresor rápido)
    layout.add(std::make_unique<APB>("deessOn", "De-esser On", true));
    layout.add(std::make_unique<APF>("deessAmount", "De-esser Amount", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.0f));
    layout.add(std::make_unique<APB>("deessWide", "De-esser Wide", false));
    layout.add(std::make_unique<APF>("deessRange", "De-esser Range", juce::NormalisableRange<float>(2.0f, 24.0f, 0.1f), 12.0f));
    layout.add(std::make_unique<APB>("hq", "HQ Mode", false));
    layout.add(std::make_unique<APF>("deessFreq", "De-esser Frequency", logRange(2000.0f, 12000.0f), 6500.0f));
    // v0.9.2: de-esser estilo Sibilance (THRESHOLD en dB, DETECTION, MODE). deessAmount/deessFreq/deessWide quedan
    // solo para abrir sesiones viejas (se convierten en applyFullState).
    layout.add(std::make_unique<APF>("deessThr", "De-esser Threshold", juce::NormalisableRange<float>(-72.0f, 0.0f, 0.1f), -24.0f));
    layout.add(std::make_unique<APF>("deessDet", "De-esser Detection", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f));
    layout.add(std::make_unique<APF>("deessMode", "De-esser Mode", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f));
    layout.add(std::make_unique<APF>("deessBoxy", "De-esser Boxy", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("deessHarsh", "De-esser Harsh", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));

    // compresor rápido (estilo 1176)
    layout.add(std::make_unique<APB>("c76On", "Fast Comp On", true));
    layout.add(std::make_unique<APF>("c76In", "Fast Input", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 8.0f));
    layout.add(std::make_unique<APF>("c76Atk", "Fast Attack", logRange(0.02f, 0.8f), 0.2f));
    layout.add(std::make_unique<APF>("c76Rel", "Fast Release", logRange(50.0f, 1100.0f), 250.0f));
    layout.add(std::make_unique<APF>("c76Out", "Fast Output", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("c76Ratio", "Fast Ratio", juce::StringArray { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0));
    // NY-76: el mismo 1176 en paralelo (compresión New York): se aplasta fuerte y se mezcla con la voz sin comprimir
    layout.add(std::make_unique<APB>("nyOn", "NY Parallel On", false));
    layout.add(std::make_unique<APF>("nyIn", "NY Input", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.0f));
    layout.add(std::make_unique<APF>("nyAtk", "NY Attack", logRange(0.02f, 0.8f), 0.05f));
    layout.add(std::make_unique<APF>("nyRel", "NY Release", logRange(50.0f, 1100.0f), 120.0f));
    layout.add(std::make_unique<APF>("nyOut", "NY Output", juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), -10.0f));
    layout.add(std::make_unique<APC>("nyRatio", "NY Ratio", juce::StringArray { "4:1", "8:1", "12:1", "20:1", "ALL" }, 4));
    layout.add(std::make_unique<APF>("nyMix", "NY Mix", juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 35.0f));

    // compresor suave (estilo LA-2A)
    layout.add(std::make_unique<APB>("laOn", "Smooth Comp On", true));
    layout.add(std::make_unique<APF>("laPeak", "Peak Reduction", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 24.6f));
    layout.add(std::make_unique<APF>("laGain", "Smooth Gain", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 18.0f));
    layout.add(std::make_unique<APC>("laMode", "Smooth Mode", juce::StringArray { "COMPRESS", "LIMIT" }, 0));

    // delay
    // SFX: efectos de voz (antes del delay y la reverb)
    layout.add(std::make_unique<APB>("sfxOn", "SFX On", true));
    layout.add(std::make_unique<APB>("sfxDry", "SFX Original Voice", true));
    {
        const char* ids[9]   = { "sfxDouble", "sfxChorus", "sfxWide", "sfxSlap", "sfxLofi", "sfxRadio", "sfxTape", "sfxFlange", "sfxPitch" };
        const char* names[9] = { "Double", "Chorus", "Wide", "Slap", "Lo-Fi", "Radio", "Tape", "Flanger", "Pitch" };
        for (int i = 0; i < 9; ++i)
        {
            layout.add(std::make_unique<APB>(ids[i], juce::String("SFX ") + names[i], false));
            layout.add(std::make_unique<APF>(juce::String(ids[i]) + "Mix", juce::String("SFX ") + names[i] + " Mix",
                                             juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
        }
    }
    layout.add(std::make_unique<APF>("sfxP2", "SFX Width", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.7f));
    layout.add(std::make_unique<APF>("sfxP3", "SFX Motion", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.4f));
    layout.add(std::make_unique<APF>("sfxPitchSemi", "SFX Pitch Semitones", juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), -12.0f));
    layout.add(std::make_unique<APF>("sfxTone", "SFX Tone", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.75f));
    // STACK: voces dobladas desafinadas (pitch widener / doubler de varias voces)
    layout.add(std::make_unique<APB>("stackOn", "Stack On", false));
    layout.add(std::make_unique<APC>("stackVoices", "Stack Voices", juce::StringArray { "2", "4", "6" }, 1));
    layout.add(std::make_unique<APF>("stackWidth", "Stack Width", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 70.0f));
    layout.add(std::make_unique<APF>("stackMix", "Stack Mix", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.0f));
    layout.add(std::make_unique<APF>("stackDetune", "Stack Detune", juce::NormalisableRange<float>(0.0f, 25.0f, 0.1f), 10.0f));
    layout.add(std::make_unique<APF>("stackTime", "Stack Time", juce::NormalisableRange<float>(0.0f, 30.0f, 0.1f), 12.0f));
    layout.add(std::make_unique<APF>("stackLow", "Stack Low Cut", logRange(20.0f, 1000.0f), 150.0f));

    layout.add(std::make_unique<APF>("delayLow", "Delay Low Cut", logRange(20.0f, 2000.0f), 20.0f));
    layout.add(std::make_unique<APF>("delayHigh", "Delay High Cut", logRange(500.0f, 20000.0f), 20000.0f));
    layout.add(std::make_unique<APF>("reverbLow", "Reverb Low Cut", logRange(20.0f, 2000.0f), 20.0f));
    layout.add(std::make_unique<APF>("reverbHigh", "Reverb High Cut", logRange(500.0f, 20000.0f), 20000.0f));
    layout.add(std::make_unique<APB>("delayOn", "Delay On", true));
    layout.add(std::make_unique<APB>("delaySync", "Delay Sync", false));
    layout.add(std::make_unique<APC>("delayDiv", "Delay Note", juce::StringArray { "1/1", "1/2", "1/2 D", "1/2 T", "1/4", "1/4 D", "1/4 T", "1/8", "1/8 D", "1/8 T", "1/16", "1/16 D", "1/16 T", "1/32" }, 7));
    layout.add(std::make_unique<APC>("delayType", "Delay Type", juce::StringArray { "Tape", "Analog", "Digital", "Ping-Pong" }, 0));
    layout.add(std::make_unique<APF>("delayTime", "Delay Time", logRange(20.0f, 1000.0f), 250.0f));
    layout.add(std::make_unique<APB>("delayLR", "Delay L/R", false));
    layout.add(std::make_unique<APF>("delayDrive", "Delay Drive", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("delayDivR", "Delay Note R", juce::StringArray { "1/1", "1/2", "1/2 D", "1/2 T", "1/4", "1/4 D", "1/4 T", "1/8", "1/8 D", "1/8 T", "1/16", "1/16 D", "1/16 T", "1/32" }, 7));
    layout.add(std::make_unique<APF>("delayTimeR", "Delay Time R", logRange(20.0f, 1000.0f), 375.0f));
    layout.add(std::make_unique<APF>("delayFeedback", "Delay Feedback", juce::NormalisableRange<float>(0.0f, 0.9f, 0.01f), 0.3f));
    layout.add(std::make_unique<APF>("delayMix", "Delay Mix", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // reverb
    layout.add(std::make_unique<APB>("reverbOn", "Reverb On", true));
    layout.add(std::make_unique<APC>("reverbType", "Reverb Type", juce::StringArray { "Plate", "Hall", "Room", "Ambience", "Concert Hall", "Bright Hall", "Chamber" }, 0));
    layout.add(std::make_unique<APF>("reverbSize", "Reverb Size", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    layout.add(std::make_unique<APF>("reverbDecay", "Reverb Decay", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    layout.add(std::make_unique<APF>("reverbPre", "Reverb Pre-Delay", juce::NormalisableRange<float>(0.0f, 250.0f, 1.0f), 20.0f));
    layout.add(std::make_unique<APF>("reverbDuck", "Reverb Duck", juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f));
    layout.add(std::make_unique<APF>("reverbMix", "Reverb Mix", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // EQ tipo Pultec (al final de la cadena)
    layout.add(std::make_unique<APB>("pultOn", "Tube EQ On", true));
    layout.add(std::make_unique<APC>("pultLowFreq", "Tube EQ Low Freq", juce::StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
    layout.add(std::make_unique<APF>("pultLowBoost", "Tube EQ Low Boost", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("pultLowAtten", "Tube EQ Low Atten", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("pultHiFreq", "Tube EQ High Freq", juce::StringArray { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 3));
    layout.add(std::make_unique<APF>("pultHiBoost", "Tube EQ High Boost", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("pultHiBw", "Tube EQ Bandwidth", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 5.0f));
    layout.add(std::make_unique<APC>("pultAttFreq", "Tube EQ Atten Freq", juce::StringArray { "5 kHz", "10 kHz", "20 kHz" }, 1));
    layout.add(std::make_unique<APF>("pultHiAtten", "Tube EQ High Atten", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));

    layout.add(std::make_unique<APF>("output", "Output Trim", juce::NormalisableRange<float>(-18.0f, 12.0f, 0.1f), 0.0f));
    // v17: DENSITY, color del EQ y ducking del delay
    layout.add(std::make_unique<APB>("densOn", "Density On", false));
    layout.add(std::make_unique<APF>("densAmt", "Density Amount", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 3.0f));
    layout.add(std::make_unique<APC>("densSpeed", "Density Speed", juce::StringArray { "FAST", "MED", "SLOW" }, 1));
    layout.add(std::make_unique<APF>("densDepth", "Density Depth", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APF>("densUp", "Density Upward", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APF>("densDown", "Density Downward", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APF>("densThr", "Density Threshold", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densLowG", "Density Low Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densMidG", "Density Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densHighG", "Density High Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densXLo", "Density Low Crossover", juce::NormalisableRange<float>(60.0f, 400.0f, 1.0f, 0.5f), 88.0f));
    layout.add(std::make_unique<APF>("densXHi", "Density High Crossover", juce::NormalisableRange<float>(1500.0f, 6000.0f, 1.0f, 0.5f), 2500.0f));
    layout.add(std::make_unique<APF>("densOut", "Density Output", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("eqColor", "EQ Color", false));
    // TUBE-5 EQ
    layout.add(std::make_unique<APB>("vtOn", "Tube-5 On", false));
    layout.add(std::make_unique<APC>("vtLoCutF", "Tube-5 Low Cut Freq", juce::StringArray { "30", "40", "100", "400" }, 1));
    layout.add(std::make_unique<APF>("vtLoCut", "Tube-5 Low Cut", juce::NormalisableRange<float>(0.0f, 18.0f, 2.0f), 0.0f));
    layout.add(std::make_unique<APC>("vtLoBoostF", "Tube-5 Low Boost Freq", juce::StringArray { "20", "40", "60", "100", "140" }, 4));
    layout.add(std::make_unique<APF>("vtLoBoost", "Tube-5 Low Boost", juce::NormalisableRange<float>(0.0f, 16.0f, 2.0f), 0.0f));
    layout.add(std::make_unique<APC>("vtMidF", "Tube-5 Mid Cut Freq", juce::StringArray { "200", "300", "400", "500", "600", "700", "1.5k", "3k" }, 0));
    layout.add(std::make_unique<APF>("vtMid", "Tube-5 Mid Cut", juce::NormalisableRange<float>(0.0f, 16.0f, 2.0f), 0.0f));
    layout.add(std::make_unique<APC>("vtHiBoostF", "Tube-5 High Boost Freq", juce::StringArray { "1.5k", "3k", "4k", "5k", "8k", "10k", "12k", "16k" }, 6));
    layout.add(std::make_unique<APF>("vtHiBoost", "Tube-5 High Boost", juce::NormalisableRange<float>(0.0f, 14.0f, 2.0f), 0.0f));
    layout.add(std::make_unique<APF>("vtHfQ", "Tube-5 HF Q", juce::NormalisableRange<float>(0.6f, 1.7f, 0.01f), 0.8f));
    layout.add(std::make_unique<APC>("vtHiCutF", "Tube-5 High Cut Freq", juce::StringArray { "1.7k", "4k", "10k", "28k" }, 1));
    layout.add(std::make_unique<APF>("vtHiCut", "Tube-5 High Cut", juce::NormalisableRange<float>(0.0f, 14.0f, 2.0f), 0.0f));
    layout.add(std::make_unique<APF>("vtIn", "Tube-5 Input Level", juce::NormalisableRange<float>(-9.0f, 9.0f, 1.0f), 0.0f));
    layout.add(std::make_unique<APB>("vtTube", "Tube-5 Tubes", true));
    layout.add(std::make_unique<APF>("delayDuck", "Delay Duck", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("bypass", "Bypass", false));
    layout.add(std::make_unique<APB>("lvlMatch", "Level Match", false));   // iguala el volumen de salida al de entrada (comparar sin engañarse)

    // ===== v33: módulos nuevos =====
    // PRE-73 (estilo Neve 1073): ganancia por pasos MIC / LINE, HPF por pasos, EQ de 3 bandas
    layout.add(std::make_unique<APB>("preOn", "PRE-73 On", false));
    layout.add(std::make_unique<APC>("preSrc", "PRE-73 Input", juce::StringArray { "MIC", "LINE" }, 1));
    layout.add(std::make_unique<APC>("preMic", "PRE-73 Mic Gain", juce::StringArray { "-80", "-75", "-70", "-65", "-60", "-55", "-50", "-45", "-40", "-35", "-30", "-25", "-20" }, 6));
    layout.add(std::make_unique<APC>("preLine", "PRE-73 Line Gain", juce::StringArray { "-20", "-15", "-10", "-5", "0", "+5", "+10" }, 4));
    layout.add(std::make_unique<APC>("preHpf", "PRE-73 HPF", juce::StringArray { "OFF", "50", "80", "160", "300" }, 0));
    layout.add(std::make_unique<APF>("preHf", "PRE-73 HF 12k", juce::NormalisableRange<float>(-16.0f, 16.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("preMidF", "PRE-73 Mid Freq", juce::StringArray { "OFF", "360", "700", "1.6k", "3.2k", "4.8k", "7.2k" }, 4));
    layout.add(std::make_unique<APF>("preMid", "PRE-73 Mid Gain", juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("preLfF", "PRE-73 LF Freq", juce::StringArray { "OFF", "35", "60", "110", "220" }, 3));
    layout.add(std::make_unique<APF>("preLf", "PRE-73 LF Gain", juce::NormalisableRange<float>(-16.0f, 16.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("preEq", "PRE-73 EQ In", true));
    layout.add(std::make_unique<APB>("prePhase", "PRE-73 Phase", false));
    layout.add(std::make_unique<APB>("prePad", "PRE-73 Pad", false));
    layout.add(std::make_unique<APF>("preOut", "PRE-73 Output", juce::NormalisableRange<float>(-24.0f, 10.0f, 0.1f), 0.0f));

    // BUS-4K (estilo SSL 4000): EQ de 4 bandas + compresor
    layout.add(std::make_unique<APB>("busOn", "VOX-1 On", false));
    layout.add(std::make_unique<APF>("busHf", "BUS-4K HF Gain", juce::NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("busHfF", "BUS-4K HF Freq", logRange(1500.0f, 16000.0f), 8000.0f));
    layout.add(std::make_unique<APF>("busHmf", "BUS-4K HMF Gain", juce::NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("busHmfF", "BUS-4K HMF Freq", logRange(600.0f, 7000.0f), 2500.0f));
    layout.add(std::make_unique<APF>("busHmfQ", "BUS-4K HMF Q", logRange(0.4f, 4.0f), 1.0f));
    layout.add(std::make_unique<APF>("busLmf", "BUS-4K LMF Gain", juce::NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("busLmfF", "BUS-4K LMF Freq", logRange(200.0f, 2500.0f), 400.0f));
    layout.add(std::make_unique<APF>("busLmfQ", "BUS-4K LMF Q", logRange(0.4f, 4.0f), 1.0f));
    layout.add(std::make_unique<APF>("busLf", "BUS-4K LF Gain", juce::NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("busLfF", "BUS-4K LF Freq", logRange(30.0f, 450.0f), 100.0f));
    layout.add(std::make_unique<APF>("busRatio", "BUS-4K Ratio", juce::NormalisableRange<float>(1.0f, 20.0f, 0.1f, 0.4f), 1.0f));
    layout.add(std::make_unique<APF>("busThr", "BUS-4K Threshold", juce::NormalisableRange<float>(-20.0f, 10.0f, 0.1f), 10.0f));
    layout.add(std::make_unique<APF>("busRel", "BUS-4K Release", logRange(0.1f, 4.0f), 0.3f));
    layout.add(std::make_unique<APB>("busFast", "BUS-4K Fast Attack", true));
    // compresor del bus como el SSL G: ratios, ataques y releases por pasos, con AUTO
    layout.add(std::make_unique<APC>("busRatioSel", "BUS-4K Ratio Steps", juce::StringArray { "2:1", "4:1", "10:1" }, 0));
    layout.add(std::make_unique<APC>("busAtkSel", "BUS-4K Attack Steps", juce::StringArray { "0.1", "0.3", "1", "3", "10", "30" }, 4));
    layout.add(std::make_unique<APC>("busRelSel", "BUS-4K Release Steps", juce::StringArray { "0.1", "0.3", "0.6", "1.2", "AUTO" }, 4));
    layout.add(std::make_unique<APF>("busOut", "BUS-4K Output", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    // VOX-1 (reemplaza al BUS-4K desde v0.9.4): compresor de voz de una sola perilla + gate + ganancia con limitador
    layout.add(std::make_unique<APF>("vxComp", "VOX-1 Compress", juce::NormalisableRange<float>(0.0f, 40.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("vxGate", "VOX-1 Gate", juce::NormalisableRange<float>(-80.0f, 0.0f, 0.1f), -80.0f));
    layout.add(std::make_unique<APF>("vxGain", "VOX-1 Gain", juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));

    // VARI-MU (estilo Fairchild 670)
    layout.add(std::make_unique<APB>("vmOn", "VARI-MU On", false));
    layout.add(std::make_unique<APF>("vmIn", "VARI-MU Input", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 5.0f));
    layout.add(std::make_unique<APF>("vmThr", "VARI-MU Threshold", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 3.0f));
    layout.add(std::make_unique<APC>("vmTc", "VARI-MU Time Constant", juce::StringArray { "1", "2", "3", "4", "5", "6" }, 2));
    layout.add(std::make_unique<APF>("vmDc", "VARI-MU DC Threshold", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 5.0f));
    layout.add(std::make_unique<APF>("vmOut", "VARI-MU Output", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    // AIR (estilo Fresh Air)
    layout.add(std::make_unique<APB>("airOn", "AIR On", false));
    layout.add(std::make_unique<APF>("airMid", "AIR Mid Air", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("airHigh", "AIR High Air", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("airTrim", "AIR Trim", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    // RESO (estilo soothe)
    layout.add(std::make_unique<APB>("resoOn", "RESO On", false));
    layout.add(std::make_unique<APF>("resoDepth", "RESO Depth", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 4.0f));
    layout.add(std::make_unique<APF>("resoSharp", "RESO Sharpness", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 4.5f));
    layout.add(std::make_unique<APF>("resoSel", "RESO Selectivity", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 3.5f));
    layout.add(std::make_unique<APF>("resoMix", "RESO Mix", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));

    // AJUSTAR A MI VOZ (no forma parte de los presets: se mantiene al cambiar de preset)
    layout.add(std::make_unique<APB>("matchOn", "Mi Voz On", false));
    layout.add(std::make_unique<APF>("matchTrim", "Mi Voz Nivel", juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    for (int b = 0; b < 10; ++b)
        layout.add(std::make_unique<APF>("mG" + juce::String(b), "Mi Voz Banda " + juce::String(b + 1), juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    // parámetros de las copias de módulos (c2_ = segunda vez en la cadena, c3_ = tercera): automatizables desde el DAW
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> extra;
    if (withCopyParams)
        for (int k = 2; k <= numCopies + 1; ++k)
            for (auto& p : layout.v)
            {
                if (! isCopyableParam(p->paramID)) continue;
                const juce::String id = "c" + juce::String(k) + "_" + p->paramID, nm = "#" + juce::String(k) + " " + p->getName(60);
                if (auto* f = dynamic_cast<juce::AudioParameterFloat*>(p.get()))
                    extra.push_back(std::make_unique<APF>(id, nm, f->range, f->range.convertFrom0to1(p->getDefaultValue())));
                else if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(p.get()))
                    extra.push_back(std::make_unique<APC>(id, nm, c->choices, juce::roundToInt(p->getDefaultValue() * (float) juce::jmax(1, c->choices.size() - 1))));
                else if (auto* b = dynamic_cast<juce::AudioParameterBool*>(p.get()))
                    extra.push_back(std::make_unique<APB>(id, nm, p->getDefaultValue() > 0.5f));
                else if (auto* i = dynamic_cast<juce::AudioParameterInt*>(p.get()))
                    extra.push_back(std::make_unique<juce::AudioParameterInt>(id, nm, i->getRange().getStart(), i->getRange().getEnd(), (int) p->convertFrom0to1(p->getDefaultValue())));
            }
    juce::AudioProcessorValueTreeState::ParameterLayout out;
    for (auto& p : layout.v) out.add(std::move(p));
    for (auto& p : extra) out.add(std::move(p));
    return out;
}

void OhRightVoxAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    for (auto& c : copies) if (c) { c->setPlayConfigDetails(2, 2, sampleRate, samplesPerBlock); c->prepareToPlay(sampleRate, samplesPerBlock); }
    stageBuf.setSize(2, juce::jmax(samplesPerBlock, 2048), false, true, false);
    currentSampleRate = sampleRate;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock,
                                  (juce::uint32) getTotalNumOutputChannels() };
    reverb.prepare(spec);
    reverb.reset();
    laLen = juce::jmax(1, (int) std::lround(sampleRate * 0.002));
    for (auto& b : laBuf) b.assign((size_t) laLen, 0.0f);
    laPos = 0;
    olLen = juce::jmax(1, (int) std::lround(sampleRate * 0.001));
    for (auto& b : olBuf) b.assign((size_t) olLen + 1, 0.0f);
    for (auto& b : olDry) b.assign((size_t) olLen + 1, 0.0f);
    olMinBuf.assign((size_t) olLen + 1, 1.0f); olBox.assign((size_t) olLen + 1, 1.0f); olBoxSum = (double) (olLen + 1); olPos = 0;
    setLatencySamples(laLen + orvdsp::Os2::delay * kMaxOs + olLen + 1);
    for (auto& b : compBuf) b.assign(512, 0.0f);
    compW = 0; compCur = compPrev = -1; compX = 1.0f;
    fdn.prepare(sampleRate); fdn.reset(); revDuckEnv = 0.0f; revDuckGain = 1.0f;
    {
        juce::dsp::ProcessSpec ds { sampleRate, (juce::uint32) samplesPerBlock, 2 };
        using T = juce::dsp::LinkwitzRileyFilterType;
        dLp1.setType(T::lowpass);  dHp1.setType(T::highpass);
        dLp2.setType(T::lowpass);  dHp2.setType(T::highpass);  dAp2.setType(T::allpass);
        dLp1.setCutoffFrequency(88.0f);   dHp1.setCutoffFrequency(88.0f);
        dLp2.setCutoffFrequency(2500.0f); dHp2.setCutoffFrequency(2500.0f); dAp2.setCutoffFrequency(2500.0f);
        for (auto* f : { &dLp1, &dHp1, &dLp2, &dHp2, &dAp2 }) { f->prepare(ds); f->reset(); }
        dsXo.prepare(ds); dsXo.reset(); dsE = dsB = 0.0f;
        for (auto& v : modFade) v = -1.0f; outGainSm = inGainSm = -1.0f;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 10; ++k) { matchF[c][k].coefficients = orvdsp::matchCoeffs(sampleRate, k, 0.0f); matchF[c][k].reset(); }
        matchCache[10] = -1.0f;
        for (auto& v : dEnv) v = 0.0f;
        for (auto& v : dGainDb) v = 0.0f;
        duckEnv = 0.0f; duckGain = 1.0f;
        for (auto& a : adaaFet) a.reset();
        fetMain.reset(); fetNy.reset(); opto.reset();
        for (auto& a : adaaTape) a.reset();
        for (auto& a : adaaColor) a.reset();
        for (auto& a : adaaVt) a.reset();
        for (int c = 0; c < 2; ++c) { vtLoCut[c].reset(); vtLoBoost[c].reset(); vtMid[c].reset(); vtHiBoost[c].reset(); vtHiCut[c].reset(); }
        for (auto& v : vtCache) v = -1.0e9f;
        for (int c = 0; c < 2; ++c) { adaaRadio[c].reset(); adaaRadio2[c].reset(); }
        for (int c = 0; c < 2; ++c) { osColor[c] = {}; osFet[c] = {}; osVt[c] = {}; osVtOut[c] = {}; osTape[c] = {}; osDly[c] = {}; airExcF[c].reset(); }
        radioEnv[0] = radioEnv[1] = radioDc[0] = radioDc[1] = 0.0f; deessLowEnv = sibSm = 0.0f; for (auto& r : dsLow) r[0] = r[1] = 0.0f;
    }
    for (int c = 0; c < 2; ++c)
    {
        hpf[c].reset(); for (auto& hx : hpfX[c]) hx.reset(); lpf[c].reset(); for (auto& lx : lpfX[c]) lx.reset(); for (auto& bf : bandF[c]) bf.reset();
    }
    for (auto& v : eqCache) v = -1.0e9f;   // fuerza a recalcular los filtros
    for (auto& v : pultCache) v = -1.0e9f;
    state1176 = stF1176 = stS1176 = stateLA = 0.0f; laMs = 0.0f;
    gateEnv = 0.0f; gateGain = 1.0f; gateOpen = false; gateHold = 0;
    for (int c = 0; c < 2; ++c)
    {
        deessBand[c].reset(); for (auto& pf : pultF) pf[c].reset();
    }
    deessCache = -1.0f; deessEnv = 0.0f; deessState = 0.0f;
    sib.reset(); sibCache[0] = -1.0e9f;
    {   // bandas dinámicas: CAJA (~400 Hz) y FILO (~3.3 kHz)
        auto bx = orvdsp::C::makeBandPass(sampleRate, 420.0, 1.1);
        auto hr = orvdsp::C::makeBandPass(sampleRate, 3300.0, 1.3);
        for (int c = 0; c < 2; ++c) { boxyBand[c].reset(); harshBand[c].reset(); *boxyBand[c].coefficients = *bx; *harshBand[c].coefficients = *hr; }
        for (auto& v : dynEnv) v = 0.0f; for (auto& v : dynState) v = 0.0f;
    }
    for (auto& v : listenBuf) v.assign((size_t) juce::jmax(samplesPerBlock, 8192), 0.0f);
    for (auto& v : eqSoloBuf) v.assign((size_t) juce::jmax(samplesPerBlock, 8192), 0.0f);
    for (auto& f : soloF) f.reset();
    soloCache[0] = -2.0f;
    for (auto& v : pultCache) v = -1.0e9f;
    reverbBuf.setSize(2, juce::jmax(samplesPerBlock, 64), false, true, true);
    sfxSize = (int) (sampleRate * 0.1) + 8;
    for (auto& b : sfxBuf) b.assign((size_t) sfxSize, 0.0f);
    stackSize = (int) (sampleRate * 0.12) + 8;
    stackBuf.assign((size_t) stackSize, 0.0f); stackWrite = 0;
    for (auto& v : stackPh) v = 0.0f;
    stackHp[0] = stackHp[1] = 0.0f; stackMixSm = 0.0f;
    flFb[0] = flFb[1] = 0.0f; flPh = 0.0f; pitchPh = 0.0f; pitchSh.prepare(sampleRate);
    sfxWrite = 0; for (auto& r : sfxLp) r[0] = r[1] = 0.0f; for (auto& r : sfxLp2) r[0] = r[1] = 0.0f; for (auto& r : sfxHp) r[0] = r[1] = 0.0f; tapeLp[0] = tapeLp[1] = 0.0f;
    for (auto& r : radioHp) r[0] = r[1] = 0.0f; for (auto& r : radioLp) r[0] = r[1] = r[2] = 0.0f; lofiHold[0] = lofiHold[1] = 0.0f; lofiCount = 0;
    delaySize = (int) (sampleRate * 4.1) + 8;   // alcanza para 1/1 a 60 BPM
    for (auto& b : preBuf) b.assign((size_t) ((int) (sampleRate * 0.3) + 8), 0.0f);
    preWrite = 0; revTypeCache = -1; revLoCache = revHiCache = -1.0f; reverbWasOn = true;
    for (int c = 0; c < 2; ++c) { wetHp[c].reset(); wetLp[c].reset(); }
    for (auto& b : delayBuf) b.assign((size_t) delaySize, 0.0f);
    delayWrite = 0; fbLp[0] = fbLp[1] = 0.0f; lfoPhase = 0.0f;
    dTimeSm = -1.0f; dTimeSmR = -1.0f; dWetSm = 0.0f; dNormSm = 1.0f; dFbSm = 0.0f; outLimG = 1.0f;
    for (auto& e : dEq) for (auto& v : e) v = 0.0f;
    for (int c = 0; c < 2; ++c) { revLo[c].reset(); revHi[c].reset(); }
    for (int c = 0; c < 2; ++c)
    {
        preHp[c][0].reset(); preHp[c][1].reset(); preLf[c].reset(); preMid[c].reset(); preHf[c].reset();
        adaaPre[c].reset(); osPre[c] = {}; preDc[c] = 0.0f;
        for (auto& f : busF[c]) f.reset();
        adaaVm[c].reset(); airMidF[c].reset(); airHiF[c].reset(); adaaAir[c][0].reset(); adaaAir[c][1].reset();
        for (auto& f : resoBp[c]) f.reset();
    }
    for (auto& v : preCache) v = -1.0e9f;
    for (auto& v : busCache) v = -1.0e9f;
    busEnv = busGr = busGrS = 0.0f; vxGr = vxGateDb = 0.0f; vxDet = vxWinCur = vxWinPrev = -160.0f; vxMs = 0.0f; vxLim = 1.0f; vxGateHold = vxHold = 0; busLp[0] = busLp[1] = 0.0f; laSlow = laMem = 0.0f; laHp[0] = laHp[1] = 0.0f; airEnvF = 0.0f; airGmS = airGhS = 0.0f; vmEnv = vmGr = vmGrSlow = vmGrSlow2 = 0.0f; airEnvM = airEnvH = 0.0f;
    for (int k = 0; k < resoN; ++k) { resoEnv[k] = 0.0f; resoGr[k] = 0.0f; }
    resoRef = 0.0f; resoCache[0] = resoCache[1] = -1.0f;
    {
        using C = juce::dsp::IIR::Coefficients<float>;
        const float nyq = (float) (0.45 * sampleRate);
        // MID AIR: banda ancha de presencia (2,5-10 kHz, centro 5 kHz); HIGH AIR: lo de arriba de 10 kHz
        auto cm = C::makeBandPass(sampleRate, juce::jmin(5000.0f, nyq), 0.6f);
        auto ch = C::makeHighShelf(sampleRate, juce::jmin(10000.0f, nyq), 0.6f, 3.98f);   // +12 dB; se usa (shelf - seco): sin cancelaciones de fase
        auto ce = C::makeHighPass(sampleRate, juce::jmin(8000.0f, nyq), 0.7071f);
        auto cl = C::makeLowPass(sampleRate, juce::jmin(7000.0f, nyq), 0.7071f);
        for (int c = 0; c < 2; ++c) { *airMidF[c].coefficients = *cm; *airHiF[c].coefficients = *ch; *airExcF[c].coefficients = *ce;
                                      for (auto& f : airExcLp[c]) { *f.coefficients = *cl; f.reset(); } }
    }
}

void OhRightVoxAudioProcessor::releaseResources() {}

bool OhRightVoxAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return in == out && (out == juce::AudioChannelSet::mono()
                         || out == juce::AudioChannelSet::stereo());
}

static inline bool eqIsDiscrete(int i) { return i == 1 || i == 3 || (i >= 4 && (i - 4) % 5 == 3); }
static inline bool eqIsLog(int i) { return i == 0 || i == 2 || (i >= 4 && ((i - 4) % 5 == 0 || (i - 4) % 5 == 2)); }

void OhRightVoxAudioProcessor::updateEq(const float (&v)[44])
{
    // objetivo: un punto apagado = ganancia 0 (así prender/apagar también es suave)
    float t[44];
    for (int i = 0; i < 44; ++i) t[i] = v[i];
    for (int b = 0; b < 8; ++b) { const int o = 4 + b * 5; t[o + 1] = v[o + 4] > 0.5f ? v[o + 1] : 0.0f; t[o + 4] = 1.0f; }
    const bool snap = eqCache[0] < -1.0e8f;   // recién preparado: sin rampa
    bool changed = snap, structural = snap;
    for (int i = 0; i < 44; ++i)
        if (std::abs(t[i] - eqTgt[i]) > 1.0e-6f) { changed = true; if (eqIsDiscrete(i)) structural = true; }
    if (! changed) return;
    for (int i = 0; i < 44; ++i) eqTgt[i] = t[i];
    eqCache[0] = 0.0f;
    if (snap) { for (int i = 0; i < 44; ++i) eqSm[i] = eqTgt[i]; eqMoving = false; applyEqCoeffs(eqSm, true); return; }
    if (structural)   // cambió un tipo o una pendiente: eso salta, lo demás sigue la rampa
    {
        for (int i = 0; i < 44; ++i) if (eqIsDiscrete(i)) eqSm[i] = eqTgt[i];
        applyEqCoeffs(eqSm, true);
    }
    eqMoving = true; eqCountdown = 0;
}

void OhRightVoxAudioProcessor::stepEqSmooth(int n)
{
    // rampa de ~25 ms (frecuencia y Q en escala logarítmica, ganancia en dB): sin clics ni "escalones"
    const float a = 1.0f - std::exp(-(float) n / (0.025f * (float) currentSampleRate));
    bool done = true;
    for (int i = 0; i < 44; ++i)
    {
        if (eqIsDiscrete(i)) continue;
        const float tg = eqTgt[i], sm = eqSm[i];
        if (eqIsLog(i) && tg > 0.0f && sm > 0.0f)
        {
            const float d = std::log(tg / sm);
            if (std::abs(d) < 2.0e-4f) eqSm[i] = tg; else { eqSm[i] = sm * std::exp(a * d); done = false; }
        }
        else
        {
            const float d = tg - sm;
            if (std::abs(d) < 2.0e-3f) eqSm[i] = tg; else { eqSm[i] = sm + a * d; done = false; }
        }
    }
    if (done) eqMoving = false;
    applyEqCoeffs(eqSm, false);
}

void OhRightVoxAudioProcessor::applyEqCoeffs(const float* v, bool rebuild)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    const double sr = currentSampleRate;
    const double nyq = 0.45 * sr;
    auto gl = [](float db) { return (double) juce::Decibels::decibelsToGain(db); };
    // cortes: 12 dB/oct (1 etapa), 24 (2 etapas Butterworth) o 48 (4 etapas Butterworth)
    static const float q24[2] = { 0.5412f, 1.3066f };
    static const float q48[4] = { 0.5098f, 0.6013f, 0.8999f, 2.5629f };
    auto cutQ = [&](int slope, int k) { return slope == 0 ? 0.7071f : (slope == 1 ? q24[juce::jmin(k, 1)] : q48[juce::jmin(k, 3)]); };
    auto put = [rebuild](Filter& f, const orvdsp::Bq5& q)
    {
        if (rebuild || f.coefficients->coefficients.size() != 5)
            *f.coefficients = C((float) q.k[0], (float) q.k[1], (float) q.k[2], 1.0f, (float) q.k[3], (float) q.k[4]);
        else { float* r = f.coefficients->getRawCoefficients(); for (int i = 0; i < 5; ++i) r[i] = (float) q.k[i]; }
    };
    const int hs = juce::jlimit(0, 2, juce::roundToInt(v[1]));
    hpfStages = hs == 0 ? 1 : (hs == 1 ? 2 : 4);
    const double hf = juce::jlimit(10.0, nyq, (double) v[0]);
    const auto cHpf = orvdsp::bqHighPass(sr, hf, cutQ(hs, 0));
    orvdsp::Bq5 cHpfX[3];
    for (int k = 0; k < 3; ++k) cHpfX[k] = orvdsp::bqHighPass(sr, hf, hs == 0 ? 0.7071f : cutQ(hs, k + 1));
    const int ls = juce::jlimit(0, 2, juce::roundToInt(v[3]));
    lpfStages = ls == 0 ? 1 : (ls == 1 ? 2 : 4);
    const double lf = juce::jlimit(20.0, nyq, (double) v[2]);
    const auto cLpf = orvdsp::bqLowPass(sr, lf, cutQ(ls, 0));
    orvdsp::Bq5 cLpfX[3];
    for (int k = 0; k < 3; ++k) cLpfX[k] = orvdsp::bqLowPass(sr, lf, ls == 0 ? 0.7071f : cutQ(ls, k + 1));
    orvdsp::Bq5 cb[8];
    for (int b = 0; b < 8; ++b)
    {
        const float* q = v + 4 + b * 5;   // freq, ganancia (0 si está apagado), Q, tipo
        if (std::abs(q[1]) < 1.0e-4f) { cb[b] = orvdsp::Bq5 {}; continue; }
        const double gf = gl(q[1]);
        const double f = juce::jlimit(20.0, nyq, (double) q[0]);
        const int type = juce::jlimit(0, 2, juce::roundToInt(q[3]));
        if (type == 1)      cb[b] = orvdsp::bqShelf(sr, f, juce::jlimit(0.3, 4.0, (double) q[2]), gf, false);
        else if (type == 2) cb[b] = orvdsp::bqShelf(sr, f, juce::jlimit(0.3, 4.0, (double) q[2]), gf, true);
        else                cb[b] = orvdsp::bqPeakMatched(sr, f, juce::jmax(0.05, (double) q[2]), gf);
    }
    for (int c = 0; c < 2; ++c)
    {
        put(hpf[c], cHpf);
        for (int k = 0; k < 3; ++k) put(hpfX[c][k], cHpfX[k]);
        put(lpf[c], cLpf);
        for (int k = 0; k < 3; ++k) put(lpfX[c][k], cLpfX[k]);
        for (int b = 0; b < 8; ++b) put(bandF[c][b], cb[b]);
    }
}

void OhRightVoxAudioProcessor::vtMakeCoeffs(double sr, const float (&v)[11], juce::dsp::IIR::Coefficients<float>::Ptr (&out)[5])
{
    using C = juce::dsp::IIR::Coefficients<float>;
    const float nyq = (float) (0.45 * sr);
    auto g = [](float db) { return juce::Decibels::decibelsToGain(db); };
    out[0] = C::makeLowShelf(sr, juce::jmin(v[0], nyq), 0.6f, g(-v[1]));
    out[1] = C::makeLowShelf(sr, juce::jmin(v[2], nyq), 0.6f, g(v[3]));
    out[2] = C::makePeakFilter(sr, juce::jmin(v[4], nyq), 0.8f, g(-v[5]));
    out[3] = C::makePeakFilter(sr, juce::jmin(v[6], nyq), juce::jmax(0.3f, v[8]), g(v[7]));
    out[4] = C::makeHighShelf(sr, juce::jmin(v[9], nyq), 0.6f, g(-v[10]));
}

void OhRightVoxAudioProcessor::updateVt(const float (&v)[11])
{
    bool changed = false;
    for (int i = 0; i < 11; ++i)
        if (std::abs(v[i] - vtCache[i]) > 1.0e-6f) changed = true;
    if (! changed) return;
    for (int i = 0; i < 11; ++i) vtCache[i] = v[i];
    juce::dsp::IIR::Coefficients<float>::Ptr k[5];
    vtMakeCoeffs(currentSampleRate, v, k);
    auto c1 = k[0], c2 = k[1], c3 = k[2], c4 = k[3], c5 = k[4];
    for (int c = 0; c < 2; ++c)
    {
        *vtLoCut[c].coefficients = *c1;   *vtLoBoost[c].coefficients = *c2;  *vtMid[c].coefficients = *c3;
        *vtHiBoost[c].coefficients = *c4; *vtHiCut[c].coefficients = *c5;
    }
}

void OhRightVoxAudioProcessor::updatePultec(const orvdsp::PultecSettings& st)
{
    bool changed = false;
    for (int i = 0; i < 8; ++i)
        if (std::abs(st.v[i] - pultCache[i]) > 1.0e-6f) changed = true;
    if (! changed) return;
    // frecuencias (selectores): cambian al instante; perillas (boost/atten/ancho): rampa de ~25 ms sin clics
    const bool first = pultCache[0] <= 0.0f;
    bool jump = first;
    for (int i : { 0, 3, 6 }) if (std::abs(st.v[i] - pultCache[i]) > 1.0e-6f) jump = true;
    for (int i = 0; i < 8; ++i) pultCache[i] = st.v[i];
    pultTgt = st;
    if (jump)
    {
        for (int i : { 0, 3, 6 }) pultSm.v[i] = st.v[i];
        if (first) pultSm = st;
    }
    pultMoving = true; pultCountdown = 0;
    if (first) stepPultSmooth(16);
}

void OhRightVoxAudioProcessor::stepPultSmooth(int n)
{
    const float a = 1.0f - std::exp(-(float) n / (0.025f * (float) currentSampleRate));
    bool done = true;
    for (int i = 0; i < 8; ++i)
    {
        const float d = pultTgt.v[i] - pultSm.v[i];
        if (std::abs(d) < 1.0e-3f) pultSm.v[i] = pultTgt.v[i]; else { pultSm.v[i] += a * d; done = false; }
    }
    if (done) pultMoving = false;
    orvdsp::Bq5 q[orvdsp::kPultBands];
    orvdsp::pultecRaw(currentSampleRate, pultSm, q);
    for (int b = 0; b < orvdsp::kPultBands; ++b)
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& f = pultF[b][ch];
            if (f.coefficients->coefficients.size() != 5)
                *f.coefficients = orvdsp::C((float) q[b].k[0], (float) q[b].k[1], (float) q[b].k[2], 1.0f, (float) q[b].k[3], (float) q[b].k[4]);
            else { float* r = f.coefficients->getRawCoefficients(); for (int i = 0; i < 5; ++i) r[i] = (float) q[b].k[i]; }
        }
}

void OhRightVoxAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inputChannels = getTotalNumInputChannels();
    const int outputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();
    for (int ch = inputChannels; ch < outputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    const int numCh = juce::jmin(inputChannels, 2);
    if (numCh == 0) return;

    auto P = [this](const char* id)
    {
        // caché por dirección del nombre: buscar el parámetro (y armar el nombre de la copia) solo la primera vez
        for (int i = 0; i < pCacheN; ++i) if (pCacheId[i] == id) return pCacheV[i]->load();
        std::atomic<float>* v = nullptr;
        if (paramParent != nullptr) v = paramParent->getRawParameterValue(copyPrefix + id);
        if (v == nullptr) v = parameters.getRawParameterValue(id);
        if (pCacheN < kPCache) { pCacheId[pCacheN] = id; pCacheV[pCacheN] = v; ++pCacheN; }
        return v->load();
    };
    const float sr = (float) currentSampleRate;
    const float twoPi = juce::MathConstants<float>::twoPi;

    // BYPASS total: se guarda la señal de entrada y al final se mezcla suave (sin clics)
    const bool bypassed = P("bypass") > 0.5f;
    if (dryBuf.getNumChannels() < numCh || dryBuf.getNumSamples() < numSamples)
        dryBuf.setSize(2, juce::jmax(numSamples, 2048), false, false, true);

    const float inGainT = juce::Decibels::decibelsToGain(P("inGain"));
    if (inGainSm < 0.0f) inGainSm = inGainT;
    const float inGainA = 1.0f - std::exp(-1.0f / (0.02f * (float) currentSampleRate));
    float inGainLin = inGainSm;
    // prender/apagar un módulo: fundido de 15 ms en vez de un corte seco (sin clics)
    auto fadeOn = [this](int id, bool target)
    {
        if (modFade[id] < 0.0f) modFade[id] = target ? 1.0f : 0.0f;
        modTgt[id] = target ? 1.0f : 0.0f;
        return target || modFade[id] > 1.0e-4f;
    };
    const float fadeA = 1.0f - std::exp(-1.0f / (0.015f * (float) currentSampleRate));
    const bool matchOnP = P("matchOn") > 0.5f;
    const float matchTrimLin = juce::Decibels::decibelsToGain(P("matchTrim"));
    if (matchOnP)
    {
        bool changed = std::abs(matchCache[10] - (float) currentSampleRate) > 0.5f;
        float gv[10];
        for (int k = 0; k < 10; ++k) { static const char* const mgIds[10] = { "mG0", "mG1", "mG2", "mG3", "mG4", "mG5", "mG6", "mG7", "mG8", "mG9" };
                                     gv[k] = P(mgIds[k]); if (std::abs(gv[k] - matchCache[k]) > 1.0e-3f) changed = true; }
        if (changed)
        {
            for (int k = 0; k < 10; ++k)
            {
                matchCache[k] = gv[k];
                auto cf = orvdsp::matchCoeffs(currentSampleRate, k, gv[k]);
                for (int c = 0; c < 2; ++c) *matchF[c][k].coefficients = *cf;
            }
            matchCache[10] = (float) currentSampleRate;
        }
    }

    // noise gate
    const bool gateActive = P("gateBypass") < 0.5f;
    const float gateThr = P("gateThr");
    const float atkG = std::exp(-1.0f / (P("gateAtk") * 0.001f * sr));
    const float relG = std::exp(-1.0f / (P("gateRel") * 0.001f * sr));
    const float detRel = std::exp(-1.0f / (0.04f * sr));
    const int holdSamples = (int) (0.06f * sr);

    // EQ
    const bool hpfOn = P("hpfOn") > 0.5f;
    const bool lpfOn = P("lpfOn") > 0.5f;
    float eqv[44];
    {
        static const char* const bidN[8][5] = {
            { "eqLowFreq", "eqLowGain", "eqLowQ", "eqLowType", "eqLowOn" }, { "eqMidFreq", "eqMidGain", "eqMidQ", "eqMidType", "eqMidOn" },
            { "eqHiMidFreq", "eqHiMidGain", "eqHiMidQ", "eqHiMidType", "eqHiMidOn" }, { "eqHighFreq", "eqHighGain", "eqHighQ", "eqHighType", "eqHighOn" },
            { "eqLoMidFreq", "eqLoMidGain", "eqLoMidQ", "eqLoMidType", "eqLoMidOn" }, { "eqPresFreq", "eqPresGain", "eqPresQ", "eqPresType", "eqPresOn" },
            { "eqX1Freq", "eqX1Gain", "eqX1Q", "eqX1Type", "eqX1On" }, { "eqX2Freq", "eqX2Gain", "eqX2Q", "eqX2Type", "eqX2On" } };
        eqv[0] = P("hpfFreq"); eqv[1] = P("hpfSlope"); eqv[2] = P("lpfFreq"); eqv[3] = P("lpfSlope");
        for (int b = 0; b < 8; ++b) for (int k = 0; k < 5; ++k) eqv[4 + b * 5 + k] = P(bidN[b][k]);
    }
    updateEq(eqv);

    // SOLO de un punto del EQ: se escucha solo la zona que ese punto toca (clic derecho sobre el punto)
    int soloIdx = eqSolo.load();
    if (soloIdx >= 0 && (size_t) numSamples > eqSoloBuf[0].size()) soloIdx = -1;
    if (soloIdx >= 0)
    {
        // nodos: 0 = LOW CUT, 1..8 = puntos del EQ, 9 = HIGH CUT
        static const char* fId[10] = { "hpfFreq", "eqLowFreq", "eqMidFreq", "eqHiMidFreq", "eqHighFreq", "eqLoMidFreq", "eqPresFreq", "eqX1Freq", "eqX2Freq", "lpfFreq" };
        static const char* qId[10] = { nullptr, "eqLowQ", "eqMidQ", "eqHiMidQ", "eqHighQ", "eqLoMidQ", "eqPresQ", "eqX1Q", "eqX2Q", nullptr };
        static const char* tId[10] = { nullptr, "eqLowType", "eqMidType", "eqHiMidType", "eqHighType", "eqLoMidType", "eqPresType", "eqX1Type", "eqX2Type", nullptr };
        soloIdx = juce::jlimit(0, 9, soloIdx);
        const float sf = P(fId[soloIdx]);
        const float sq = qId[soloIdx] != nullptr ? P(qId[soloIdx]) : 0.7071f;
        const int st = tId[soloIdx] != nullptr ? juce::roundToInt(P(tId[soloIdx])) : -1;
        if (std::abs(soloCache[0] - (float) soloIdx) > 0.5f || std::abs(soloCache[1] - sf) > 1.0e-4f || std::abs(soloCache[2] - sq - (float) st * 100.0f) > 1.0e-4f)
        {
            soloCache[0] = (float) soloIdx; soloCache[1] = sf; soloCache[2] = sq + (float) st * 100.0f;
            const float fq = juce::jmin(sf, (float) (0.45 * currentSampleRate));
            orvdsp::C::Ptr cs;
            if (soloIdx == 0 || st == 1)           cs = orvdsp::C::makeLowPass(currentSampleRate, fq, 0.7071f);    // lo que cortan / mueven los graves
            else if (soloIdx == 9 || st == 2)      cs = orvdsp::C::makeHighPass(currentSampleRate, fq, 0.7071f);   // lo que mueven los agudos
            else                                   cs = orvdsp::C::makeBandPass(currentSampleRate, fq, sq);        // banda alrededor del punto
            for (int c = 0; c < 2; ++c) *soloF[c].coefficients = *cs;
        }
    }
    else soloCache[0] = -2.0f;

    // de-esser: solo reduce la banda de las eses, el resto de la voz queda intacto
    const bool deessOn = fadeOn(M_DEESS, P("deessOn") > 0.5f);
    const bool hq = true;   // los saturadores siempre trabajan sobremuestreados (sin aliasing)   // modo HQ: los saturadores trabajan al doble de velocidad (menos aliasing)
    const float deessFreq = P("deessFreq");
    if (std::abs(deessFreq - deessCache) > 1.0e-3f)
    {
        deessCache = deessFreq;
        auto dc = orvdsp::deessBand(currentSampleRate, deessFreq);
        for (int c = 0; c < 2; ++c) *deessBand[c].coefficients = *dc;
        dsXo.setCutoffFrequency(juce::jlimit(1500.0f, (float) (0.4 * currentSampleRate), deessFreq * 0.7f));
    }
    // umbral relativo: cuánto tiene que sobresalir la banda de las eses sobre el cuerpo de la voz
    const float dsEA = 1.0f - std::exp(-1.0f / (0.0007f * sr)), dsER = 1.0f - std::exp(-1.0f / (0.015f * sr)), dsBA = 1.0f - std::exp(-1.0f / (0.030f * sr));
    const float deessRange = P("deessRange");
    {
        const float sv[5] = { P("deessThr"), deessRange, P("deessDet"), P("deessMode"), (float) sr };
        if (std::memcmp (sv, sibCache, sizeof (sv)) != 0)
        {
            std::memcpy (sibCache, sv, sizeof (sv));
            sib.setup (sv[0], sv[1], sv[2], sv[3], sr);
        }
    }
    const float boxyAmt = P("deessBoxy") * 0.01f, harshAmt = P("deessHarsh") * 0.01f;
    const float dynAtk = std::exp(-1.0f / (0.005f * sr)), dynRel = std::exp(-1.0f / (0.080f * sr)), dynDet = std::exp(-1.0f / (0.015f * sr));
    const float dsLowA = std::exp(-6.2831853f * (0.4f * deessFreq) / (float) sr);
    const bool listening = deessOn && deessListen.load() && (size_t) numSamples <= listenBuf[0].size();

    // compresor rápido (estilo 1176 Rev A: ataque muy rápido, soltado en dos etapas, algo de "grit")
    const bool c76On = fadeOn(M_FET, P("c76On") > 0.5f);
    const auto fetP = orvdsp::Fet76::make(P("c76In"), juce::roundToInt(P("c76Ratio")), P("c76Atk"), P("c76Rel"), P("c76Out"), (float) sr);
    const bool nyOn = P("nyOn") > 0.5f;
    const auto nyP = orvdsp::Fet76::make(P("nyIn"), juce::roundToInt(P("nyRatio")), P("nyAtk"), P("nyRel"), P("nyOut"), (float) sr);
    const float nyMix = P("nyMix") * 0.01f;
    float maxGrNy = 0.0f;

    // compresor suave (liberación que depende de cuánto comprime, como un óptico)
    const bool laOn = fadeOn(M_LA, P("laOn") > 0.5f);
    const auto optoP = orvdsp::Opto::make(P("laPeak"), P("laGain"), juce::roundToInt(P("laMode")), (float) sr);
    const float thrLA = -P("laPeak") * 0.4f;
    const float slopeLA = 1.0f - 1.0f / (juce::roundToInt(P("laMode")) == 1 ? 12.0f : 3.0f);
    const float kneeLA = 8.0f;
    const float makeupLA = P("laGain") * 0.2f;   // 0..100 -> 0..+20 dB
    const float atkLA = std::exp(-1.0f / (0.010f * sr));
    const float vtDcA = 1.0f - std::exp(-6.2831853f * 5.0f / (float) sr);
    const float laDetK = 1.0f - std::exp(-1.0f / (0.012f * sr));
    const float relFastLA = std::exp(-1.0f / (0.087f * sr));          // 50 % en ~60 ms
    const float laSlowAtk = std::exp(-1.0f / (0.3f * sr));
    const float laMemUp = 1.0f - std::exp(-1.0f / (4.0f * sr)), laMemDn = 1.0f - std::exp(-1.0f / (15.0f * sr));
    const float laHpA = 1.0f - std::exp(-6.2831853f * 2500.0f / sr);

    // DENSITY (3 bandas: 88 Hz / 2,5 kHz). Sube lo suave y baja lo fuerte de cada banda; MIX en paralelo.
    const bool densOn = fadeOn(M_DENS, P("densOn") > 0.5f && P("densAmt") > 0.01f);
    const float densDepth = P("densDepth") * 0.01f;      // 100 % = las bandas trabajan a fondo; AMOUNT las mezcla en paralelo
    const float densUp = P("densUp") * 0.01f, densDown = P("densDown") * 0.01f, densThr = P("densThr");
    const float densBandG[3] = { juce::Decibels::decibelsToGain(P("densLowG")), juce::Decibels::decibelsToGain(P("densMidG")), juce::Decibels::decibelsToGain(P("densHighG")) };
    const float densOutG = juce::Decibels::decibelsToGain(P("densOut"));
    {
        const float xl = P("densXLo"), xh = P("densXHi");
        if (std::abs(xl - densLastXLo) > 0.5f) { dLp1.setCutoffFrequency(xl); dHp1.setCutoffFrequency(xl); densLastXLo = xl; }
        if (std::abs(xh - densLastXHi) > 0.5f) { dLp2.setCutoffFrequency(xh); dHp2.setCutoffFrequency(xh); dAp2.setCutoffFrequency(xh); densLastXHi = xh; }
    }
    const float densMix = P("densAmt") * 0.01f;
    const float densT = 0.5f * (float) juce::jlimit(0, 2, juce::roundToInt(P("densSpeed")));   // FAST / MED / SLOW
    const float densAtk = std::exp(-1.0f / ((0.0005f + 0.009f * densT) * sr));
    const float densRel = std::exp(-1.0f / ((0.03f + 0.27f * densT) * sr));
    const float densSm = std::exp(-1.0f / (0.002f * sr));
    const float densAtkLo = std::exp(-1.0f / ((0.004f + 0.012f * densT) * sr)), densRelLo = std::exp(-1.0f / ((0.08f + 0.3f * densT) * sr));
    const float densRelFull = std::exp(-1.0f / (0.15f * sr));
    const bool eqColorOn = P("eqColor") > 0.5f;

    // TUBE-5 EQ (después del DENSITY, antes del OPTO)
    const bool vtOn = fadeOn(M_VT, P("vtOn") > 0.5f);
    float vtGainIn = 1.0f; bool vtTubes = true;
    const float vtInK = 1.0f - std::exp(-1.0f / (0.02f * sr));
    if (vtOn)
    {
        static const float lcF[4] = { 30.0f, 40.0f, 100.0f, 400.0f };
        static const float lbF[5] = { 20.0f, 40.0f, 60.0f, 100.0f, 140.0f };
        static const float mF[8] = { 200.0f, 300.0f, 400.0f, 500.0f, 600.0f, 700.0f, 1500.0f, 3000.0f };
        static const float hbF[8] = { 1500.0f, 3000.0f, 4000.0f, 5000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f };
        static const float hcF[4] = { 1700.0f, 4000.0f, 10000.0f, 28000.0f };
        auto idx = [&](const char* id, int n) { return juce::jlimit(0, n - 1, juce::roundToInt(P(id))); };
        const float vv[11] = { lcF[idx("vtLoCutF", 4)], P("vtLoCut"), lbF[idx("vtLoBoostF", 5)], P("vtLoBoost"),
                               mF[idx("vtMidF", 8)], P("vtMid"), hbF[idx("vtHiBoostF", 8)], P("vtHiBoost"), P("vtHfQ"),
                               hcF[idx("vtHiCutF", 4)], P("vtHiCut") };
        updateVt(vv);
        vtGainIn = juce::Decibels::decibelsToGain(P("vtIn"));
        vtTubes = P("vtTube") > 0.5f;
    }
    const float duckAmt = P("delayDuck") * 0.01f;
    const float duckDet = std::exp(-1.0f / (0.05f * sr));
    const float duckAtk = std::exp(-1.0f / (0.015f * sr));
    const float duckRel = std::exp(-1.0f / (0.25f * sr));

    // EQ tipo Pultec: va antes de los efectos (delay y reverb)
    const bool pultOn = fadeOn(M_PULT, P("pultOn") > 0.5f);
    if (pultOn)
        updatePultec(orvdsp::pultecSettings(juce::roundToInt(P("pultLowFreq")), P("pultLowBoost"), P("pultLowAtten"),
                                            juce::roundToInt(P("pultHiFreq")), P("pultHiBoost"), P("pultHiBw"),
                                            juce::roundToInt(P("pultAttFreq")), P("pultHiAtten")));

    // SFX: capas combinables, cada una con su propio volumen (MIX)
    const bool sfxActive = P("sfxOn") > 0.5f;
    const bool sfxDryOn = P("sfxDry") > 0.5f;
    auto layerMix = [&](const char* id, const char* mixId, float scale) { return P(id) > 0.5f ? P(mixId) * scale : 0.0f; };
    const float mxDouble = layerMix("sfxDouble", "sfxDoubleMix", 1.2f);
    const float mxChorus = layerMix("sfxChorus", "sfxChorusMix", 1.2f);
    const float mxWide   = layerMix("sfxWide", "sfxWideMix", 1.2f);
    const float mxSlap   = layerMix("sfxSlap", "sfxSlapMix", 1.2f);
    const float mxLofi   = layerMix("sfxLofi", "sfxLofiMix", 1.0f);
    const float mxRadio  = layerMix("sfxRadio", "sfxRadioMix", 1.4f);
    const float mxTape   = layerMix("sfxTape", "sfxTapeMix", 1.0f);
    const float mxFlange = layerMix("sfxFlange", "sfxFlangeMix", 1.0f);
    const float mxPitch  = layerMix("sfxPitch", "sfxPitchMix", 1.2f);
    const float pitchRatio = std::pow(2.0f, juce::jlimit(-12.0f, 12.0f, P("sfxPitchSemi")) / 12.0f);
    const float flInc = juce::MathConstants<float>::twoPi * (0.12f + 0.9f * P("sfxP3")) / sr;
    const float sfxW = P("sfxP2"), sfxM = P("sfxP3"), sfxT = P("sfxTone");
    const float twoPiF = juce::MathConstants<float>::twoPi;
    const float lfoRate = 0.15f + sfxM * 2.0f;
    const float sfxLfoInc[4] = { twoPiF * lfoRate / sr, twoPiF * lfoRate * 0.77f / sr, twoPiF * lfoRate * 1.13f / sr, twoPiF * lfoRate * 0.61f / sr };
    const float sfxLpA = std::exp(-twoPiF * juce::jmin(1500.0f * std::pow(13.0f, sfxT), 0.45f * sr) / sr);
    const float sfxHpA = std::exp(-twoPiF * 120.0f / sr);
    const float radHpA = std::exp(-twoPiF * 380.0f / sr);
    const float radEnvRel = std::exp(-1.0f / (0.090f * sr));
    const float radLpA = std::exp(-twoPiF * 3600.0f / sr);
    const float radLp2A = std::exp(-twoPiF * 4500.0f / sr);
    const float tapeLpA = std::exp(-twoPiF * juce::jmin(11000.0f, 0.45f * sr) / sr);
    const float sfxWetSum = mxDouble + mxChorus + mxWide + mxSlap + mxLofi + mxRadio + mxFlange + mxPitch;
    const bool anySfx = sfxWetSum > 0.0005f || mxTape > 0.0005f;
    const float sfxSq = mxDouble * mxDouble + mxChorus * mxChorus + mxWide * mxWide + mxSlap * mxSlap + mxLofi * mxLofi + mxRadio * mxRadio;
    const float sfxNorm = sfxDryOn ? 1.0f / std::sqrt(1.0f + 0.4f * sfxSq) : 1.0f;
    const int lofiStep = juce::jmax(1, juce::roundToInt(sr / 11000.0f));

    // tono del delay: LOW CUT y HIGH CUT (se aplican a cada repetición, así se van oscureciendo)
    const float dLowHz = P("delayLow"), dHighHz = P("delayHigh");
    const bool dLowOn = dLowHz > 24.0f, dHighOn = dHighHz < 19500.0f;
    const float dLowA = std::exp(-juce::MathConstants<float>::twoPi * dLowHz / sr);
    const float dHighA = std::exp(-juce::MathConstants<float>::twoPi * juce::jmin(dHighHz, 0.45f * sr) / sr);

    // delay
    const int dType = juce::jlimit(0, 3, juce::roundToInt(P("delayType")));
    const bool delayActive = P("delayOn") > 0.5f;
    const bool delaySyncP = P("delaySync") > 0.5f;
    double bpm = 120.0;
    if (delaySyncP)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    if (*b > 20.0) bpm = *b;
    // largo de cada nota en negras: 1/1, 1/2, 1/2D, 1/2T, 1/4, 1/4D, 1/4T, 1/8, 1/8D, 1/8T, 1/16, 1/16D, 1/16T, 1/32
    static const float beats[14] = { 4.0f, 2.0f, 3.0f, 4.0f / 3.0f, 1.0f, 1.5f, 2.0f / 3.0f,
                                     0.5f, 0.75f, 1.0f / 3.0f, 0.25f, 0.375f, 1.0f / 6.0f, 0.125f };
    auto dlyMs = [&](const char* timeId, const char* divId)
    {
        return delaySyncP ? (float) (beats[juce::jlimit(0, 13, juce::roundToInt(P(divId)))] * 60000.0 / bpm) : P(timeId);
    };
    const float delaySamples = juce::jlimit(1.0f, (float) (delaySize - 4), dlyMs("delayTime", "delayDiv") * 0.001f * sr);
    // L/R: el canal derecho repite con su propio tiempo
    const bool dSplit = P("delayLR") > 0.5f;   // también en ping-pong: cada lado rebota con su nota
    const float delaySamplesR = dSplit ? juce::jlimit(1.0f, (float) (delaySize - 4), dlyMs("delayTimeR", "delayDivR") * 0.001f * sr) : delaySamples;
    const float dFb = juce::jmin(0.92f, P("delayFeedback"));
    const float dDrive = P("delayDrive") * 0.01f;
    const float dMix = P("delayMix");
    // el delay se suma a la voz; se compensa para que el volumen total no suba al subir el MIX
    const float dWet = dMix * 0.7f;
    const float dNorm = 1.0f / std::sqrt(1.0f + dWet * dWet / juce::jmax(0.05f, 1.0f - dFb * dFb));
    const float lpCutoff = dType == 0 ? 3200.0f : 5000.0f;
    const float lpA = std::exp(-twoPi * lpCutoff / sr);
    const float lfoInc = twoPi * 0.7f / sr;
    const float kFast = 1.0f - std::exp(-1.0f / (0.02f * sr));   // suavizado de MIX y FEEDBACK (20 ms)
    const float kTime = 1.0f - std::exp(-1.0f / (0.08f * sr));   // suavizado del tiempo (80 ms)

    // ===== v33: cadena modular y módulos nuevos =====
    int chainLocal[16]; const int chN = chainOnly ? coLen : juce::jmin(16, chainLen.load());
    for (int i = 0; i < chN; ++i) chainLocal[i] = chainAtom[(size_t) i].load();
    float maxGrBus = 0.0f, maxGrVm = 0.0f, maxGrReso = 0.0f;
    using CC = juce::dsp::IIR::Coefficients<float>;
    const float nyqF = 0.45f * sr;
    auto dbg = [](float db) { return juce::Decibels::decibelsToGain(db); };
    // PRE-73
    const bool preOnP = P("preOn") > 0.5f, prePhaseP = P("prePhase") > 0.5f, preEqP = P("preEq") > 0.5f;
    // latencia FIJA: cada saturador sobremuestreado retrasa Os2::delay muestras; lo que no se usa se completa
    // con un retardo al final, así el DAW ve siempre el mismo número (si cambiara, Ableton reinicia el plugin)
    const int nOsBlock = (c76On ? 1 : 0) + (laOn ? 1 : 0) + (vtOn && vtTubes ? 2 : 0) + (eqColorOn ? 1 : 0) + (preOnP ? 1 : 0) + (sfxActive && mxTape > 0.0f ? 1 : 0);
    const int preHpfIdx = juce::roundToInt(P("preHpf")), preMidIdx = juce::roundToInt(P("preMidF")), preLfIdx = juce::roundToInt(P("preLfF"));
    float preDriveDb = juce::roundToInt(P("preSrc")) == 0 ? 14.0f - 2.0f * (float) juce::roundToInt(P("preMic"))
                                                          : -14.0f + 3.0f * (float) juce::roundToInt(P("preLine"));
    if (P("prePad") > 0.5f) preDriveDb -= 10.0f;
    const float preK = juce::jlimit(0.05f, 8.0f, dbg(preDriveDb) * 0.9f);
    const float preOutG = dbg(P("preOut"));
    preDriveMeter.store(preDriveDb);
    if (preOnP)
    {
        static const float hpfF[5] = { 0.0f, 50.0f, 80.0f, 160.0f, 300.0f };
        static const float midF[7] = { 0.0f, 360.0f, 700.0f, 1600.0f, 3200.0f, 4800.0f, 7200.0f };
        static const float lfF[5] = { 0.0f, 35.0f, 60.0f, 110.0f, 220.0f };
        const float pv[8] = { (float) preHpfIdx, (float) preMidIdx, (float) preLfIdx, P("preHf"), P("preMid"), P("preLf"), 0.0f, 0.0f };
        bool ch = false; for (int i = 0; i < 8; ++i) if (std::abs(pv[i] - preCache[i]) > 1.0e-5f) ch = true;
        if (ch)
        {
            for (int i = 0; i < 8; ++i) preCache[i] = pv[i];
            const double srd = currentSampleRate;
            auto h1 = CC::makeHighPass(srd, juce::jmax(20.0f, hpfF[juce::jlimit(0, 4, preHpfIdx)]), 0.7071f);
            auto h2 = CC::makeFirstOrderHighPass(srd, juce::jmax(20.0f, hpfF[juce::jlimit(0, 4, preHpfIdx)]));
            auto lf = CC::makeLowShelf(srd, juce::jmax(20.0f, lfF[juce::jlimit(0, 4, preLfIdx)]), 0.6f, dbg(pv[5]));
            auto md = orvdsp::peakMatched(srd, juce::jmin(nyqF, juce::jmax(100.0f, midF[juce::jlimit(0, 6, preMidIdx)])), 1.2f, dbg(pv[4]));
            auto hf = CC::makeHighShelf(srd, juce::jmin(nyqF, 12000.0f), 0.65f, dbg(pv[3]));
            for (int c = 0; c < 2; ++c) { *preHp[c][0].coefficients = *h1; *preHp[c][1].coefficients = *h2; *preLf[c].coefficients = *lf; *preMid[c].coefficients = *md; *preHf[c].coefficients = *hf; }
        }
    }
    // VOX-1: compresor de voz de una perilla (COMPRESS baja el umbral y sube solo la ganancia de compensación),
    // gate suave y GAIN con limitador de pico a -0.3 dBFS
    const bool busOnP = fadeOn(M_BUS, P("busOn") > 0.5f);
    const float vxThr = -P("vxComp"), vxGateThr = P("vxGate"), vxGainG = dbg(P("vxGain"));
    // curva y tiempos medidos del compresor de voz de referencia (Comp -5/-10/-20/-30): rodilla muy ancha, el ratio crece
    // con COMPRESS y la compensación es casi igual a lo que bajás, así 0 dBFS sigue saliendo a 0 dBFS
    const float vxT = juce::jmin(0.0f, vxThr);
    const float vxRatio = juce::jmax(1.01f, -0.832f + 0.6342f * -vxT), vxKnee = 39.65f, vxThrC = vxT - 0.752f;
    const float vxMakeDb = 0.9648f * -vxT;
    // tiempos ajustados con voces reales pasadas por el compresor de referencia (Comp -10/-20/-30) + las señales de prueba:
    // detector = máx(RMS de ~130 ms, pico) con soltado rápido (~21 ms) y un 6 % de memoria lenta (~1 s)
    const float vxRelD = std::exp(-1.0f / (0.0206f * sr)), vxRelD2 = std::exp(-1.0f / (1.004f * sr)), vxMix2 = 0.0588f;
    const float vxPkK = 1.054f;
    const float vxMsA = 1.0f - std::exp(-1.0f / (0.1292f * sr));
    const float vxGAtk = 1.0f - std::exp(-1.0f / (0.001f * sr)), vxGRel = 1.0f - std::exp(-1.0f / (0.12f * sr));
    const int vxGHold = (int) (0.05f * sr);
    const float vxLimRel = 1.0f - std::exp(-1.0f / (0.06f * sr)), vxCeil = dbg(6.0f);   // solo seguridad: el techo limpio lo pone el limitador de salida con anticipación
    // VARI-MU
    const bool vmOnP = P("vmOn") > 0.5f;
    const float vmInG = dbg((P("vmIn") - 5.0f) * 1.2f);
    const float vmOutG = dbg(P("vmOut")) / juce::jmax(0.1f, vmInG);
    const float vmThrDb = -P("vmThr") * 2.4f;
    const float vmKnee = 4.0f + P("vmDc") * 1.6f;
    const int vmTc = juce::jlimit(0, 5, juce::roundToInt(P("vmTc")));
    static const float tcAtk[6] = { 0.0002f, 0.0002f, 0.0004f, 0.0004f, 0.0004f, 0.0002f };
    static const float tcRelF[6] = { 0.3f, 0.8f, 2.0f, 5.0f, 0.2f, 0.3f };
    static const float tcRelS[6] = { 0.3f, 0.8f, 2.0f, 5.0f, 10.0f, 25.0f };
    const bool vmProgram = vmTc >= 4;
    const float vmAtk = std::exp(-1.0f / (juce::jmax(0.002f, tcAtk[vmTc] * 10.0f) * sr));   // el detector RMS ya suaviza
    const float vmAtkSlow = std::exp(-1.0f / (0.4f * sr));
    const float vmRelF = std::exp(-1.0f / (tcRelF[vmTc] * sr));
    const float vmRelS = std::exp(-1.0f / (tcRelS[vmTc] * sr));
    const float vmDetK = 1.0f - std::exp(-1.0f / (0.008f * sr));
    // AIR
    const bool airOnP = fadeOn(M_AIR, P("airOn") > 0.5f);
    // como el Fresh Air: se nota apenas lo subís (la mitad del efecto en el primer cuarto de la perilla)
    const float airMidDb = 9.0f * std::sqrt(P("airMid") * 0.01f), airHighDb = 10.0f * std::sqrt(P("airHigh") * 0.01f);
    const float airMidA = dbg(airMidDb) - 1.0f, airHighA = dbg(airHighDb) - 1.0f, airTrimG = dbg(P("airTrim"));
    const float airRel = std::exp(-1.0f / (0.06f * sr)), airGsA = 1.0f - std::exp(-1.0f / (0.004f * sr));
    // RESO
    const bool resoOnP = P("resoOn") > 0.5f;
    const float resoDepthK = P("resoDepth") * 0.35f, resoThrDb = 0.5f + P("resoSel") * 0.6f, resoMixK = P("resoMix") * 0.01f;
    const float resoAtk = std::exp(-1.0f / (0.002f * sr)), resoRel = std::exp(-1.0f / (0.05f * sr));
    if (resoOnP && std::abs(P("resoSharp") - resoCache[0]) > 1.0e-4f)
    {
        resoCache[0] = P("resoSharp");
        static const float rf[resoN] = { 400.0f, 560.0f, 800.0f, 1100.0f, 1500.0f, 2000.0f, 2600.0f, 3300.0f, 4200.0f, 5300.0f, 6600.0f, 8200.0f, 10000.0f, 12000.0f };
        const float q = 2.0f + resoCache[0] * 1.2f;
        for (int k = 0; k < resoN; ++k)
        {
            auto cb = CC::makeBandPass(currentSampleRate, juce::jmin(nyqF, rf[k]), q);
            for (int c = 0; c < 2; ++c) *resoBp[c][k].coefficients = *cb;
        }
    }

    uint32_t specW = spectrumWrite.load(std::memory_order_relaxed);
    float* data[2] = { buffer.getWritePointer(0), numCh > 1 ? buffer.getWritePointer(1) : nullptr };
    float maxGr1176 = 0.0f, maxGrLA = 0.0f, maxGrDeess = 0.0f;
    float inPk[2] = { 0.0f, 0.0f };

    const bool capOn = capState.load(std::memory_order_acquire) == 1;
    int capW = capPos.load();
    int liveW = livePos.load(std::memory_order_relaxed);
    if (stageBuf.getNumChannels() < 2 || stageBuf.getNumSamples() < numSamples)
        stageBuf.setSize(2, juce::jmax(numSamples, 2048), false, false, true);
    if (chainOnly) { for (int i = 0; i < chN; ++i) chainLocal[i] = coChain[i]; }
    for (int n = 0; n < numSamples; ++n)
    {
        float s[2] = { 0.0f, 0.0f };
        if (chainOnly) { for (int c = 0; c < numCh; ++c) stageBuf.getWritePointer(c)[n] = data[c][n]; continue; }
        float rawNow[2] = { 0.0f, 0.0f };
        inGainSm += inGainA * (inGainT - inGainSm); inGainLin = inGainSm;
        {
        for (int c = 0; c < numCh; ++c)
        {
            rawNow[c] = data[c][n] * inGainLin;                       // señal "de ahora" (la ve el detector del gate)
            const float delayed = laBuf[c][(size_t) laPos];           // la misma señal, 2 ms después
            laBuf[c][(size_t) laPos] = data[c][n];
            dryBuf.getWritePointer(c)[n] = delayed;                   // seca y alineada, para el BYPASS total
            s[c] = delayed * inGainLin;
            inPk[c] = juce::jmax(inPk[c], std::abs(s[c]));
        }
        if (++laPos >= laLen) laPos = 0;
        if (capOn && capW < capLen) capBuf[(size_t) capW++] = numCh > 1 ? 0.5f * (s[0] + s[1]) : s[0];
        liveBuf[liveW] = numCh > 1 ? 0.5f * (s[0] + s[1]) : s[0];
        if (++liveW >= liveN) liveW = 0;
        if (matchOnP)   // AJUSTAR A MI VOZ: después de la captura (el análisis siempre ve tu voz cruda)
            for (int c = 0; c < numCh; ++c)
            {
                float x = s[c] * matchTrimLin;
                for (int k = 0; k < 10; ++k) if (matchCache[k] != 0.0f) x = matchF[c][k].processSample(x);
                s[c] = x;
            }

        // noise gate
        if (gateActive)
        {
            float pk = std::abs(rawNow[0]);
            if (numCh > 1) pk = juce::jmax(pk, std::abs(rawNow[1]));
            gateEnv = juce::jmax(pk, gateEnv * detRel);
            const float lv = juce::Decibels::gainToDecibels(gateEnv, -120.0f);
            // histéresis: abre en el umbral y recién cierra 6 dB más abajo (no "tartamudea" en las colas)
            if (lv > gateThr) { gateOpen = true; gateHold = holdSamples; }
            else if (lv > gateThr - 6.0f && gateOpen) gateHold = holdSamples;
            else if (gateHold > 0) --gateHold;
            else gateOpen = false;
            const float target = gateOpen ? 1.0f : 0.01f;   // cerrado = -40 dB: baja el ruido sin cortar en seco
            const float coeff = target > gateGain ? atkG : relG;
            gateGain = target + coeff * (gateGain - target);
            for (int c = 0; c < numCh; ++c) s[c] *= gateGain;
        }
        else gateGain = 1.0f;
        }   // fin etapa 1 (no se usa en modo copia)
        for (int c = 0; c < numCh; ++c) stageBuf.getWritePointer(c)[n] = s[c];
    }

    for (auto& cpy : copies) if (cpy) { cpy->copySoloActive = false; cpy->copyListenActive = false; }
    // ===== etapa 2: la cadena. Los módulos repetidos (copias) los procesa otra instancia del motor =====
    {
        int ci0 = 0;
        while (ci0 < chN)
        {
            const int cp = chainLocal[ci0] / 100;
            int ci1 = ci0; while (ci1 < chN && chainLocal[ci1] / 100 == cp) ++ci1;
            if (cp > 0)
            {
                if (cp - 1 < numCopies && copies[(size_t) (cp - 1)] != nullptr)
                {
                    int sub[16]; for (int i = ci0; i < ci1; ++i) sub[i - ci0] = chainLocal[i] % 100;
                    copies[(size_t) (cp - 1)]->processChainOnly(stageBuf, numCh, numSamples, sub, ci1 - ci0);
                }
                ci0 = ci1; continue;
            }
    for (int n = 0; n < numSamples; ++n)
    {
        float s[2] = { stageBuf.getReadPointer(0)[n], numCh > 1 ? stageBuf.getReadPointer(1)[n] : 0.0f };
        for (int ci = ci0; ci < ci1; ++ci)
        {
            const int mid = chainLocal[ci];
            const bool fading = mid >= 0 && mid < 32 && modFade[mid] >= 0.0f && (modFade[mid] != modTgt[mid] || modTgt[mid] == 0.0f);
            const float pre[2] = { s[0], s[1] };
            switch (chainLocal[ci])
            {
            case M_EQ:
            {
                // EQ
                if (eqMoving && --eqCountdown <= 0) { eqCountdown = 16; stepEqSmooth(16); }
                if (soloIdx >= 0)
                    for (int c = 0; c < numCh; ++c) eqSoloBuf[c][(size_t) n] = soloF[c].processSample(s[c]);
                for (int c = 0; c < numCh; ++c)
                {
                    float x = s[c];
                    if (hpfOn) { x = hpf[c].processSample(x); for (int k = 0; k < hpfStages - 1; ++k) x = hpfX[c][k].processSample(x); }
                    for (int b = 0; b < 8; ++b) x = bandF[c][b].processSample(x);
                    if (lpfOn) { x = lpf[c].processSample(x); for (int k = 0; k < lpfStages - 1; ++k) x = lpfX[c][k].processSample(x); }
                    if (eqColorOn)   // color tipo consola: saturación muy suave (ADAA) que da cuerpo y pegada
                    {
                        if (hq) { float xd; const float y = osColor[c].process(x, [](float v) { return std::tanh(v * 1.5f) / 1.5f; }, xd); x = 0.75f * xd + 0.25f * y; }
                        else x = 0.75f * x + 0.25f * adaaColor[c].process(x * 1.5f) / 1.5f;
                    }
                    s[c] = x;
                }
                spectrumFifo[specW & 4095u] = numCh > 1 ? 0.5f * (s[0] + s[1]) : s[0];
                ++specW;
            }
            break;
            case M_DEESS:
            {
                if (deessOn)
                {
                    // de-esser estilo Sibilance (ver orvdsp::Sib)
                    float removed[2] = { 0.0f, 0.0f };
                    sib.process(s, numCh, removed);
                    deessState = sib.grDb();
                    deessEnv = std::sqrt(sib.env);
                    sibSm = juce::jlimit(0.0f, 1.0f, deessState / 6.0f);
                    if (listening)   // ESCUCHAR: únicamente lo que se le está sacando a las eses
                        for (int c = 0; c < numCh; ++c) listenBuf[c][(size_t) n] = removed[c];
                    maxGrDeess = juce::jmax(maxGrDeess, deessState);
                    // CAJA y FILO: bajan esa zona solo cuando sobresale respecto del resto de la voz
                    if (boxyAmt > 0.001f || harshAmt > 0.001f)
                    {
                        float full = 0.0f, bxPk = 0.0f, hrPk = 0.0f, bx[2] = {}, hr[2] = {};
                        for (int c = 0; c < numCh; ++c)
                        {
                            full = juce::jmax(full, std::abs(s[c]));
                            bx[c] = boxyBand[c].processSample(s[c]); bxPk = juce::jmax(bxPk, std::abs(bx[c]));
                            hr[c] = harshBand[c].processSample(s[c]); hrPk = juce::jmax(hrPk, std::abs(hr[c]));
                        }
                        dynEnv[0] = juce::jmax(full, dynEnv[0] * dynDet);
                        dynEnv[1] = juce::jmax(bxPk, dynEnv[1] * dynDet);
                        dynEnv[2] = juce::jmax(hrPk, dynEnv[2] * dynDet);
                        const float fullDb = juce::Decibels::gainToDecibels(dynEnv[0], -120.0f);
                        const float amts[2] = { boxyAmt, harshAmt };
                        for (int k = 0; k < 2; ++k)
                        {
                            float tgt = 0.0f;
                            if (amts[k] > 0.001f && fullDb > -60.0f)
                            {
                                const float rel = juce::Decibels::gainToDecibels(dynEnv[k + 1], -120.0f) - fullDb;
                                const float thr = (k == 0 ? -3.0f : -7.0f) - 9.0f * amts[k];      // cuanto más perilla, antes actúa
                                tgt = juce::jlimit(0.0f, 3.0f + 6.0f * amts[k], (rel - thr) * 0.7f);
                            }
                            dynState[k] = tgt + (tgt > dynState[k] ? dynAtk : dynRel) * (dynState[k] - tgt);
                            const float g = 1.0f - juce::Decibels::decibelsToGain(-dynState[k]);
                            for (int c = 0; c < numCh; ++c) s[c] -= (k == 0 ? bx[c] : hr[c]) * g;
                        }
                    }
                }
                else { deessState = 0.0f; deessEnv = 0.0f; dsE = dsB = 0.0f; sib.reset(); }
            }
            break;
            case M_FET:
            {
                if (c76On) { fetMain.process(s, numCh, fetP); maxGr1176 = juce::jmax(maxGr1176, fetMain.st); state1176 = fetMain.st; }
                else { fetMain.st = fetMain.stF = fetMain.stS = 0.0f; state1176 = 0.0f; }
            }
            break;
            case M_NY:
            {
                if (nyOn) { fetNy.process(s, numCh, nyP, nyMix); maxGrNy = juce::jmax(maxGrNy, fetNy.st); }
                else fetNy.st = fetNy.stF = fetNy.stS = 0.0f;
            }
            break;
            case M_PULT:
            {
                if (pultOn)
                {
                    if (pultMoving && --pultCountdown <= 0) { pultCountdown = 16; stepPultSmooth(16); }
                    for (int c = 0; c < numCh; ++c)
                    {
                        float x = s[c];
                        for (auto& pf : pultF) x = pf[c].processSample(x);
                        s[c] = x;
                    }
                }
            }
            break;
            case M_DENS:
            {
                if (densOn)
                {
                    float b[3][2] = {};
                    for (int c = 0; c < numCh; ++c)
                    {
                        const float lo = dLp1.processSample(c, s[c]);
                        const float hi = dHp1.processSample(c, s[c]);
                        b[0][c] = dAp2.processSample(c, lo);
                        b[1][c] = dLp2.processSample(c, hi);
                        b[2][c] = dHp2.processSample(c, hi);
                    }
                    float wet[2] = { 0.0f, 0.0f };
                    float dryR[2] = { b[0][0] + b[1][0] + b[2][0], b[0][1] + b[1][1] + b[2][1] };
                    {   // nivel de toda la voz: una banda que está muy por debajo no se levanta (graves, ruido, respiraciones)
                        float pf = 0.0f; for (int c = 0; c < numCh; ++c) pf = juce::jmax(pf, std::abs(s[c]));
                        dFull = pf + (pf > dFull ? densAtk : densRelFull) * (dFull - pf);
                    }
                    const float fullDb = juce::Decibels::gainToDecibels(dFull, -120.0f);
                    for (int k = 0; k < 3; ++k)
                    {
                        const float pk = juce::jmax(std::abs(b[k][0]), std::abs(b[k][1]));
                        // graves: detector más lento (no sigue cada ciclo de la onda: sin distorsión ni "bombeo")
                        const float aK = k == 0 ? densAtkLo : densAtk, rK = k == 0 ? densRelLo : densRel;
                        dEnv[k] = pk + (pk > dEnv[k] ? aK : rK) * (dEnv[k] - pk);
                        const float lv = juce::Decibels::gainToDecibels(dEnv[k], -120.0f);
                        float g = 0.0f;
                        const float lvT = lv - densThr;                                                       // THRESHOLD mueve los dos umbrales
                        if (lvT > -24.0f)       g = -(lvT + 24.0f) * 0.85f;                                  // baja lo fuerte (casi limitador, como el OTT)
                        else if (lvT < -36.0f)  g = juce::jmin(k == 0 ? 6.0f : 24.0f, (-36.0f - lvT) * 0.75f);   // sube lo suave (los graves, como mucho +6 dB)
                        if (lv < -55.0f) g *= juce::jlimit(0.0f, 1.0f, (lv + 70.0f) / 15.0f);                // no levanta el ruido de fondo
                        if (g > 0.0f) g *= juce::jlimit(0.0f, 1.0f, (lv - (fullDb - 34.0f)) / 10.0f);    // ni lo que está muy por debajo de la voz
                        g = juce::jlimit(-18.0f, 18.0f, g);
                        g *= (g < 0.0f ? densDown : densUp);
                        dGainDb[k] = g + densSm * (dGainDb[k] - g);
                        const float gl = juce::Decibels::decibelsToGain(dGainDb[k] * densDepth);
                        for (int c = 0; c < numCh; ++c) wet[c] += b[k][c] * gl * densBandG[k] * densOutG;
                    }
                    for (int c = 0; c < numCh; ++c) s[c] = dryR[c] * (1.0f - densMix) + wet[c] * 1.6f * densMix;   // +4 dB de compensación, como el OTT
                }
                else { for (auto& v : dGainDb) v = 0.0f; for (auto& v : dEnv) v = 0.0f; dFull = 0.0f; }
            }
            break;
            case M_VT:
            {
                if (vtOn)
                {
                    for (int c = 0; c < numCh; ++c)
                    {
                        // como el VT-5 (y el Ruby): válvula de entrada -> EQ pasivo LC -> válvula de salida.
                        // INPUT LEVEL cambia cuánto se calienta la válvula, no el volumen (ganancia de entrada y salida enlazadas).
                        float x = s[c];
                        if (vtTubes)
                        {
                            vtInS += vtInK * (vtGainIn - vtInS);
                            x *= vtInS;
                            float xd; x = osVt[c].process(x, [](float v) { return (std::tanh(v * 0.3f + 0.04f) - 0.03998f) / (0.3f * 0.9984f); }, xd);   // válvula de entrada: color sutil, no distorsión
                            vtDc[c][0] += vtDcA * (x - vtDc[c][0]); x -= vtDc[c][0];
                        }
                        x = vtLoCut[c].processSample(x);
                        x = vtLoBoost[c].processSample(x);
                        x = vtMid[c].processSample(x);
                        x = vtHiBoost[c].processSample(x);
                        x = vtHiCut[c].processSample(x);
                        if (vtTubes)
                        {
                            // válvula de salida: más suave, redondea lo que el EQ levantó (por eso nunca suena áspero)
                            float xd2; x = osVtOut[c].process(x, [](float v) { return (std::tanh(v * 0.2f + 0.03f) - 0.03f) / (0.2f * 0.9991f); }, xd2);
                            vtDc[c][1] += vtDcA * (x - vtDc[c][1]); x -= vtDc[c][1];
                            x /= vtInS;
                        }
                        s[c] = x;
                    }
                }
            }
            break;
            case M_LA:
            {
                if (laOn)
                {
                    opto.process(s, numCh, optoP);
                    stateLA = opto.gr;
                    maxGrLA = juce::jmax(maxGrLA, stateLA);
                }
                else { stateLA = 0.0f; opto.gr = 0.0f; }
            }
            break;

            case M_PRE:
            {
                if (! preOnP) break;
                for (int c = 0; c < numCh; ++c)
                {
                    float x = s[c];
                    if (prePhaseP) x = -x;
                    // amplificador clase A + transformador: más ganancia = más armónicos (el nivel se compensa)
                    float y;
                    const float bias = 0.10f;
                    auto curve = [preK, bias](float v) { return (std::tanh(v * preK + bias) - std::tanh(bias)) / preK; };
                    if (hq) { float xd; y = osPre[c].process(x, curve, xd); }
                    else y = (adaaPre[c].process(x * preK + bias) - std::tanh(bias)) / preK;
                    preDc[c] += vtDcA * (y - preDc[c]); y -= preDc[c];
                    if (preHpfIdx > 0) { y = preHp[c][0].processSample(y); y = preHp[c][1].processSample(y); }
                    if (preEqP)
                    {
                        if (preLfIdx > 0) y = preLf[c].processSample(y);
                        if (preMidIdx > 0) y = preMid[c].processSample(y);
                        y = preHf[c].processSample(y);
                    }
                    s[c] = y * preOutG;
                }
            }
            break;
            case M_BUS:
            {
                if (! busOnP) break;
                float pk = 0.0f;
                for (int c = 0; c < numCh; ++c) pk = juce::jmax(pk, s[c] * s[c]);
                vxMs += vxMsA * (pk - vxMs);
                // RMS corto (calibrado como pico de seno) + pico: los transitorios fuertes se atrapan sin agregar latencia
                const float lv = 10.0f * std::log10(juce::jmax(1.0e-16f, juce::jmax(2.0f * vxMs, pk * vxPkK)));
                // detector: ataque instantáneo; suelta rápido (~21 ms, en dB) + una parte lenta (~1 s) que da el "pegado"
                vxDet = lv >= vxDet ? lv : lv + (vxDet - lv) * vxRelD;
                vxWinPrev = lv >= vxWinPrev ? lv : lv + (vxWinPrev - lv) * vxRelD2;
                const float vxD = vxDet + vxMix2 * (vxWinPrev - vxDet);
                // gate: expansor suave (1:3, hasta -30 dB) con retención, así no corta colas de palabras
                float gg = 1.0f;
                if (vxGateThr > -79.5f)
                {
                    if (lv > vxGateThr) vxGateHold = vxGHold;
                    const float under = vxGateHold > 0 ? 0.0f : juce::jmax(0.0f, vxGateThr - juce::jmax(lv, vxDet - 6.0f));
                    if (vxGateHold > 0) --vxGateHold;
                    const float tg = -juce::jmin(30.0f, under * 2.0f);
                    vxGateDb += (tg > vxGateDb ? vxGAtk : vxGRel) * (tg - vxGateDb);
                    gg = juce::Decibels::decibelsToGain(vxGateDb);
                }
                else vxGateDb = 0.0f;
                float gr = 0.0f, gDb = 0.0f;
                if (vxT < -0.05f)
                {
                    const float over = vxD - vxThrC, sl = 1.0f - 1.0f / vxRatio;
                    const float red = over > vxKnee * 0.5f ? over * sl : (over > -vxKnee * 0.5f ? sl * (over + vxKnee * 0.5f) * (over + vxKnee * 0.5f) / (2.0f * vxKnee) : 0.0f);
                    const float tgt = vxMakeDb - red;
                    vxGr = tgt;   // la suavidad la da el detector
                    gDb = vxGr; gr = juce::jmax(0.0f, vxMakeDb - vxGr);
                }
                else vxGr = 0.0f;
                vxGainS += vtInK * (vxGainG - vxGainS);
                const float g = juce::Decibels::decibelsToGain(gDb) * gg * vxGainS;
                // limitador: nunca pasa de -0.1 dBFS
                float opk = 0.0f;
                for (int c = 0; c < numCh; ++c) { s[c] *= g; opk = juce::jmax(opk, std::abs(s[c])); }
                const float lt = opk * vxLim > vxCeil ? vxCeil / juce::jmax(1.0e-9f, opk) : 1.0f;
                vxLim = lt < vxLim ? lt : vxLim + vxLimRel * (1.0f - vxLim);
                for (int c = 0; c < numCh; ++c) s[c] *= vxLim;
                maxGrBus = juce::jmax(maxGrBus, gr);
            }
            break;
            case M_VM:
            {
                if (! vmOnP) break;
                for (int c = 0; c < numCh; ++c) s[c] *= vmInG;
                float e2 = s[0] * s[0]; if (numCh > 1) e2 = juce::jmax(e2, s[1] * s[1]);
                vmEnv += vmDetK * (e2 - vmEnv);
                const float lv = juce::Decibels::gainToDecibels(std::sqrt(vmEnv) * 1.4142f, -120.0f);
                const float over = lv - vmThrDb;
                float tgt = 0.0f;   // relación variable: más compresión cuanto más se pasa (válvula de mu variable)
                if (over > -vmKnee * 0.5f)
                {
                    const float o = over + vmKnee * 0.5f;
                    tgt = o * o / (o + vmKnee) * 0.5f;
                }
                vmGr = tgt + (tgt > vmGr ? vmAtk : vmRelF) * (vmGr - tgt);
                vmGrSlow = tgt + (tgt > vmGrSlow ? vmAtkSlow : vmRelS) * (vmGrSlow - tgt);
                const float gr = juce::jmin(30.0f, vmProgram ? juce::jmax(vmGrSlow, vmGr * 0.6f) : vmGr);
                const float g = juce::Decibels::decibelsToGain(-gr);
                for (int c = 0; c < numCh; ++c)
                {
                    const float x = s[c] * g;
                    s[c] = (x + 0.12f * (adaaVm[c].process(x * 1.6f) / 1.6f - x)) * vmOutG;
                }
                maxGrVm = juce::jmax(maxGrVm, gr);
            }
            break;
            case M_AIR:
            {
                if (! airOnP) break;
                float pm = 0.0f, ph = 0.0f;
                float m[2] = {}, h[2] = {};
                for (int c = 0; c < numCh; ++c)
                {
                    m[c] = airMidF[c].processSample(s[c]); h[c] = (airHiF[c].processSample(s[c]) - s[c]) * (1.0f / 2.98f);
                    pm = juce::jmax(pm, std::abs(m[c])); ph = juce::jmax(ph, std::abs(h[c]));
                }
                float pf = std::abs(s[0]); if (numCh > 1) pf = juce::jmax(pf, std::abs(s[1]));
                airEnvM = juce::jmax(pm, airEnvM * airRel); airEnvH = juce::jmax(ph, airEnvH * airRel); airEnvF = juce::jmax(pf, airEnvF * airRel);
                // dinámico: si la banda ya está muy fuerte respecto de la voz (una ese, un platillo) agrega menos
                const float rm = airEnvM / (airEnvF + 1.0e-5f), rh = airEnvH / (airEnvF + 1.0e-5f);
                const float gMt = airMidA / (1.0f + 4.0f * juce::jmax(0.0f, rm - 0.35f));
                const float gHt = airHighA / (1.0f + 6.0f * juce::jmax(0.0f, rh - 0.15f));
                // ganancias suavizadas (~4 ms): sin esto el detector "tiembla" con la onda y ensucia los agudos
                airGmS += airGsA * (gMt - airGmS); airGhS += airGsA * (gHt - airGhS);
                const float gM = airGmS, gH = airGhS;
                for (int c = 0; c < numCh; ++c)
                {
                    // excitador: armónicos de la presencia, filtrados arriba de 8 kHz (agrega brillo donde no había)
                    // sin aliasing: la entrada del excitador se limita a < 7 kHz y la curva es cúbica (solo hasta 3er armónico)
                    const float e = juce::jlimit(-1.0f, 1.0f, airExcLp[c][1].processSample(airExcLp[c][0].processSample(m[c])) * 1.6f);
                    const float exc = airExcF[c].processSample(m[c] - e * e * e * (0.625f / 3.0f));   // parte lineal + armónicos
                    s[c] = (s[c] + gM * m[c] + gH * h[c] + (gH + 0.3f * gM) * 0.6f * exc) * airTrimG;
                }
            }
            break;
            case M_RESO:
            {
                if (! resoOnP) break;
                float b[2][resoN] = {};
                float sum = 0.0f, mx = 0.0f;
                for (int k = 0; k < resoN; ++k)
                {
                    float pk = 0.0f;
                    for (int c = 0; c < numCh; ++c) { b[c][k] = resoBp[c][k].processSample(s[c]); pk = juce::jmax(pk, std::abs(b[c][k])); }
                    resoEnv[k] = pk + (pk > resoEnv[k] ? resoAtk : resoRel) * (resoEnv[k] - pk);
                    sum += resoEnv[k];
                }
                juce::ignoreUnused(sum);
                float y[2] = { s[0], numCh > 1 ? s[1] : 0.0f };
                static const float resoW[resoN] = { 0.4f, 0.5f, 0.6f, 0.7f, 0.85f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.9f, 0.8f, 0.7f };   // más foco en 2-8 kHz, como soothe
                for (int k = 0; k < resoN; ++k)
                {
                    float nb = 0.0f; int nn = 0;
                    for (int j = k - 2; j <= k + 2; ++j) if (j != k && j >= 0 && j < resoN) { nb += resoEnv[j]; ++nn; }
                    const float ref = nb / (float) juce::jmax(1, nn) + 1.0e-6f;
                    const float exDb = juce::Decibels::gainToDecibels(resoEnv[k] / ref, -60.0f) - resoThrDb;
                    const float tgt = juce::jlimit(0.0f, 18.0f, exDb * resoDepthK * resoW[k]);
                    resoGr[k] = tgt + (tgt > resoGr[k] ? resoAtk : resoRel) * (resoGr[k] - tgt);
                    const float g = juce::Decibels::decibelsToGain(-resoGr[k]);
                    for (int c = 0; c < numCh; ++c) y[c] -= b[c][k] * (1.0f - g);
                    mx = juce::jmax(mx, resoGr[k]);
                }
                for (int c = 0; c < numCh; ++c) s[c] = s[c] * (1.0f - resoMixK) + y[c] * resoMixK;
                maxGrReso = juce::jmax(maxGrReso, mx);
            }
            break;
            default: break;
            }
            if (fading)   // fundido al prender/apagar el módulo
            {
                modFade[mid] += fadeA * (modTgt[mid] - modFade[mid]);
                if (std::abs(modFade[mid] - modTgt[mid]) < 1.0e-4f) modFade[mid] = modTgt[mid];
                for (int c = 0; c < numCh; ++c) s[c] = pre[c] + (s[c] - pre[c]) * modFade[mid];
            }
        }
        for (int c = 0; c < numCh; ++c) stageBuf.getWritePointer(c)[n] = s[c];
    }
            ci0 = ci1;
        }
    }

    // STACK: preparación por bloque
    const bool stackActive = P("stackOn") > 0.5f && ! chainOnly;
    const float stackMixT = P("stackMix") * 0.01f * 1.4f;
    const float kFastStack = 1.0f - std::exp(-1.0f / (0.02f * sr));
    const int stackN = 2 + 2 * juce::jlimit(0, 2, juce::roundToInt(P("stackVoices")));
    const float stackWin = 0.035f * sr;                                   // ventana de 35 ms
    float stackRate[6], stackBase[6], stackPan[6];
    {
        const float det = P("stackDetune"), tms = P("stackTime"), wid = P("stackWidth") * 0.01f;
        for (int v = 0; v < 6; ++v)
        {
            const int pair = v / 2; const float side = (v % 2 == 0) ? 1.0f : -1.0f;
            const float spread = (float) (pair + 1) / (float) (stackN / 2);       // las voces de afuera, más desafinadas y abiertas
            const float cents = side * det * (0.55f + 0.45f * spread) * (pair % 2 == 0 ? 1.0f : -1.0f);
            const float ratio = std::pow(2.0f, cents / 1200.0f);
            stackRate[v] = (1.0f - ratio) / stackWin;                             // cuánto se mueve la ventana por muestra
            stackBase[v] = 2.0f + (0.35f + 0.65f * (float) ((v * 7) % 6) / 5.0f) * tms * 0.001f * sr;
            stackPan[v] = side * wid * (0.6f + 0.4f * spread);
        }
    }
    const float stackHpA = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * P("stackLow") / sr);
    const float stackNorm = 1.0f / std::sqrt((float) stackN);

    // ===== etapa 3: efectos, reverb, delay y salida =====
    for (int n = 0; n < numSamples; ++n)
    {
        float s[2] = { stageBuf.getReadPointer(0)[n], numCh > 1 ? stageBuf.getReadPointer(1)[n] : 0.0f };
        if (chainOnly) { for (int c = 0; c < numCh; ++c) data[c][n] = s[c]; continue; }

        // SFX: efectos EN CADENA: DOUBLE > CHORUS > FLANGER > WIDE > SLAP > PITCH > LO-FI > RADIO > TAPE
        // (lo que sale de un efecto entra al siguiente: si prendés DOUBLE y RADIO, el doble suena a radio)
        if (sfxActive && (anySfx || ! sfxDryOn))
        {
            float x[2] = { s[0], numCh > 1 ? s[1] : s[0] };
            bool dropDry = ! sfxDryOn;   // ORIGINAL apagado: la voz sin tocar no pasa; sigue solo lo que generan los efectos
            auto stageIn = [&](int st)
            {
                sfxBuf[st * 3][(size_t) sfxWrite] = x[0];
                sfxBuf[st * 3 + 1][(size_t) sfxWrite] = x[1];
                sfxBuf[st * 3 + 2][(size_t) sfxWrite] = 0.5f * (x[0] + x[1]);
            };
            auto tap = [&](int st, int ch, float delaySmp)
            {
                float rp = (float) sfxWrite - juce::jlimit(1.0f, (float) (sfxSize - 3), delaySmp);
                if (rp < 0.0f) rp += (float) sfxSize;
                int i0 = (int) rp; if (i0 >= sfxSize) i0 -= sfxSize; if (i0 < 0) i0 = 0;
                const float fr = juce::jlimit(0.0f, 1.0f, rp - (float) i0);
                auto& b = sfxBuf[st * 3 + ch];
                // interpolación cúbica (Hermite): los efectos modulados no opacan ni ensucian los agudos
                const float ym1 = b[(size_t) ((i0 + sfxSize - 1) % sfxSize)], y0 = b[(size_t) i0], y1 = b[(size_t) ((i0 + 1) % sfxSize)], y2 = b[(size_t) ((i0 + 2) % sfxSize)];
                const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
                return ((c3 * fr + c2) * fr + c1) * fr + y0;
            };
            float wet[2] = { 0.0f, 0.0f };
            auto addPan = [&](float v, float pan, float gain)
            {
                if (numCh > 1)
                {
                    const float th = (juce::jlimit(-1.0f, 1.0f, pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                    wet[0] += v * gain * std::cos(th);
                    wet[1] += v * gain * std::sin(th);
                }
                else wet[0] += v * gain * 0.7071f;
            };
            // cierra una etapa que AGREGA voces: las copias pierden graves y se oscurecen con TONE, y se suman a lo que venía
            auto finishAdd = [&](int st, float sq)
            {
                for (int c = 0; c < 2; ++c)
                {
                    sfxHp[st][c] = (1.0f - sfxHpA) * wet[c] + sfxHpA * sfxHp[st][c];
                    const float w = wet[c] - sfxHp[st][c];
                    sfxLp[st][c] = (1.0f - sfxLpA) * w + sfxLpA * sfxLp[st][c];
                    sfxLp2[st][c] = (1.0f - sfxLpA) * sfxLp[st][c] + sfxLpA * sfxLp2[st][c];
                    wet[c] = sfxLp2[st][c];
                }
                const float nrm = dropDry ? 1.0f : 1.0f / std::sqrt(1.0f + 0.4f * sq);
                for (int c = 0; c < 2; ++c) x[c] = ((dropDry ? 0.0f : x[c]) + wet[c]) * nrm;
                dropDry = false;
                wet[0] = wet[1] = 0.0f;
            };
            auto blend = [&](int c, float proc, float m) { return (dropDry ? 0.0f : x[c] * (1.0f - m)) + proc * m; };

            if (mxDouble > 0.0f)      // doubler: dos copias apenas desfasadas que "respiran", abiertas a los costados
            {
                stageIn(0);
                const float depth = (0.0010f + 0.0030f * sfxM) * sr;
                for (int i = 0; i < 3; ++i)
                {
                    sfxSeed = sfxSeed * 1664525u + 1013904223u;
                    const float nz = (float) (sfxSeed >> 8) / 8388608.0f - 1.0f;
                    sfxWn[i] += 0.00004f * (nz * 3.0f - sfxWn[i]);
                }
                const float dA = tap(0, 2, 0.019f * sr + depth * (0.6f * std::sin(sfxPh[0]) + 2.0f * sfxWn[0]));
                const float dB = tap(0, 2, 0.027f * sr + depth * (0.6f * std::sin(sfxPh[1]) + 2.0f * sfxWn[1]));
                sfxDblLp[0] += 0.62f * (dA - sfxDblLp[0]);
                sfxDblLp[1] += 0.48f * (dB - sfxDblLp[1]);
                addPan(sfxDblLp[0], -sfxW, mxDouble);
                addPan(sfxDblLp[1], sfxW, mxDouble * 0.92f);
                finishAdd(0, mxDouble * mxDouble * 1.85f);
            }
            if (mxChorus > 0.0f)      // chorus: tres voces moduladas
            {
                stageIn(1);
                if (mxDouble <= 0.0f)
                    for (int i = 0; i < 3; ++i)
                    {
                        sfxSeed = sfxSeed * 1664525u + 1013904223u;
                        sfxWn[i] += 0.00004f * (((float) (sfxSeed >> 8) / 8388608.0f - 1.0f) * 3.0f - sfxWn[i]);
                    }
                const float depth = (0.0010f + 0.0040f * sfxM) * sr;
                for (int i = 0; i < 3; ++i)
                    addPan(tap(1, 2, 0.013f * sr + depth * (std::sin(sfxPh[i] + (float) i * 2.094f) + 1.2f * sfxWn[i])), ((float) i - 1.0f) * sfxW, mxChorus * 0.85f);
                finishAdd(1, mxChorus * mxChorus * 2.2f);
            }
            if (mxFlange > 0.0f)      // flanger: retardo cortito que barre y se realimenta (el "jet" clásico)
            {
                stageIn(4);
                const float m = juce::jmin(1.0f, mxFlange);
                const float dl = (0.0008f + 0.0042f * (0.5f + 0.5f * std::sin(flPh))) * sr;
                float fv[2];
                for (int c = 0; c < 2; ++c)
                {
                    fv[c] = tap(4, c, dl);
                    flFb[c] = juce::jlimit(-1.5f, 1.5f, fv[c]);
                    sfxBuf[12 + c][(size_t) sfxWrite] = x[c] + 0.5f * flFb[c];   // realimentación: el "jet"
                }
                const float y0 = blend(0, 0.5f * (x[0] + fv[0]), m), y1 = blend(1, 0.5f * (x[1] + fv[1]), m);
                x[0] = y0; x[1] = y1; dropDry = false;
                flPh += flInc; if (flPh > twoPiF) flPh -= twoPiF;
            }
            if (mxWide > 0.0f)        // widener: copias cruzadas retrasadas unos ms
            {
                stageIn(2);
                addPan(tap(2, 1, 0.011f * sr), -sfxW, mxWide * 0.85f);
                addPan(tap(2, 0, 0.017f * sr), sfxW, mxWide * 0.85f);
                finishAdd(2, mxWide * mxWide * 1.45f);
            }
            if (mxSlap > 0.0f)
            {
                stageIn(3);
                addPan(tap(3, 2, 0.085f * sr), 0.3f * sfxW, mxSlap * 0.8f);
                finishAdd(3, mxSlap * mxSlap * 0.64f);
            }
            if (mxPitch > 0.0f)       // pitch: la voz una octava (o los semitonos que elijas) más grave o más aguda, al centro
            {
                stageIn(5);
                const float pv = pitchSh.process(0.5f * (x[0] + x[1]), pitchRatio);
                addPan(pv, 0.0f, mxPitch * 1.1f);
                finishAdd(5, mxPitch * mxPitch * 1.2f);
            }
            if (mxLofi > 0.0f)        // lo-fi: baja la resolución (se mezcla con lo que venga de antes)
            {
                if (++lofiCount >= lofiStep) { lofiCount = 0; lofiHold[0] = std::round(x[0] * 96.0f) / 96.0f; lofiHold[1] = std::round(x[1] * 96.0f) / 96.0f; }
                const float m = juce::jmin(1.0f, mxLofi);
                const float y0 = blend(0, lofiHold[0], m), y1 = blend(1, lofiHold[1], m);
                x[0] = y0; x[1] = y1; dropDry = false;
            }
            if (mxRadio > 0.0f)       // radio saturada (estilo Travis): banda angosta, muy comprimida y rota por dos etapas de distorsión
            {
                const float m = juce::jmin(1.0f, mxRadio * 0.8f);
                float rv[2] = { 0.0f, 0.0f };
                for (int c = 0; c < (numCh > 1 ? 2 : 1); ++c)
                {
                    float r = x[c];
                    radioHp[c][0] = (1.0f - radHpA) * r + radHpA * radioHp[c][0];
                    r -= radioHp[c][0];
                    radioHp[c][1] = (1.0f - radHpA) * r + radHpA * radioHp[c][1];
                    r -= radioHp[c][1];
                    // compresión brutal: la voz llega siempre fuerte y pegada a la distorsión
                    radioEnv[c] = juce::jmax(std::abs(r), radioEnv[c] * radEnvRel);
                    r *= juce::jmin(24.0f, 0.22f / (radioEnv[c] + 0.004f));
                    // etapa 1: saturación asimétrica (arma armónicos pares, suena "sucio")
                    float d1 = adaaRadio[c].process(r * 5.0f + 0.35f);
                    radioDc[c] += 0.0005f * (d1 - radioDc[c]);
                    d1 -= radioDc[c];
                    radioLp[c][0] = (1.0f - radLpA) * d1 + radLpA * radioLp[c][0];
                    radioLp[c][1] = (1.0f - radLpA) * radioLp[c][0] + radLpA * radioLp[c][1];
                    // etapa 2: segundo golpe de distorsión, casi recorte
                    const float d2 = adaaRadio2[c].process(radioLp[c][1] * 4.0f) * 0.5f;
                    radioLp[c][2] = (1.0f - radLp2A) * d2 + radLp2A * radioLp[c][2];
                    rv[c] = radioLp[c][2] * 1.6f;
                }
                if (numCh < 2) rv[1] = rv[0];
                const float y0 = blend(0, rv[0], m), y1 = blend(1, rv[1], m);
                x[0] = y0; x[1] = y1; dropDry = false;
            }
            if (dropDry) { x[0] = x[1] = 0.0f; }   // ORIGINAL apagado y ningún efecto activo

            for (int c = 0; c < numCh; ++c)
            {
                float y = x[c];
                if (mxTape > 0.0f)   // cinta: saturación en paralelo, cuanto más MIX más calentita
                {
                    const float k = 1.0f + 5.0f * mxTape;
                    float sat;
                    if (hq) { float yd; sat = osTape[c].process(y, [k](float v) { return std::tanh(v * k) / k; }, yd); y = yd; }
                    else sat = adaaTape[c].process(y * k) / k;
                    tapeLp[c] = (1.0f - tapeLpA) * sat + tapeLpA * tapeLp[c];
                    y = y * (1.0f - mxTape) + tapeLp[c] * mxTape;
                }
                s[c] = y;
            }
            for (int i = 0; i < 4; ++i)
            {
                sfxPh[i] += sfxLfoInc[i];
                if (sfxPh[i] > twoPiF) sfxPh[i] -= twoPiF;
            }
            if (++sfxWrite >= sfxSize) sfxWrite = 0;
        }
        else if (sfxActive || sfxSize > 0)
        {
            // sin efecto: la memoria se mantiene limpia para que al subir un MIX no aparezcan restos
            for (auto& b : sfxBuf) b[(size_t) sfxWrite] = 0.0f;
            if (++sfxWrite >= sfxSize) sfxWrite = 0;
        }

        // STACK: copias de la voz desafinadas unos centésimos (cambio de tono por línea de retardo que se desplaza,
        // dos lecturas con fundido para que no haya saltos), abiertas a los costados y sumadas en paralelo
        if (stackActive || stackMixSm > 1.0e-4f)
        {
            stackMixSm += kFastStack * ((stackActive ? stackMixT : 0.0f) - stackMixSm);
            stackBuf[(size_t) stackWrite] = 0.5f * (s[0] + (numCh > 1 ? s[1] : s[0]));
            float w[2] = { 0.0f, 0.0f };
            for (int v = 0; v < stackN; ++v)
            {
                // fase de la ventana: avanza según cuánto se desafina esta voz
                stackPh[v] += stackRate[v];
                if (stackPh[v] >= 1.0f) stackPh[v] -= 1.0f;
                if (stackPh[v] < 0.0f) stackPh[v] += 1.0f;
                float y = 0.0f;
                for (int k = 0; k < 2; ++k)
                {
                    float ph = stackPh[v] + 0.5f * (float) k; if (ph >= 1.0f) ph -= 1.0f;
                    const float d = stackBase[v] + ph * stackWin;
                    float rp = (float) stackWrite - d; if (rp < 0.0f) rp += (float) stackSize;
                    int i0 = (int) rp; if (i0 >= stackSize) i0 -= stackSize; if (i0 < 0) i0 = 0;
                    const float fr = rp - (float) (int) rp;
                    const float ym1 = stackBuf[(size_t) ((i0 + stackSize - 1) % stackSize)], y0 = stackBuf[(size_t) i0], y1 = stackBuf[(size_t) ((i0 + 1) % stackSize)], y2 = stackBuf[(size_t) ((i0 + 2) % stackSize)];
                    const float hc1 = 0.5f * (y1 - ym1), hc2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, hc3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
                    const float smp = ((hc3 * fr + hc2) * fr + hc1) * fr + y0;
                    const float g = std::sin(ph * juce::MathConstants<float>::pi);
                    y += smp * g * g;
                }
                const float th = (juce::jlimit(-1.0f, 1.0f, stackPan[v]) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                w[0] += y * std::cos(th); w[1] += y * std::sin(th);
            }
            if (++stackWrite >= stackSize) stackWrite = 0;
            for (int c = 0; c < 2; ++c)
            {   // low cut de las copias (para que no se embarre el grave)
                stackHp[c] += stackHpA * (w[c] - stackHp[c]);
                w[c] = (w[c] - stackHp[c]) * stackNorm * stackMixSm;
            }
            if (numCh > 1) { s[0] += w[0]; s[1] += w[1]; } else s[0] += 0.7071f * (w[0] + w[1]);
        }

        // delay (en paralelo: la señal seca no cambia)
        if (! delayActive)
        {
            for (int c = 0; c < numCh; ++c) { delayBuf[c][(size_t) delayWrite] = 0.0f; fbLp[c] = 0.0f; }
            dWetSm = 0.0f; dNormSm = 1.0f; dFbSm = 0.0f; dTimeSm = -1.0f; dTimeSmR = -1.0f; duckEnv = 0.0f; duckGain = 1.0f;
            adaaDly[0].reset(); adaaDly[1].reset();
            for (auto& e : dEq) for (auto& v : e) v = 0.0f;
            if (++delayWrite >= delaySize) delayWrite = 0;
        }
        else
        {
            const float wow = dType == 0 ? std::sin(lfoPhase) * 0.0007f * sr : 0.0f;   // tape: oscilación leve
            lfoPhase += lfoInc;
            if (lfoPhase > twoPi) lfoPhase -= twoPi;
            if (dTimeSm < 0.0f) { dTimeSm = delaySamples; dWetSm = dWet; dNormSm = dNorm; dFbSm = dFb; }
            if (dTimeSmR < 0.0f) dTimeSmR = delaySamplesR;
            dTimeSm += kTime * (delaySamples - dTimeSm);
            dTimeSmR += kTime * (delaySamplesR - dTimeSmR);
            dWetSm += kFast * (dWet - dWetSm);
            dNormSm += kFast * (dNorm - dNormSm);
            dFbSm += kFast * (dFb - dFbSm);
            int i0s[2], i1s[2]; float frs[2];
            for (int c = 0; c < 2; ++c)
            {
                const float osComp = (dType == 0 && hq) ? (float) orvdsp::Os2::delay : 0.0f;   // la saturación de la cinta retrasa un poco: se descuenta (repeticiones a tempo)
                const float ds = juce::jlimit(1.0f, (float) (delaySize - 3), (c == 0 ? dTimeSm : dTimeSmR) + wow - osComp);
                float rp = (float) delayWrite - ds;
                if (rp < 0.0f) rp += (float) delaySize;
                int i0 = (int) rp;
                if (i0 >= delaySize) i0 -= delaySize;   // el redondeo de float podía dar justo el tamaño: lectura fuera de rango
                if (i0 < 0) i0 = 0;
                i0s[c] = i0; i1s[c] = (i0 + 1) % delaySize;
                frs[c] = juce::jlimit(0.0f, 1.0f, rp - (float) i0);
            }

            float d[2] = { 0.0f, 0.0f }, fb[2] = { 0.0f, 0.0f };
            for (int c = 0; c < numCh; ++c)
            {
                {   // lectura cúbica: las repeticiones con "wow" de cinta no pierden agudos ni ensucian
                    const auto& db = delayBuf[c]; const int i0 = i0s[c]; const float fr = frs[c];
                    const float ym1 = db[(size_t) ((i0 + delaySize - 1) % delaySize)], y0 = db[(size_t) i0], y1 = db[(size_t) i1s[c]], y2 = db[(size_t) ((i1s[c] + 1) % delaySize)];
                    const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
                    d[c] = ((c3 * fr + c2) * fr + c1) * fr + y0;
                }
                if (dLowOn)    // high-pass = señal menos su pasa-bajos (dos etapas)
                {
                    dEq[c][0] = (1.0f - dLowA) * d[c] + dLowA * dEq[c][0];
                    float h1 = d[c] - dEq[c][0];
                    dEq[c][1] = (1.0f - dLowA) * h1 + dLowA * dEq[c][1];
                    d[c] = h1 - dEq[c][1];
                }
                if (dHighOn)
                {
                    dEq[c][2] = (1.0f - dHighA) * d[c] + dHighA * dEq[c][2];
                    dEq[c][3] = (1.0f - dHighA) * dEq[c][2] + dHighA * dEq[c][3];
                    d[c] = dEq[c][3];
                }
                float f = d[c];
                if (dType != 2)   // tape y analog oscurecen cada repetición
                {
                    fbLp[c] = (1.0f - lpA) * f + lpA * fbLp[c];
                    f = fbLp[c];
                }
                if (dType == 1) f = std::tanh(f * 1.4f) / 1.4f;
                else if (dType == 0)
                {
                    if (hq) { float fd; f = osDly[c].process(f, [](float v) { return std::tanh(v * 1.6f) / 1.6f; }, fd); }
                    else f = adaaDly[c].process(f * 1.6f) / 1.6f;
                }   // cinta: cada repetición se satura un poco más
                if (dDrive > 0.001f)   // drive: cada repetición se ensucia (como el drive del Valhalla)
                {
                    const float k = 1.0f + 6.0f * dDrive;
                    f = std::tanh(f * k) / k;   // ganancia 1 en señal chica: no se dispara
                }
                fb[c] = f * dFbSm;
            }
            // lo que entra al delay se limita suavemente y se protege de valores inválidos:
            // evita que repeticiones acumuladas (feedback alto) distorsionen o exploten
            auto guard = [](float v) { return std::isfinite(v) ? std::tanh(v * 0.5f) * 2.0f : 0.0f; };
            if (dType == 3 && numCh > 1)   // ping-pong: rebota de izquierda a derecha
            {
                delayBuf[0][(size_t) delayWrite] = guard(0.5f * (s[0] + s[1]) + fb[1]);
                delayBuf[1][(size_t) delayWrite] = guard(fb[0]);
            }
            else
                for (int c = 0; c < numCh; ++c)
                    delayBuf[c][(size_t) delayWrite] = guard(s[c] + fb[c]);

            // ducking: el delay baja mientras cantás y sube en los silencios
            float duckTarget = 1.0f;
            if (duckAmt > 0.001f)
            {
                const float pkIn = juce::jmax(std::abs(s[0]), numCh > 1 ? std::abs(s[1]) : 0.0f);
                duckEnv = juce::jmax(pkIn, duckEnv * duckDet);
                const float lvD = juce::Decibels::gainToDecibels(duckEnv, -120.0f);
                duckTarget = 1.0f - duckAmt * 0.9f * juce::jlimit(0.0f, 1.0f, (lvD + 45.0f) / 25.0f);
            }
            duckGain = duckTarget + (duckTarget < duckGain ? duckAtk : duckRel) * (duckGain - duckTarget);
            for (int c = 0; c < numCh; ++c) s[c] = (s[c] + d[c] * dWetSm * duckGain) * dNormSm;
            if (++delayWrite >= delaySize) delayWrite = 0;
        }

        for (int c = 0; c < numCh; ++c) data[c][n] = s[c];
    }

    if (chainOnly)   // copia: solo la cadena; medidores propios para su página
    {
        gr1176.store(juce::jmax(gr1176.load(), maxGr1176));
        for (int k = 0; k < 3; ++k) densAct[k].store(densOn ? dGainDb[k] : 0.0f);
        grLA2A.store(juce::jmax(grLA2A.load(), maxGrLA));
        grBus.store(juce::jmax(grBus.load(), maxGrBus)); grVm.store(juce::jmax(grVm.load(), maxGrVm)); grReso.store(juce::jmax(grReso.load(), maxGrReso)); grNy.store(juce::jmax(grNy.load(), maxGrNy));
        grDeess.store(juce::jmax(grDeess.load(), maxGrDeess));
        spectrumWrite.store(specW, std::memory_order_release);   // analizador del EQ de la copia
        copySoloActive = soloIdx >= 0;
        copyListenActive = listening;
        chainOnly = false;
        return;
    }

    // reverb: cada tipo tiene su propio carácter (tamaño de cola, pre-delay, brillo y filtros).
    // Se procesa una copia 100 % húmeda y se mezcla a potencia constante: el volumen no sube con el MIX.
    const bool reverbActive = P("reverbOn") > 0.5f;
    const float reverbMix = P("reverbMix");
    if (! reverbActive)
    {
        if (reverbWasOn)
        {
            fdn.reset();
            for (auto& v : preBuf) std::fill(v.begin(), v.end(), 0.0f);
            for (int c = 0; c < 2; ++c) { wetHp[c].reset(); wetLp[c].reset(); revLo[c].reset(); revHi[c].reset(); }
        }
        revRamp = 0.0f; revDuckEnv = 0.0f; revDuckGain = 1.0f;
        reverbWasOn = false;
    }
    else
    {
        reverbWasOn = true;
        if (reverbMix > 0.001f)
        {
            const int type = juce::jlimit(0, 6, juce::roundToInt(P("reverbType")));
            const auto& t = revType(type);
            const float size = P("reverbSize"), decay = P("reverbDecay");

            if (type != revTypeCache)
            {
                revTypeCache = type;
                auto hp = orvdsp::C::makeHighPass(currentSampleRate, t.hp, 0.7071f);
                auto lp = orvdsp::C::makeLowPass(currentSampleRate, juce::jmin(t.lp, (float) (0.45 * currentSampleRate)), 0.7071f);
                for (int c = 0; c < 2; ++c) { *wetHp[c].coefficients = *hp; *wetLp[c].coefficients = *lp; }
            }

            {
                const float rLo = P("reverbLow"), rHi = P("reverbHigh");
                revLoOn = rLo > 24.0f;  revHiOn = rHi < 19500.0f;
                if (rLo != revLoCache || rHi != revHiCache)   // solo si cambió (no reservar memoria en cada bloque)
                {
                revLoCache = rLo; revHiCache = rHi;
                auto lo = orvdsp::C::makeHighPass(currentSampleRate, juce::jmax(20.0f, rLo), 0.7071f);
                auto hi = orvdsp::C::makeLowPass(currentSampleRate, juce::jmin(rHi, (float) (0.45 * currentSampleRate)), 0.7071f);
                for (int c = 0; c < 2; ++c) { *revLo[c].coefficients = *lo; *revHi[c].coefficients = *hi; }
                }
            }

            const float rt60 = reverbSeconds(type, decay);
            const float scale = t.scMin + (t.scMax - t.scMin) * size;
            fdn.set(scale, rt60, t.damp * (1.15f - 0.5f * size), t.modMs, t.diff, t.bassMult);

            const float revDuckAmt = P("reverbDuck") * 0.01f;
            const float rDet = std::exp(-1.0f / (0.05f * sr)), rAtk = std::exp(-1.0f / (0.02f * sr)), rRel = std::exp(-1.0f / (0.35f * sr));
            const int preSize = (int) preBuf[0].size();
            const int pre = juce::jlimit(0, preSize - 2, (int) (P("reverbPre") * 0.001f * sr));
            const float dryG = std::cos(reverbMix * juce::MathConstants<float>::halfPi);
            const float wetG = std::sin(reverbMix * juce::MathConstants<float>::halfPi) * t.gain * 0.9f;
            for (int n = 0; n < numSamples; ++n)
            {
                const float xl = buffer.getSample(0, n), xr = buffer.getSample(numCh > 1 ? 1 : 0, n);
                int rd = preWrite - pre;
                if (rd < 0) rd += preSize;
                preBuf[0][(size_t) preWrite] = xl;
                preBuf[1][(size_t) preWrite] = xr;
                const float pl = preBuf[0][(size_t) rd], pr = preBuf[1][(size_t) rd];
                if (++preWrite >= preSize) preWrite = 0;

                revRamp = juce::jmin(1.0f, revRamp + 1.0f / (0.04f * (float) sr));   // entra en 40 ms
                float wl, wr;
                fdn.process(pl, pr, wl, wr);
                // ancho (Room más cerrada)
                const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * t.width;
                wl = mid + side; wr = mid - side;

                float duckT = 1.0f;
                if (revDuckAmt > 0.001f)
                {
                    revDuckEnv = juce::jmax(juce::jmax(std::abs(xl), std::abs(xr)), revDuckEnv * rDet);
                    const float lvD = juce::Decibels::gainToDecibels(revDuckEnv, -120.0f);
                    duckT = 1.0f - revDuckAmt * 0.85f * juce::jlimit(0.0f, 1.0f, (lvD + 45.0f) / 25.0f);
                }
                revDuckGain = duckT + (duckT < revDuckGain ? rAtk : rRel) * (revDuckGain - duckT);

                for (int c = 0; c < numCh; ++c)
                {
                    float wv = c == 0 ? wl : wr;
                    if (! std::isfinite(wv)) { wv = 0.0f; fdn.reset(); }
                    wv = wetLp[c].processSample(wetHp[c].processSample(wv));
                    if (revLoOn) wv = revLo[c].processSample(wv);
                    if (revHiOn) wv = revHi[c].processSample(wv);
                    auto* d = buffer.getWritePointer(c);
                    d[n] = d[n] * dryG + wv * wetG * revDuckGain * revRamp;
                }
            }
        }
    }

    spectrumWrite.store(specW, std::memory_order_release);

    {   // IGUALAR NIVEL: compara el volumen de la voz procesada con el de la original (promedio de ~1,5 s)
        // y compensa la diferencia, así comprimir/saturar no "gana" por sonar más fuerte
        const bool lm = P("lvlMatch") > 0.5f;
        double ei = 0.0, eo = 0.0;
        for (int c = 0; c < numCh && c < 2; ++c)
        {
            const float* d = buffer.getReadPointer(c); const float* q = dryBuf.getReadPointer(c);
            for (int n = 0; n < numSamples; ++n) { eo += (double) d[n] * d[n]; ei += (double) q[n] * q[n]; }
        }
        const double ni = ei / juce::jmax(1, numSamples * juce::jmin(2, numCh)), no = eo / juce::jmax(1, numSamples * juce::jmin(2, numCh));
        // promedio lento (~15 s; los primeros 3 s más rápido para arrancar) del nivel en dB, solo cuando hay voz: así iguala el volumen percibido sin "deshacer" la compresión
        lmAcc += numSamples; lmEi += ni * numSamples; lmEo += no * numSamples;
        if (lmAcc >= (int) (0.02f * sr))
        {
            const double mi = lmEi / lmAcc, mo = lmEo / lmAcc;
            if (mi > 3.0e-6)
            {
                const float aP = 1.0f - std::exp(-(float) lmAcc / ((lmT < 3.0f ? 1.5f : 15.0f) * sr)); lmT += (float) lmAcc / sr;
                const float di = 10.0f * std::log10((float) mi), dO = 10.0f * std::log10((float) juce::jmax(1.0e-12, mo));
                if (! lmInit) { lmPin = di; lmPout = dO; lmInit = true; }
                lmPin += aP * (di - lmPin); lmPout += aP * (dO - lmPout);
            }
            lmAcc = 0; lmEi = lmEo = 0.0;
        }
        const float aG = 1.0f - std::exp(-(float) numSamples / (1.5f * sr));
        float tgt = 0.0f;
        if (lm && lmInit) tgt = juce::jlimit(-18.0f, 18.0f, lmPin - lmPout);
        const float prev = juce::Decibels::decibelsToGain(lmDb);
        lmDb += aG * (tgt - lmDb);
        if (! bypassed && (lm || std::abs(lmDb) > 0.01f))
            buffer.applyGainRamp(0, numSamples, prev, juce::Decibels::decibelsToGain(lmDb));
        lvlMatchDb.store(lmDb);
    }

    {   // salida: rampa entre bloques (mover la perilla no hace "escalones")
        const float og = juce::Decibels::decibelsToGain(P("output"));
        if (outGainSm < 0.0f) outGainSm = og;
        buffer.applyGainRamp(0, numSamples, outGainSm, og);
        outGainSm = og;
    }

    {   // compensación de latencia (ver kMaxOs): la señal procesada y la seca salen con el mismo retraso total
        const int want = orvdsp::Os2::delay * (kMaxOs - juce::jlimit(0, kMaxOs, nOsBlock));
        if (compCur < 0) { compCur = compPrev = want; compX = 1.0f; }
        if (want != compCur && compX >= 1.0f) { compPrev = compCur; compCur = want; compX = 0.0f; }
        const float kx = 1.0f / (0.02f * sr);
        const int dryD = orvdsp::Os2::delay * kMaxOs;
        for (int n = 0; n < numSamples; ++n)
        {
            for (int c = 0; c < numCh && c < 2; ++c)
            {
                auto& wb = compBuf[c]; auto& db = compBuf[c + 2];
                float* d = buffer.getWritePointer(c);
                wb[(size_t) compW] = d[n];
                const float a = wb[(size_t) ((compW - compCur) & 511)], b = wb[(size_t) ((compW - compPrev) & 511)];
                d[n] = b + (a - b) * compX;                                   // cambio de retraso con fundido (sin clic)
                db[(size_t) compW] = dryBuf.getReadPointer(c)[n];
                dryBuf.getWritePointer(c)[n] = db[(size_t) ((compW - dryD) & 511)];
            }
            compX = juce::jmin(1.0f, compX + kx);
            compW = (compW + 1) & 511;
        }
    }
    // protección de salida (v0.9.10): limitador con 1 ms de anticipación (techo -0.5 dBFS, estéreo enlazado).
    // Antes bajaba la ganancia de golpe en la misma muestra del pico (eso se escuchaba como saturación);
    // ahora ve el pico 1 ms antes y baja en rampa, así no distorsiona. La seca se retrasa igual (BYPASS alineado).
    {
        const float ceil = 0.944f;
        const float relK = std::exp(-1.0f / (0.08f * sr));
        const int L = olLen;
        auto* Lp = buffer.getWritePointer(0);
        auto* Rp = numCh > 1 ? buffer.getWritePointer(1) : nullptr;
        for (int n = 0; n < numSamples; ++n)
        {
            float pk = std::abs(Lp[n]); if (Rp) pk = juce::jmax(pk, std::abs(Rp[n]));
            const float need = pk > ceil ? ceil / pk : 1.0f;
            outLimG = need < outLimG ? need : juce::jmin(need, 1.0f + relK * (outLimG - 1.0f));
            olMinBuf[(size_t) olPos] = outLimG;
            float gmin = 1.0f;
            for (int k = 0; k <= L; ++k) gmin = juce::jmin(gmin, olMinBuf[(size_t) k]);
            olBoxSum += gmin - olBox[(size_t) olPos];
            olBox[(size_t) olPos] = gmin;
            const float g = juce::jmin(1.0f, (float) (olBoxSum / (double) (L + 1)));
            for (int c = 0; c < numCh && c < 2; ++c)
            {
                float* d = buffer.getWritePointer(c);
                const float x = d[n];
                d[n] = olBuf[c][(size_t) olPos] * g;   // la señal de hace L+1 muestras
                olBuf[c][(size_t) olPos] = x;
                float* dr = dryBuf.getWritePointer(c);
                const float xd = dr[n];
                dr[n] = olDry[c][(size_t) olPos];
                olDry[c][(size_t) olPos] = xd;
            }
            if (++olPos > L) olPos = 0;
        }
    }
    {
        const float kB = 1.0f - std::exp(-1.0f / (0.015f * sr));
        const float tgt = bypassed ? 0.0f : 1.0f;
        for (int n = 0; n < numSamples; ++n)
        {
            bypassMix += kB * (tgt - bypassMix);
            if (bypassMix > 0.9999f && tgt == 1.0f) { bypassMix = 1.0f; continue; }
            for (int c = 0; c < numCh; ++c)
            {
                float* d = buffer.getWritePointer(c);
                d[n] = d[n] * bypassMix + dryBuf.getReadPointer(c)[n] * (1.0f - bypassMix);
            }
        }
    }

    // SOLO de un punto del EQ
    if (soloIdx >= 0)
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int n = 0; n < numSamples; ++n) d[n] = eqSoloBuf[c][(size_t) n];
        }

    // modo SOLO del de-esser: solo se escucha la banda que está vigilando
    if (listening)
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int n = 0; n < numSamples; ++n) d[n] = listenBuf[c][(size_t) n] * 2.0f;
        }

    // SOLO / escuchar eses de las copias (EQ 2, DE-ESSER 2...)
    for (auto& cpy : copies)
        if (cpy && (cpy->copySoloActive || cpy->copyListenActive))
            for (int c = 0; c < numCh; ++c)
            {
                auto* d = buffer.getWritePointer(c);
                for (int n = 0; n < numSamples; ++n)
                    d[n] = cpy->copySoloActive ? cpy->eqSoloBuf[c][(size_t) n] : cpy->listenBuf[c][(size_t) n] * 2.0f;
            }

    // modo DEMO (sin licencia): cada 15 segundos el audio se corta durante 1 segundo
    if (! licensing.isUnlocked())
    {
        const int64_t period = (int64_t) (15.0 * currentSampleRate), silent = (int64_t) (1.0 * currentSampleRate);
        const float kDemo = 1.0f - std::exp(-1.0f / (0.005f * (float) currentSampleRate));
        for (int n = 0; n < numSamples; ++n)
        {
            const bool mute = ((demoSamples + n) % period) >= period - silent;
            demoGain += kDemo * ((mute ? 0.0f : 1.0f) - demoGain);
            for (int c = 0; c < numCh; ++c) buffer.getWritePointer(c)[n] *= demoGain;
        }
        demoSamples += numSamples;
    }
    else demoGain = 1.0f;

    livePos.store(liveW, std::memory_order_release);
    if (capOn) { capPos.store(capW); if (capW >= capLen) capState.store(2, std::memory_order_release); }
    for (int c = 0; c < 2; ++c)
    {
        const float ip = inPk[numCh > 1 ? c : 0];
        const float op = buffer.getMagnitude(numCh > 1 ? c : 0, 0, numSamples);
        inPeak[c].store(juce::jmax(inPeak[c].load(), ip));
        outPeak[c].store(juce::jmax(outPeak[c].load(), op));
    }
    gr1176.store(juce::jmax(gr1176.load(), maxGr1176));
    for (int k = 0; k < 3; ++k) densAct[k].store(densOn ? dGainDb[k] : 0.0f);
    grLA2A.store(juce::jmax(grLA2A.load(), maxGrLA));
    grBus.store(juce::jmax(grBus.load(), maxGrBus)); grVm.store(juce::jmax(grVm.load(), maxGrVm)); grReso.store(juce::jmax(grReso.load(), maxGrReso)); grNy.store(juce::jmax(grNy.load(), maxGrNy));
    grDeess.store(juce::jmax(grDeess.load(), maxGrDeess));
    grGate.store(juce::jmax(grGate.load(), P("gateBypass") > 0.5f ? 0.0f : juce::jlimit(0.0f, 60.0f, -juce::Decibels::gainToDecibels(gateGain, -60.0f))));
}

const std::vector<OhRightVoxAudioProcessor::FactoryPreset>& OhRightVoxAudioProcessor::factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        { "Default", {} },
        // cadenas inspiradas en artistas (videos de @po9t)
        { "1AN", { { "deessThr", -48.0f }, { "deessRange", 18.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "output", -3.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 0.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.401f }, { "reverbSize", 0.7f }, { "reverbMix", 0.2f }, { "reverbPre", 10.0f }, { "reverbDuck", 20.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.16f }, { "delayDuck", 55.0f }, { "stackVoices", 0.0f }, { "stackWidth", 60.0f }, { "stackMix", 25.0f }, { "stackDetune", 8.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "laPeak", 30.4f }, { "laGain", 26.5f }, { "pultLowFreq", 2.0f }, { "pultLowBoost", 1.9f }, { "pultLowAtten", 1.5f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.9f }, { "pultHiBw", 0.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.2f }, { "deessAmount", 45.0f }, { "deessFreq", 8000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.1f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.2f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 1.8f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 1.7f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f } } },
        { "PEEP SHOW", { { "deessThr", -42.2f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.3f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 1.0f }, { "reverbDecay", 0.214f }, { "reverbSize", 0.7f }, { "reverbMix", 0.277f }, { "reverbPre", 10.0f }, { "reverbHigh", 8300.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.189f }, { "delayDuck", 55.0f }, { "c76In", 7.4f }, { "c76Out", 0.6f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.3f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 2.8f }, { "deessAmount", 40.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -2.3f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 2.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -1.7f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 23.5f }, { "laPeak", 28.0f } } },
        { "TRIPLE X", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "output", -2.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 2.0f }, { "reverbDecay", 0.42f }, { "reverbSize", 0.7f }, { "reverbMix", 0.07f }, { "reverbPre", 10.0f }, { "delayType", 0.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.4f }, { "delayMix", 0.2f }, { "delayDuck", 65.0f }, { "delayLow", 610.0f }, { "delayHigh", 4870.0f }, { "c76In", 18.4f }, { "c76Out", 0.3f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.08f }, { "c76Rel", 250.0f }, { "airMid", 21.0f }, { "airHigh", 24.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.9f }, { "deessAmount", 50.0f }, { "deessFreq", 8000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -0.2f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 3.1f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 1.7f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 4.7f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "laGain", 22.2f }, { "laPeak", 28.9f } } },
        { "TWIZZY", { { "deessThr", -41.8f }, { "deessRange", 12.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -2.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 130.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.25f }, { "delayMix", 0.16f }, { "delayDuck", 55.0f }, { "stackVoices", 1.0f }, { "stackWidth", 100.0f }, { "stackMix", 50.0f }, { "stackDetune", 16.0f }, { "stackTime", 10.0f }, { "stackLow", 250.0f }, { "laPeak", 30.7f }, { "laGain", 20.7f }, { "pultHiFreq", 5.0f }, { "pultHiBoost", 1.8f }, { "pultHiBw", 0.0f }, { "airMid", 24.0f }, { "airHigh", 30.0f }, { "eqHighFreq", 8000.0f }, { "eqHighType", 2.0f }, { "eqHighGain", 0.7f }, { "eqHighQ", 0.7f }, { "deessAmount", 50.0f }, { "deessFreq", 6500.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.9f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.1f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 21.5f }, { "c76Out", 0.3f } } },
        { "BRAKE", { { "deessThr", -42.2f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.4f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 1.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 2.0f }, { "reverbDecay", 0.531f }, { "reverbSize", 0.7f }, { "reverbMix", 0.3f }, { "reverbPre", 10.0f }, { "c76In", 8.2f }, { "c76Out", 0.5f }, { "c76Ratio", 0.0f }, { "laPeak", 29.8f }, { "laGain", 24.6f }, { "vtTube", 1.0f }, { "vtIn", 4.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.25f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.3f }, { "deessAmount", 40.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 30.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.7f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -0.5f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -1.8f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 2.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "LITH", { { "deessThr", -41.8f }, { "deessRange", 12.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -0.4f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 1.0f }, { "reverbDecay", 0.307f }, { "reverbSize", 0.8f }, { "reverbMix", 0.196f }, { "reverbPre", 15.0f }, { "reverbLow", 330.0f }, { "delayType", 0.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.1f }, { "delayMix", 0.122f }, { "delayDuck", 64.0f }, { "delayLow", 250.0f }, { "delayHigh", 6420.0f }, { "laPeak", 35.1f }, { "laGain", 20.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.5f }, { "deessAmount", 50.0f }, { "deessFreq", 6500.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -2.1f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 2.6f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.1f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.7f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.6f } } },
        { "ES DEE", { { "deessThr", -44.8f }, { "deessRange", 12.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -0.7f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "delayType", 0.0f }, { "delaySync", 1.0f }, { "delayDiv", 1.0f }, { "delayFeedback", 0.47f }, { "delayMix", 0.22f }, { "delayDuck", 75.0f }, { "delayLow", 1120.0f }, { "delayHigh", 5350.0f }, { "stackVoices", 0.0f }, { "stackWidth", 70.0f }, { "stackMix", 50.0f }, { "stackDetune", 9.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "c76In", 19.1f }, { "c76Out", 0.4f }, { "c76Ratio", 0.0f }, { "deessAmount", 55.0f }, { "deessFreq", 6500.0f }, { "deessHarsh", 40.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -3.2f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -2.3f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -2.6f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 2.2f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.4f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f }, { "laGain", 20.8f }, { "laPeak", 31.3f } } },
        { "YUKON NIGHTS", { { "deessThr", -42.2f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 6.0f }, { "reverbDecay", 0.616f }, { "reverbSize", 0.7f }, { "reverbMix", 0.047f }, { "reverbPre", 10.0f }, { "reverbHigh", 5500.0f }, { "laPeak", 32.9f }, { "laGain", 22.5f }, { "pultLowFreq", 3.0f }, { "pultLowBoost", 0.0f }, { "pultLowAtten", 0.6f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 3.5f }, { "pultHiBw", 0.0f }, { "pultAttFreq", 2.0f }, { "pultHiAtten", 1.6f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.46f }, { "deessAmount", 40.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.4f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -1.2f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -0.8f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.3f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 23.0f }, { "c76Out", 0.4f } } },
        { "PINK GUY", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "eqHighGain", -1.8f }, { "eqHighOn", 1.0f }, { "output", -1.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 150.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 1.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 0.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 2.0f }, { "reverbDecay", 0.841f }, { "reverbSize", 0.7f }, { "reverbMix", 0.201f }, { "reverbPre", 10.0f }, { "lpfFreq", 9000.0f }, { "c76In", 10.5f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.08f }, { "c76Rel", 400.0f }, { "c76Out", 2.6f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.35f }, { "sfxLofi", 1.0f }, { "sfxLofiMix", 0.18f }, { "deessAmount", 50.0f }, { "deessFreq", 8000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -2.6f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -3.0f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -3.5f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -3.0f }, { "reverbLow", 250.0f }, { "laGain", 23.3f }, { "laPeak", 28.4f } } },
        { "TRIGGER", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.0f }, { "reverbSize", 0.5f }, { "reverbMix", 0.18f }, { "reverbPre", 20.0f }, { "reverbHigh", 5500.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.62f }, { "delayMix", 0.24f }, { "delayDuck", 60.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 32.0f }, { "stackDetune", 13.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "laPeak", 32.5f }, { "laGain", 22.2f }, { "airMid", 20.0f }, { "airHigh", 30.0f }, { "eqLoMidFreq", 300.0f }, { "eqLoMidGain", -1.5f }, { "eqLoMidQ", 1.2f }, { "eqHiMidFreq", 3000.0f }, { "eqHiMidGain", 1.5f }, { "eqHiMidQ", 1.0f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.0f }, { "eqHighQ", 0.7f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 23.0f }, { "c76Out", 0.4f } } },
        { "BUGGED", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 39.0f }, { "deessMode", 50.0f }, { "output", -1.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.235f }, { "reverbSize", 0.67f }, { "reverbMix", 0.16f }, { "reverbPre", 10.0f }, { "reverbLow", 620.0f }, { "reverbHigh", 12000.0f }, { "stackVoices", 1.0f }, { "stackWidth", 90.0f }, { "stackMix", 32.0f }, { "stackDetune", 11.0f }, { "stackTime", 16.0f }, { "stackLow", 250.0f }, { "c76In", 20.7f }, { "c76Out", 0.5f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "airMid", 22.0f }, { "airHigh", 28.0f }, { "eqLoMidFreq", 250.0f }, { "eqLoMidGain", -2.0f }, { "eqLoMidQ", 1.0f }, { "eqMidFreq", 1500.0f }, { "eqMidGain", 2.5f }, { "eqMidQ", 0.8f }, { "deessAmount", 65.0f }, { "deessFreq", 7500.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -0.3f }, { "eqHighQ", 0.7f }, { "laGain", 20.6f }, { "laPeak", 30.8f } } },
        { "D3KO", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.364f }, { "reverbSize", 0.7f }, { "reverbMix", 0.12f }, { "reverbPre", 10.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.12f }, { "delayDuck", 55.0f }, { "delayLR", 1.0f }, { "delayDivR", 7.0f }, { "stackVoices", 1.0f }, { "stackWidth", 90.0f }, { "stackMix", 32.0f }, { "stackDetune", 10.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "c76In", 15.2f }, { "c76Out", 0.5f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "airMid", 20.0f }, { "airHigh", 26.0f }, { "eqLoMidFreq", 350.0f }, { "eqLoMidGain", -2.0f }, { "eqLoMidQ", 1.0f }, { "eqPresFreq", 3500.0f }, { "eqPresGain", -1.5f }, { "eqPresQ", 2.0f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 50.0f }, { "deessHarsh", 50.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.3f }, { "eqHighQ", 0.7f }, { "laGain", 20.1f }, { "laPeak", 31.9f } } },
        { "XTACY", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 25.1f }, { "deessMode", 50.0f }, { "eqHighOn", 1.0f }, { "output", -0.3f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 0.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 1.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 1.0f }, { "reverbDecay", 0.387f }, { "reverbSize", 0.9f }, { "reverbMix", 0.183f }, { "reverbPre", 10.0f }, { "reverbHigh", 7000.0f }, { "delayType", 0.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.45f }, { "delayMix", 0.097f }, { "delayDuck", 55.0f }, { "delayDrive", 40.0f }, { "gateThr", -50.0f }, { "c76In", 12.1f }, { "c76Out", -0.3f }, { "c76Ratio", 1.0f }, { "c76Atk", 0.08f }, { "c76Rel", 250.0f }, { "densAmt", 12.0f }, { "vxComp", 19.0f }, { "vxGain", 0.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.4f }, { "airMid", 22.0f }, { "airHigh", 30.0f }, { "eqHighFreq", 10000.0f }, { "eqHighGain", 0.1f }, { "deessAmount", 55.0f }, { "deessFreq", 9000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -4.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 0.9f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 2.6f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -3.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "laGain", 23.4f }, { "laPeak", 28.1f } } },
        { "AFTERTHOUGHT", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -1.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.364f }, { "reverbSize", 0.7f }, { "reverbMix", 0.14f }, { "reverbPre", 15.0f }, { "stackVoices", 0.0f }, { "stackWidth", 55.0f }, { "stackMix", 25.0f }, { "stackDetune", 7.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "c76In", 7.4f }, { "c76Out", 0.5f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.08f }, { "c76Rel", 350.0f }, { "laPeak", 30.3f }, { "laGain", 25.6f }, { "pultHiFreq", 5.0f }, { "pultHiBoost", 2.4f }, { "pultHiBw", 0.0f }, { "eqLoMidFreq", 300.0f }, { "eqLoMidGain", -2.0f }, { "eqLoMidQ", 1.0f }, { "eqHiMidFreq", 2500.0f }, { "eqHiMidGain", 1.5f }, { "eqHiMidQ", 1.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.5f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f } } },
        // trap de los TikTok de @po9t.mp3
        { "VAMP", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 45.3f }, { "deessMode", 50.0f }, { "output", 1.4f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 6.0f }, { "reverbDecay", 0.754f }, { "reverbSize", 1.0f }, { "reverbMix", 0.063f }, { "reverbPre", 10.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.04f }, { "delayDuck", 55.0f }, { "c76Ratio", 4.0f }, { "c76In", 24.6f }, { "c76Out", -6.0f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "laPeak", 31.1f }, { "laGain", 23.5f }, { "airMid", 19.0f }, { "airHigh", 20.0f }, { "sfxWide", 1.0f }, { "sfxWideMix", 0.154f }, { "deessAmount", 55.0f }, { "deessFreq", 6900.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -3.9f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 2.6f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.1f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 0.3f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.4f }, { "eqHighQ", 0.7f } } },
        { "X MAN", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.9f }, { "hpfOn", 1.0f }, { "hpfFreq", 150.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 1.0f }, { "reverbDecay", 0.102f }, { "reverbSize", 0.7f }, { "reverbMix", 0.123f }, { "reverbPre", 10.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.138f }, { "delayDuck", 55.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 24.745f }, { "stackDetune", 13.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "c76Ratio", 0.0f }, { "c76In", 15.2f }, { "c76Out", 0.2f }, { "c76Atk", 0.08f }, { "c76Rel", 120.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 3.3f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 0.1f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 0.6f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 2.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 24.3f }, { "laPeak", 26.1f } } },
        { "NO STYLIST", { { "deessThr", -45.1f }, { "deessRange", 18.0f }, { "deessDet", 76.2f }, { "deessMode", 50.0f }, { "output", -0.7f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.478f }, { "reverbSize", 1.0f }, { "reverbMix", 0.252f }, { "reverbPre", 27.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.133f }, { "delayDuck", 55.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 18.344f }, { "stackDetune", 13.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "laPeak", 31.2f }, { "laGain", 20.1f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -1.0f }, { "deessAmount", 70.0f }, { "deessFreq", 4600.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.7f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -2.6f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 1.8f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 23.0f }, { "c76Out", 0.3f } } },
        { "XO TOUR", { { "deessThr", -42.4f }, { "deessRange", 18.0f }, { "deessDet", 76.2f }, { "deessMode", 50.0f }, { "output", -3.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.478f }, { "reverbSize", 1.0f }, { "reverbMix", 0.089f }, { "reverbPre", 27.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.05f }, { "delayDuck", 55.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 11.486f }, { "stackDetune", 13.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "c76Ratio", 1.0f }, { "c76In", 16.0f }, { "c76Out", -0.6f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "densAmt", 14.0f }, { "sfxRadio", 1.0f }, { "sfxRadioMix", 0.08f }, { "deessAmount", 65.0f }, { "deessFreq", 4600.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -2.1f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 1.4f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 2.0f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -1.1f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 24.1f }, { "laPeak", 26.4f } } },
        { "LOVE SCARS", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 180.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 5.0f }, { "reverbDecay", 0.679f }, { "reverbSize", 1.0f }, { "reverbMix", 0.143f }, { "reverbPre", 14.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 9730.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.7f }, { "delayMix", 0.089f }, { "delayDuck", 55.0f }, { "delayLow", 920.0f }, { "delayHigh", 4460.0f }, { "delayDrive", 40.0f }, { "c76Ratio", 0.0f }, { "c76In", 18.4f }, { "c76Out", 0.3f }, { "c76Atk", 0.08f }, { "c76Rel", 170.0f }, { "airMid", 25.0f }, { "airHigh", 20.0f }, { "sfxRadio", 1.0f }, { "sfxRadioMix", 0.15f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 50.0f }, { "deessHarsh", 50.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.1f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 2.1f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 4.5f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.8f }, { "eqHighQ", 0.7f }, { "laGain", 20.4f }, { "laPeak", 31.8f } } },
        { "999", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", 1.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 1.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.324f }, { "reverbSize", 0.7f }, { "reverbMix", 0.238f }, { "reverbPre", 10.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.2f }, { "delayDuck", 55.0f }, { "delayLR", 1.0f }, { "delayDivR", 4.0f }, { "c76Ratio", 0.0f }, { "c76In", 11.3f }, { "c76Out", 0.5f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "vtIn", 3.0f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 40.0f }, { "deessHarsh", 40.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -0.7f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.3f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 1.3f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 4.7f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.4f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 19.9f }, { "laPeak", 32.0f } } },
        { "CACTUS", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.696f }, { "reverbSize", 1.0f }, { "reverbMix", 0.14f }, { "reverbPre", 27.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 8.0f }, { "delayFeedback", 0.4f }, { "delayMix", 0.082f }, { "delayDuck", 55.0f }, { "delayLow", 610.0f }, { "delayHigh", 4870.0f }, { "delayLR", 1.0f }, { "delayDivR", 4.0f }, { "delayDrive", 30.0f }, { "laPeak", 33.6f }, { "laGain", 17.9f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.378f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.6f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -2.3f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 0.8f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 4.1f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.5f } } },
        { "6 GOD", { { "deessThr", -42.2f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.8f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 6.0f }, { "reverbDecay", 0.634f }, { "reverbSize", 1.0f }, { "reverbMix", 0.114f }, { "reverbPre", 30.0f }, { "reverbLow", 250.0f }, { "reverbHigh", 6660.0f }, { "densAmt", 8.0f }, { "laPeak", 31.6f }, { "laGain", 24.4f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.05f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.3f }, { "deessAmount", 40.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -3.2f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.3f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -1.7f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.8f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -1.8f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 4.8f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.4f } } },
        { "TIMELESS", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -1.5f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.654f }, { "reverbSize", 1.0f }, { "reverbMix", 0.175f }, { "reverbPre", 16.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.47f }, { "delayMix", 0.101f }, { "delayDuck", 76.0f }, { "delayLow", 700.0f }, { "delayHigh", 10750.0f }, { "delayLR", 1.0f }, { "delayDivR", 4.0f }, { "delayDrive", 45.0f }, { "c76Ratio", 0.0f }, { "c76In", 17.6f }, { "c76Out", 0.5f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.3f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -2.8f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 0.3f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 0.2f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.0f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 22.0f }, { "laPeak", 29.4f } } },
        { "VULTURES", { { "deessThr", -45.1f }, { "deessRange", 12.0f }, { "deessDet", 53.5f }, { "deessMode", 50.0f }, { "output", -1.5f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.068f }, { "reverbSize", 0.7f }, { "reverbMix", 0.14f }, { "reverbPre", 20.0f }, { "reverbHigh", 8000.0f }, { "c76Ratio", 1.0f }, { "c76In", 14.5f }, { "c76Out", -0.6f }, { "c76Atk", 0.08f }, { "c76Rel", 250.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.35f }, { "eqLoMidFreq", 220.0f }, { "eqLoMidGain", 1.0f }, { "eqLoMidQ", 0.9f }, { "eqPresFreq", 3500.0f }, { "eqPresGain", 2.0f }, { "eqPresQ", 1.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.2f }, { "deessAmount", 55.0f }, { "deessFreq", 6200.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 23.3f }, { "laPeak", 28.3f } } },
        { "GLOCK", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 130.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.15f }, { "delayMix", 0.13f }, { "delayDuck", 65.0f }, { "delayLR", 1.0f }, { "delayDivR", 4.0f }, { "c76Ratio", 1.0f }, { "c76In", 26.2f }, { "c76Out", -0.6f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "densAmt", 12.0f }, { "airMid", 23.0f }, { "airHigh", 22.0f }, { "sfxFlange", 1.0f }, { "sfxFlangeMix", 0.4f }, { "sfxP3", 0.15f }, { "eqLoMidFreq", 300.0f }, { "eqLoMidGain", -2.0f }, { "eqLoMidQ", 1.0f }, { "eqPresFreq", 2500.0f }, { "eqPresGain", 2.0f }, { "eqPresQ", 1.0f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.3f }, { "eqHighQ", 0.7f }, { "laGain", 21.3f }, { "laPeak", 30.1f } } },
        { "CALI", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", 2.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 150.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.696f }, { "reverbSize", 1.0f }, { "reverbMix", 0.24f }, { "reverbPre", 27.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "laPeak", 34.9f }, { "laGain", 16.8f }, { "sfxFlange", 1.0f }, { "sfxFlangeMix", 0.2f }, { "sfxP3", 0.15f }, { "eqLoMidFreq", 228.0f }, { "eqLoMidGain", -3.4f }, { "eqLoMidQ", 1.0f }, { "eqMidFreq", 1020.0f }, { "eqMidGain", 1.8f }, { "eqMidQ", 0.8f }, { "eqHiMidFreq", 2640.0f }, { "eqHiMidGain", -1.0f }, { "eqHiMidQ", 1.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 3.0f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.6f } } },
        { "MILLION", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", 0.9f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.042f }, { "reverbSize", 0.7f }, { "reverbMix", 0.3f }, { "reverbPre", 14.0f }, { "reverbHigh", 8000.0f }, { "c76Ratio", 0.0f }, { "c76In", 18.4f }, { "c76Out", 0.4f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.36f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.1f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -1.5f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 0.8f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -0.8f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.1f }, { "eqHighQ", 0.7f }, { "laGain", 18.7f }, { "laPeak", 32.3f } } },
        { "SHINE", { { "deessThr", -48.0f }, { "deessRange", 18.0f }, { "deessDet", 39.0f }, { "deessMode", 50.0f }, { "output", -3.4f }, { "hpfOn", 1.0f }, { "hpfFreq", 140.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.12f }, { "delayDuck", 60.0f }, { "c76Ratio", 2.0f }, { "c76In", 24.6f }, { "c76Out", -0.2f }, { "c76Atk", 0.08f }, { "c76Rel", 150.0f }, { "densAmt", 18.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.3f }, { "eqLoMidFreq", 350.0f }, { "eqLoMidGain", -2.0f }, { "eqLoMidQ", 1.0f }, { "eqHiMidFreq", 2000.0f }, { "eqHiMidGain", 1.5f }, { "eqHiMidQ", 1.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.9f }, { "deessAmount", 55.0f }, { "deessFreq", 7500.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 23.5f }, { "laPeak", 27.9f } } },
        { "NIGHTS LIKE THIS", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -3.8f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.401f }, { "reverbSize", 0.7f }, { "reverbMix", 0.171f }, { "reverbPre", 52.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7730.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.085f }, { "delayDuck", 65.0f }, { "laPeak", 30.3f }, { "laGain", 24.8f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 2.2f }, { "pultHiBw", 0.0f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.431f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 2.9f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.2f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 0.4f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.1f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.4f } } },
        { "TWENTIES", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.8f }, { "deessMode", 50.0f }, { "output", -3.7f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.469f }, { "reverbSize", 0.7f }, { "reverbMix", 0.075f }, { "reverbPre", 60.0f }, { "reverbLow", 650.0f }, { "reverbHigh", 15000.0f }, { "stackVoices", 0.0f }, { "stackWidth", 70.0f }, { "stackMix", 43.035f }, { "stackDetune", 9.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "laPeak", 31.8f }, { "laGain", 23.9f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.4f }, { "deessAmount", 55.0f }, { "deessFreq", 6950.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -0.2f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 0.6f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.4f } } },
        { "ACT II", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "output", -3.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 2.0f }, { "reverbDecay", 1.0f }, { "reverbSize", 0.7f }, { "reverbMix", 0.16f }, { "reverbPre", 10.0f }, { "reverbLow", 750.0f }, { "reverbHigh", 6000.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.1f }, { "delayDuck", 70.0f }, { "laPeak", 30.4f }, { "laGain", 26.5f }, { "c76Ratio", 0.0f }, { "c76In", 19.1f }, { "c76Out", 0.3f }, { "deessAmount", 55.0f }, { "deessFreq", 8000.0f }, { "deessHarsh", 30.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -0.2f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 2.1f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 2.9f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.6f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "BASED", { { "deessThr", -45.6f }, { "deessRange", 12.0f }, { "deessDet", 62.6f }, { "deessMode", 50.0f }, { "output", -3.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "laPeak", 31.8f }, { "laGain", 25.0f }, { "eqPresFreq", 6000.0f }, { "eqPresGain", 2.5f }, { "eqPresQ", 0.8f }, { "deessAmount", 55.0f }, { "deessFreq", 5500.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -0.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 19.9f }, { "c76Out", 0.4f } } },
        { "CAMO", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.9f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.126f }, { "reverbSize", 1.0f }, { "reverbMix", 0.2f }, { "reverbPre", 28.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 9400.0f }, { "c76Ratio", 0.0f }, { "c76In", 9.8f }, { "c76Out", 0.3f }, { "c76Atk", 0.08f }, { "c76Rel", 300.0f }, { "densAmt", 10.0f }, { "eqLoMidFreq", 250.0f }, { "eqLoMidGain", 1.5f }, { "eqLoMidQ", 0.9f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.7f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 22.8f }, { "laPeak", 29.1f } } },
        { "2093", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", 1.5f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.696f }, { "reverbSize", 1.0f }, { "reverbMix", 0.181f }, { "reverbPre", 27.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "laPeak", 35.0f }, { "laGain", 17.9f }, { "airMid", 33.0f }, { "airHigh", 40.0f }, { "sfxFlange", 1.0f }, { "sfxFlangeMix", 0.2f }, { "sfxP3", 0.2f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 1.7f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.0f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 0.4f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.8f }, { "eqHighQ", 0.7f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 23.0f }, { "c76Out", 0.5f } } },
        { "ABSTRACT", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "output", -1.9f }, { "hpfOn", 1.0f }, { "hpfFreq", 150.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 1.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.12f }, { "delayDuck", 65.0f }, { "c76Ratio", 0.0f }, { "c76In", 9.0f }, { "c76Out", 0.5f }, { "laPeak", 30.1f }, { "laGain", 24.4f }, { "vtIn", 3.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.15f }, { "eqLoMidFreq", 200.0f }, { "eqLoMidGain", 1.0f }, { "eqLoMidQ", 0.9f }, { "eqPresFreq", 3000.0f }, { "eqPresGain", 1.5f }, { "eqPresQ", 1.0f }, { "deessAmount", 55.0f }, { "deessFreq", 8000.0f }, { "deessHarsh", 30.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.5f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "CRYBABY", { { "deessThr", -45.2f }, { "deessRange", 18.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -0.8f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 2.0f }, { "reverbDecay", 1.0f }, { "reverbSize", 0.7f }, { "reverbMix", 0.186f }, { "reverbPre", 13.0f }, { "reverbLow", 400.0f }, { "reverbHigh", 8300.0f }, { "c76Ratio", 1.0f }, { "c76In", 25.4f }, { "c76Out", -0.4f }, { "c76Atk", 0.08f }, { "c76Rel", 250.0f }, { "deessAmount", 60.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -4.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -2.3f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -0.6f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.2f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.1f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 19.8f }, { "laPeak", 31.1f } } },
        { "OXYGEN", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", 0.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.967f }, { "reverbSize", 0.7f }, { "reverbMix", 0.18f }, { "reverbPre", 27.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 10170.0f }, { "laPeak", 34.9f }, { "laGain", 17.9f }, { "airMid", 19.0f }, { "airHigh", 31.0f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.3f }, { "eqLoMidFreq", 250.0f }, { "eqLoMidGain", 1.5f }, { "eqLoMidQ", 0.8f }, { "eqHiMidFreq", 2500.0f }, { "eqHiMidGain", -1.0f }, { "eqHiMidQ", 1.2f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 40.0f }, { "deessHarsh", 40.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.3f }, { "eqHighQ", 0.7f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 22.3f }, { "c76Out", 0.4f } } },
        { "DAISIES", { { "deessThr", -47.1f }, { "deessRange", 12.0f }, { "deessDet", 47.6f }, { "deessMode", 50.0f }, { "output", -3.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.364f }, { "reverbSize", 0.7f }, { "reverbMix", 0.18f }, { "reverbPre", 10.0f }, { "reverbLow", 360.0f }, { "reverbHigh", 8580.0f }, { "laPeak", 30.3f }, { "laGain", 25.6f }, { "c76Ratio", 0.0f }, { "c76In", 19.9f }, { "c76Out", 0.5f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.4f }, { "deessAmount", 55.0f }, { "deessFreq", 6700.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 1.2f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", -1.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.2f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", -1.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "DREAM POLICE", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", 2.5f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 1.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.364f }, { "reverbSize", 0.7f }, { "reverbMix", 0.18f }, { "reverbPre", 10.0f }, { "reverbHigh", 5000.0f }, { "vtIn", 4.0f }, { "c76Ratio", 0.0f }, { "c76In", 3.5f }, { "c76Out", 0.6f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.5f }, { "sfxLofi", 1.0f }, { "sfxLofiMix", 0.12f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.3f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f }, { "laGain", 18.8f }, { "laPeak", 32.8f } } },
        { "WAY", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 56.0f }, { "deessMode", 50.0f }, { "output", -1.8f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 6.0f }, { "reverbDecay", 0.862f }, { "reverbSize", 0.7f }, { "reverbMix", 0.118f }, { "reverbPre", 49.0f }, { "reverbLow", 300.0f }, { "reverbHigh", 13000.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.25f }, { "delayMix", 0.059f }, { "delayDuck", 70.0f }, { "stackVoices", 0.0f }, { "stackWidth", 90.0f }, { "stackMix", 48.654f }, { "stackDetune", 10.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "laPeak", 32.8f }, { "laGain", 21.3f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.3f }, { "deessAmount", 60.0f }, { "deessFreq", 6000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -2.1f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 3.4f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -0.1f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 23.0f }, { "c76Out", 0.4f } } },
        { "ASTRO", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -1.5f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.235f }, { "reverbSize", 0.7f }, { "reverbMix", 0.266f }, { "reverbPre", 10.0f }, { "laPeak", 31.8f }, { "laGain", 24.1f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.3f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 30.0f }, { "deessHarsh", 30.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.4f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -1.6f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 3.0f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.8f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 18.4f }, { "c76Out", 0.4f } } },
        { "DOA", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 148.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.636f }, { "reverbSize", 1.0f }, { "reverbMix", 0.24f }, { "reverbPre", 15.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "c76Ratio", 1.0f }, { "c76In", 23.0f }, { "c76Out", -0.8f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "densAmt", 12.0f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 3.1f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", -1.3f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.0f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "laGain", 23.6f }, { "laPeak", 27.8f } } },
        { "BLUR", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -3.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "laPeak", 31.8f }, { "laGain", 24.4f }, { "densAmt", 9.0f }, { "pultHiFreq", 5.0f }, { "pultHiBoost", 1.8f }, { "pultHiBw", 0.0f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "eqPresFreq", 12000.0f }, { "eqPresGain", 3.0f }, { "eqPresQ", 0.8f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.7f }, { "eqHighQ", 0.7f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 23.0f }, { "c76Out", 0.3f } } },
        { "DAYDREAM", { { "deessThr", -45.6f }, { "deessRange", 12.0f }, { "deessDet", 62.6f }, { "deessMode", 50.0f }, { "output", -0.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "laPeak", 31.8f }, { "laGain", 25.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.45f }, { "sfxWide", 1.0f }, { "sfxWideMix", 0.3f }, { "eqPresFreq", 12000.0f }, { "eqPresGain", 3.0f }, { "eqPresQ", 0.8f }, { "deessAmount", 55.0f }, { "deessFreq", 5500.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -0.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 2.0f }, { "c76Out", 0.5f } } },
        { "WALLSOCKET", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -1.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 0.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "gateThr", -45.0f }, { "densAmt", 9.0f }, { "pultHiFreq", 5.0f }, { "pultHiBoost", 1.8f }, { "pultHiBw", 0.0f }, { "eqLoMidFreq", 250.0f }, { "eqLoMidGain", 1.0f }, { "eqLoMidQ", 0.9f }, { "eqPresFreq", 10000.0f }, { "eqPresGain", 3.0f }, { "eqPresQ", 0.8f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.7f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "laGain", 23.5f }, { "c76In", 2.7f }, { "c76Out", 0.3f }, { "laPeak", 28.0f } } },
        { "FLASH", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "output", 2.7f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.932f }, { "reverbSize", 0.7f }, { "reverbMix", 0.18f }, { "reverbPre", 10.0f }, { "reverbLow", 300.0f }, { "reverbHigh", 7480.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.6f }, { "delayMix", 0.12f }, { "delayDuck", 65.0f }, { "delayLow", 650.0f }, { "delayHigh", 2890.0f }, { "delayLR", 1.0f }, { "delayDivR", 7.0f }, { "delayDrive", 30.0f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.25f }, { "eqPresFreq", 10000.0f }, { "eqPresGain", 2.5f }, { "eqPresQ", 0.8f }, { "deessAmount", 55.0f }, { "deessFreq", 8000.0f }, { "deessHarsh", 35.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.5f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "laGain", 13.5f }, { "c76In", 16.0f }, { "c76Out", 0.5f }, { "laPeak", 34.8f } } },
        { "SIB", { { "deessThr", -48.0f }, { "deessRange", 24.0f }, { "deessDet", 34.1f }, { "deessMode", 50.0f }, { "output", -0.5f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 0.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 1.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "gateThr", -50.0f }, { "vtIn", 3.0f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "eqLoMidFreq", 150.0f }, { "eqLoMidGain", 1.5f }, { "eqLoMidQ", 0.9f }, { "eqMidFreq", 1000.0f }, { "eqMidGain", -1.5f }, { "eqMidQ", 1.0f }, { "eqPresFreq", 1500.0f }, { "eqPresGain", 1.0f }, { "eqPresQ", 1.0f }, { "deessAmount", 55.0f }, { "deessFreq", 8000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.5f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "laGain", 22.8f }, { "c76In", 2.7f }, { "c76Out", 0.3f }, { "laPeak", 29.1f } } },
        { "FUJI", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -3.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 2.0f }, { "reverbDecay", 0.706f }, { "reverbSize", 0.7f }, { "reverbMix", 0.14f }, { "reverbPre", 10.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.12f }, { "delayDuck", 65.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 30.0f }, { "stackDetune", 11.0f }, { "stackTime", 12.0f }, { "stackLow", 250.0f }, { "c76Ratio", 1.0f }, { "c76In", 15.2f }, { "c76Out", -0.9f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "airMid", 40.0f }, { "airHigh", 26.0f }, { "eqLoMidFreq", 200.0f }, { "eqLoMidGain", 1.5f }, { "eqLoMidQ", 0.9f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.3f }, { "eqHighQ", 0.7f }, { "laGain", 23.8f }, { "laPeak", 27.2f } } },
        { "NOSTALGIA", { { "deessThr", -45.2f }, { "deessRange", 18.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -3.4f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "c76Ratio", 1.0f }, { "c76In", 16.0f }, { "c76Out", -0.8f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "densAmt", 16.0f }, { "airMid", 44.0f }, { "airHigh", 54.0f }, { "deessAmount", 60.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 40.0f }, { "deessHarsh", 45.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -0.1f }, { "eqHighQ", 0.7f }, { "laGain", 24.6f }, { "laPeak", 24.6f } } },
        { "AFTER DARK", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -1.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.0f }, { "reverbSize", 0.7f }, { "reverbMix", 0.233f }, { "reverbPre", 10.0f }, { "reverbHigh", 5500.0f }, { "c76Ratio", 1.0f }, { "c76In", 26.2f }, { "c76Out", -0.6f }, { "c76Atk", 0.08f }, { "c76Rel", 250.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.5f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.0f }, { "deessAmount", 60.0f }, { "deessFreq", 6500.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 0.3f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", 3.3f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 5.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 20.5f }, { "laPeak", 30.4f } } },
        { "CLEAN VERSE", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.1f }, { "hpfOn", 1.0f }, { "hpfFreq", 150.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 2.0f }, { "reverbDecay", 0.841f }, { "reverbSize", 0.7f }, { "reverbMix", 0.12f }, { "reverbPre", 10.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.25f }, { "delayMix", 0.1f }, { "delayDuck", 70.0f }, { "c76Ratio", 0.0f }, { "c76In", 9.0f }, { "c76Out", 0.5f }, { "laPeak", 28.6f }, { "laGain", 25.4f }, { "eqPresFreq", 4000.0f }, { "eqPresGain", 1.5f }, { "eqPresQ", 1.0f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "deessBoxy", 35.0f }, { "deessHarsh", 35.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.3f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "STAY", { { "deessThr", -44.8f }, { "deessRange", 12.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -3.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.324f }, { "reverbSize", 0.7f }, { "reverbMix", 0.14f }, { "reverbPre", 20.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.47f }, { "delayMix", 0.14f }, { "delayDuck", 65.0f }, { "delayLow", 610.0f }, { "delayHigh", 4870.0f }, { "delayLR", 1.0f }, { "delayDivR", 4.0f }, { "delayDrive", 30.0f }, { "c76Ratio", 0.0f }, { "c76In", 23.0f }, { "c76Out", 0.3f }, { "laPeak", 30.3f }, { "laGain", 25.6f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "deessAmount", 55.0f }, { "deessFreq", 6500.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.2f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "STARSHIP", { { "deessThr", -48.0f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -1.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 4.0f }, { "reverbDecay", 0.574f }, { "reverbSize", 1.0f }, { "reverbMix", 0.22f }, { "reverbPre", 31.0f }, { "reverbLow", 410.0f }, { "reverbHigh", 7390.0f }, { "c76Ratio", 0.0f }, { "c76In", 9.8f }, { "c76Out", 0.3f }, { "laPeak", 30.0f }, { "laGain", 24.5f }, { "eqLoMidFreq", 150.0f }, { "eqLoMidGain", 1.5f }, { "eqLoMidQ", 0.9f }, { "eqHiMidFreq", 1500.0f }, { "eqHiMidGain", -1.5f }, { "eqHiMidQ", 1.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.8f }, { "deessAmount", 55.0f }, { "deessFreq", 7000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "GOLDEN HOUR", { { "deessThr", -47.3f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -3.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.364f }, { "reverbSize", 0.7f }, { "reverbMix", 0.251f }, { "reverbPre", 15.0f }, { "reverbHigh", 9000.0f }, { "laPeak", 30.3f }, { "laGain", 24.6f }, { "c76Ratio", 0.0f }, { "c76In", 22.3f }, { "c76Out", 0.5f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.8f }, { "deessAmount", 50.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -2.3f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -2.0f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 1.0f }, { "reverbLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "STICK SEASON", { { "deessThr", -44.6f }, { "deessRange", 12.0f }, { "deessDet", 44.2f }, { "deessMode", 50.0f }, { "output", -2.0f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.586f }, { "reverbSize", 0.7f }, { "reverbMix", 0.118f }, { "reverbPre", 20.0f }, { "reverbLow", 250.0f }, { "reverbHigh", 8180.0f }, { "laPeak", 31.3f }, { "laGain", 23.8f }, { "c76Ratio", 0.0f }, { "c76In", 17.6f }, { "c76Out", 0.5f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.35f }, { "deessAmount", 45.0f }, { "deessFreq", 7000.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 141.0f }, { "eqLowQ", 1.2f }, { "eqLowGain", -1.5f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 283.0f }, { "eqLoMidQ", 1.2f }, { "eqLoMidGain", -1.0f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 566.0f }, { "eqMidQ", 1.2f }, { "eqMidGain", -1.0f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1131.0f }, { "eqHiMidQ", 1.2f }, { "eqHiMidGain", 3.0f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2263.0f }, { "eqPresQ", 1.2f }, { "eqPresGain", 4.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4525.0f }, { "eqX1Q", 1.2f }, { "eqX1Gain", -1.9f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 9051.0f }, { "eqX2Q", 1.2f }, { "eqX2Gain", 2.1f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.1f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f } } },
        { "QUAD", { { "deessThr", -44.9f }, { "deessRange", 18.0f }, { "deessDet", 72.9f }, { "deessMode", 50.0f }, { "output", -3.2f }, { "hpfOn", 1.0f }, { "hpfFreq", 200.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 1.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "stackVoices", 1.0f }, { "stackWidth", 100.0f }, { "stackMix", 40.0f }, { "stackDetune", 12.0f }, { "stackTime", 14.0f }, { "stackLow", 250.0f }, { "c76Ratio", 1.0f }, { "c76In", 25.4f }, { "c76Out", -0.6f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 1.6f }, { "pultHiBw", 0.0f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.3f }, { "eqLoMidFreq", 300.0f }, { "eqLoMidGain", -3.0f }, { "eqLoMidQ", 0.9f }, { "deessAmount", 70.0f }, { "deessFreq", 4800.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -1.5f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 23.4f }, { "laPeak", 28.1f } } },
        { "ADLIB GRAVE", { { "deessThr", -42.2f }, { "deessRange", 12.0f }, { "deessDet", 56.0f }, { "deessMode", 50.0f }, { "output", 0.7f }, { "hpfOn", 1.0f }, { "hpfFreq", 120.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 0.0f }, { "stackOn", 0.0f }, { "delayType", 2.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.25f }, { "delayMix", 0.12f }, { "delayDuck", 60.0f }, { "sfxPitch", 1.0f }, { "sfxPitchMix", 1.0f }, { "sfxPitchSemi", -12.0f }, { "c76Ratio", 1.0f }, { "c76In", 23.0f }, { "c76Out", -0.6f }, { "c76Atk", 0.08f }, { "c76Rel", 200.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.3f }, { "eqLoMidFreq", 300.0f }, { "eqLoMidGain", -2.0f }, { "eqLoMidQ", 0.9f }, { "deessAmount", 50.0f }, { "deessFreq", 6000.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.5f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 20.7f }, { "laPeak", 30.7f } } },
        { "ADLIB TELEFONO", { { "deessThr", -36.9f }, { "deessRange", 12.0f }, { "deessDet", 56.0f }, { "deessMode", 50.0f }, { "eqHighGain", -1.5f }, { "eqHighOn", 1.0f }, { "output", -11.9f }, { "hpfOn", 1.0f }, { "hpfFreq", 350.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 1.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 0.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 0.0f }, { "delayOn", 1.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "delayType", 3.0f }, { "delaySync", 1.0f }, { "delayDiv", 7.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.15f }, { "delayDuck", 55.0f }, { "lpfFreq", 4500.0f }, { "sfxRadio", 1.0f }, { "sfxRadioMix", 0.8f }, { "c76Ratio", 1.0f }, { "c76In", 15.2f }, { "c76Out", 0.2f }, { "deessAmount", 40.0f }, { "deessFreq", 6000.0f }, { "delayLow", 250.0f } } },
        { "ADLIB GRITO", { { "deessThr", -44.8f }, { "deessRange", 12.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -2.4f }, { "hpfOn", 1.0f }, { "hpfFreq", 160.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 1.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 0.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.324f }, { "reverbSize", 0.7f }, { "reverbMix", 0.16f }, { "reverbPre", 20.0f }, { "delayType", 0.0f }, { "delaySync", 1.0f }, { "delayDiv", 4.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.15f }, { "delayDuck", 60.0f }, { "delayDrive", 50.0f }, { "c76Ratio", 3.0f }, { "c76In", 8.2f }, { "c76Out", -0.1f }, { "c76Atk", 0.08f }, { "c76Rel", 150.0f }, { "sfxTape", 1.0f }, { "sfxTapeMix", 0.6f }, { "sfxRadio", 1.0f }, { "sfxRadioMix", 0.15f }, { "eqLoMidFreq", 350.0f }, { "eqLoMidGain", -2.5f }, { "eqLoMidQ", 0.9f }, { "eqPresFreq", 2500.0f }, { "eqPresGain", 2.0f }, { "eqPresQ", 1.0f }, { "deessAmount", 55.0f }, { "deessFreq", 6500.0f }, { "reverbLow", 250.0f }, { "delayLow", 250.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", 0.2f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "laGain", 24.6f }, { "laPeak", 24.6f } } },
        { "SUSURRO", { { "deessThr", -48.0f }, { "deessRange", 18.0f }, { "deessDet", 56.0f }, { "deessMode", 50.0f }, { "output", -2.3f }, { "hpfOn", 1.0f }, { "hpfFreq", 250.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 1.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "reverbType", 0.0f }, { "reverbDecay", 0.586f }, { "reverbSize", 0.7f }, { "reverbMix", 0.18f }, { "reverbPre", 30.0f }, { "reverbLow", 400.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 35.0f }, { "stackDetune", 8.0f }, { "stackTime", 20.0f }, { "stackLow", 300.0f }, { "laPeak", 33.8f }, { "laGain", 24.2f }, { "airMid", 30.0f }, { "airHigh", 45.0f }, { "eqLoMidFreq", 400.0f }, { "eqLoMidGain", -3.0f }, { "eqLoMidQ", 0.9f }, { "deessAmount", 80.0f }, { "deessFreq", 6000.0f }, { "deessHarsh", 40.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -1.5f }, { "eqHighQ", 0.7f }, { "c76Ratio", 0.0f }, { "c76Rel", 150.0f }, { "c76Atk", 0.08f }, { "c76In", 21.5f }, { "c76Out", 0.7f } } },
        { "DOBLES", { { "deessThr", -41.9f }, { "deessRange", 18.0f }, { "deessDet", 56.0f }, { "deessMode", 50.0f }, { "output", -1.6f }, { "hpfOn", 1.0f }, { "hpfFreq", 180.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "deessOn", 1.0f }, { "c76On", 1.0f }, { "laOn", 1.0f }, { "pultOn", 0.0f }, { "densOn", 0.0f }, { "vtOn", 0.0f }, { "busOn", 0.0f }, { "airOn", 1.0f }, { "delayOn", 0.0f }, { "reverbOn", 0.0f }, { "sfxOn", 1.0f }, { "sfxDry", 1.0f }, { "stackOn", 1.0f }, { "stackVoices", 0.0f }, { "stackWidth", 100.0f }, { "stackMix", 35.0f }, { "stackDetune", 8.0f }, { "stackTime", 18.0f }, { "stackLow", 250.0f }, { "c76Ratio", 0.0f }, { "c76In", 22.3f }, { "c76Out", 0.5f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.5f }, { "eqLoMidFreq", 300.0f }, { "eqLoMidGain", -2.5f }, { "eqLoMidQ", 0.9f }, { "deessAmount", 65.0f }, { "deessFreq", 6000.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 8000.0f }, { "eqHighGain", -0.8f }, { "eqHighQ", 0.7f }, { "airMid", 15.0f }, { "airHigh", 20.0f }, { "c76Atk", 0.08f }, { "laGain", 20.7f }, { "laPeak", 30.9f } } },
        { "ROLO2", { { "deessThr", -48.0f }, { "deessDet", 49.9f }, { "deessMode", 50.0f }, { "output", -1.3f }, { "hpfOn", 1.0f }, { "hpfFreq", 115.0f }, { "hpfSlope", 1.0f }, { "lpfOn", 0.0f }, { "gateBypass", 1.0f }, { "c76On", 1.0f }, { "c76Ratio", 1.0f }, { "c76Atk", 0.02f }, { "c76Rel", 120.0f }, { "c76In", 27.7f }, { "c76Out", -0.7f }, { "nyOn", 0.0f }, { "laOn", 1.0f }, { "laMode", 0.0f }, { "laPeak", 30.1f }, { "laGain", 20.3f }, { "deessOn", 1.0f }, { "deessAmount", 65.0f }, { "deessFreq", 6500.0f }, { "deessRange", 12.0f }, { "pultOn", 0.0f }, { "busOn", 0.0f }, { "vmOn", 0.0f }, { "resoOn", 0.0f }, { "preOn", 0.0f }, { "densOn", 1.0f }, { "vtOn", 1.0f }, { "vtTube", 1.0f }, { "vtIn", 2.0f }, { "vtHiBoost", 0.0f }, { "vtHiCut", 0.0f }, { "vtMid", 0.0f }, { "vtLoBoost", 0.0f }, { "airOn", 1.0f }, { "airMid", 20.0f }, { "airHigh", 40.0f }, { "sfxOn", 0.0f }, { "stackOn", 0.0f }, { "reverbOn", 0.0f }, { "delayOn", 0.0f }, { "eqLowOn", 1.0f }, { "eqLowType", 0.0f }, { "eqLowFreq", 127.0f }, { "eqLowQ", 1.4f }, { "eqLowGain", -12.0f }, { "eqLoMidOn", 1.0f }, { "eqLoMidType", 0.0f }, { "eqLoMidFreq", 230.0f }, { "eqLoMidQ", 1.4f }, { "eqLoMidGain", -6.6f }, { "eqMidOn", 1.0f }, { "eqMidType", 0.0f }, { "eqMidFreq", 650.0f }, { "eqMidQ", 0.9f }, { "eqMidGain", -1.5f }, { "eqHiMidOn", 1.0f }, { "eqHiMidType", 0.0f }, { "eqHiMidFreq", 1300.0f }, { "eqHiMidQ", 0.9f }, { "eqHiMidGain", 1.8f }, { "eqPresOn", 1.0f }, { "eqPresType", 0.0f }, { "eqPresFreq", 2600.0f }, { "eqPresQ", 1.0f }, { "eqPresGain", 3.5f }, { "eqX1On", 1.0f }, { "eqX1Type", 0.0f }, { "eqX1Freq", 4500.0f }, { "eqX1Q", 1.0f }, { "eqX1Gain", 2.5f }, { "eqX2On", 1.0f }, { "eqX2Type", 0.0f }, { "eqX2Freq", 7500.0f }, { "eqX2Q", 0.9f }, { "eqX2Gain", 12.0f }, { "eqHighOn", 1.0f }, { "eqHighType", 2.0f }, { "eqHighFreq", 11000.0f }, { "eqHighQ", 0.7f }, { "eqHighGain", 5.9f }, { "densAmt", 25.0f } } }
    };
    return presets;
}

juce::File OhRightVoxAudioProcessor::presetFolder() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    dir = dir.getChildFile("Application Support");
   #endif
    return dir.getChildFile("OhRightVox").getChildFile("Presets");
}

juce::StringArray OhRightVoxAudioProcessor::getUserPresetNames() const
{
    juce::StringArray names;
    for (auto& f : presetFolder().findChildFiles(juce::File::findFiles, false, "*.orvpreset"))
        names.add(f.getFileNameWithoutExtension());
    names.sort(true);
    return names;
}

juce::String OhRightVoxAudioProcessor::getPresetName() const
{
    return parameters.state.getProperty("presetName").toString();
}

void OhRightVoxAudioProcessor::setPresetName(const juce::String& name)
{
    parameters.state.setProperty("presetName", name, nullptr);
}

juce::StringArray OhRightVoxAudioProcessor::getFavorites() const
{
    juce::StringArray f;
    f.addLines(presetFolder().getParentDirectory().getChildFile("favoritos.txt").loadFileAsString());
    f.trim(); f.removeEmptyStrings(); f.removeDuplicates(false);
    return f;
}

void OhRightVoxAudioProcessor::toggleFavorite(const juce::String& name)
{
    if (name.isEmpty()) return;
    auto f = getFavorites();
    if (f.contains(name)) f.removeString(name); else f.add(name);
    auto file = presetFolder().getParentDirectory().getChildFile("favoritos.txt");
    file.getParentDirectory().createDirectory();
    file.replaceWithText(f.joinIntoString("\n"));
}

void OhRightVoxAudioProcessor::switchAB(int to)
{
    to = juce::jlimit(0, 1, to);
    if (to == abCur) return;
    abSlot[abCur] = fullState().createCopy();
    if (abSlot[to].isValid()) { const auto keep = matchSnapshot(); applyFullState(abSlot[to].createCopy()); restoreMatch(keep); }   // la primera vez, B arranca igual que A
    abCur = to;
}

bool OhRightVoxAudioProcessor::saveUserPreset(const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName(name.trim());
    if (clean.isEmpty()) return false;
    auto dir = presetFolder();
    if (! dir.createDirectory().wasOk()) return false;
    setPresetName(clean);
    auto state = fullState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    return xml != nullptr && xml->writeTo(dir.getChildFile(clean + ".orvpreset"));
}

bool OhRightVoxAudioProcessor::loadUserPreset(const juce::String& name)
{
    auto file = presetFolder().getChildFile(name + ".orvpreset");
    std::unique_ptr<juce::XmlElement> xml(juce::XmlDocument::parse(file));
    if (xml == nullptr || ! xml->hasTagName(parameters.state.getType())) return false;
    const auto keep = matchSnapshot();
    applyFullState(juce::ValueTree::fromXml(*xml));
    restoreMatch(keep);   // MI VOZ es de tu micrófono, no del preset
    setPresetName(name);
    return true;
}

bool OhRightVoxAudioProcessor::deleteUserPreset(const juce::String& name)
{
    return presetFolder().getChildFile(name + ".orvpreset").deleteFile();
}

void OhRightVoxAudioProcessor::loadFactoryPreset(int index)
{
    const auto& list = factoryPresets();
    if (index < 0 || index >= (int) list.size()) return;
    for (auto* prm : getParameters())
        if (auto* ap = dynamic_cast<juce::AudioProcessorParameterWithID*>(prm); ap == nullptr || ! isMatchParam(ap->paramID))
            prm->setValueNotifyingHost(prm->getDefaultValue());   // MI VOZ no se toca al cambiar de preset
    for (auto& kv : list[(size_t) index].values)
        if (auto* prm = parameters.getParameter(kv.first))
            prm->setValueNotifyingHost(prm->convertTo0to1(kv.second));
    setChain({});
    setPresetName(list[(size_t) index].name);
}

juce::AudioProcessorEditor* OhRightVoxAudioProcessor::createEditor()
{
    return new OhRightVoxAudioProcessorEditor(*this);
}

void OhRightVoxAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = fullState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void OhRightVoxAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(parameters.state.getType()))
    {
        applyFullState(juce::ValueTree::fromXml(*xml));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OhRightVoxAudioProcessor();
}
