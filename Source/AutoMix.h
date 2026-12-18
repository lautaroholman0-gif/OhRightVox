#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <map>
#include <functional>

// AUTO MIX: analiza la voz (≈10 s), la pasa por una copia interna de la cadena y ajusta los
// parámetros hasta acercarse al sonido objetivo. No es una red neuronal: son reglas de mezcla
// más un lazo de medición ("analizar → probar → corregir") con el motor real del plugin.
namespace orv { namespace am {

constexpr int kBands = 10;
inline const float* bandEdges() { static const float e[kBands + 1] = { 40, 80, 160, 320, 640, 1200, 2400, 4000, 6500, 10000, 16000 }; return e; }

// perfil objetivo (dB de cada banda respecto de 640–2400 Hz), medido sobre la cadena real del usuario
inline const float* targetProfile(int style)
{
    static const float t[2][kBands] = {
        { -24.4f, -14.4f, 14.9f, 6.0f, 3.5f, -3.8f, -13.7f, -16.1f, -12.0f, -21.1f },   // ENZOCEROBULTO (cadena nueva)
        { -26.4f, -10.1f, 10.2f, 8.3f, 3.4f, -3.5f, -13.8f, -19.9f, -19.9f, -26.3f } }; // LITHE
    return t[juce::jlimit(0, 1, style)];
}

struct Analysis
{
    bool valid = false;
    float peakDb = -100.0f, rmsDb = -100.0f, crestDb = 0.0f, voicedFrac = 0.0f, sibDb = 0.0f, sibTop = 0.0f, sibFreq = 6500.0f;
    float prof[kBands] {};
    float ring[72] {};      // espectro para el dibujo (0..1)
};

inline Analysis analyse(const float* x, int n, double sr)
{
    Analysis a;
    const int F = 4096, hop = 2048;
    if (n < F * 3) return a;
    float pk = 0.0f;
    for (int i = 0; i < n; ++i) pk = juce::jmax(pk, std::abs(x[i]));
    a.peakDb = juce::Decibels::gainToDecibels(pk, -100.0f);

    juce::dsp::FFT fft(12);
    std::vector<float> win((size_t) F), buf((size_t) F * 2);
    for (int i = 0; i < F; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float) i / (float) F);
    const int nf = (n - F) / hop + 1;
    std::vector<float> r((size_t) nf);
    double mx = -200.0;
    for (int f = 0; f < nf; ++f)
    {
        double s = 0.0;
        for (int i = 0; i < F; ++i) { const float v = x[f * hop + i]; s += (double) v * v; }
        r[(size_t) f] = juce::Decibels::gainToDecibels((float) std::sqrt(s / F), -120.0f);
        mx = juce::jmax(mx, (double) r[(size_t) f]);
    }
    const int nb = F / 2 + 1;
    std::vector<double> pw((size_t) nb, 0.0), pwSib((size_t) nb, 0.0);
    std::vector<std::pair<float, int>> sibFrames;   // (diferencia sibilante-medios en dB, frame)
    std::vector<std::vector<float>> mags;           // magnitudes de los frames con voz (para el segundo pase de sibilancia)
    const float binHz = (float) sr / (float) F;
    auto binOf = [&](float hz) { return juce::jlimit(1, nb - 1, (int) (hz / binHz)); };
    auto meanPw = [&](const std::vector<double>& p, float lo, float hi, double div)
    {
        const int b0 = binOf(lo), b1 = juce::jmax(b0 + 1, binOf(hi));
        double s = 0.0; for (int k = b0; k < b1; ++k) s += p[(size_t) k];
        return s / (double) (b1 - b0) / div;
    };
    int nv = 0; double msq = 0.0;
    for (int f = 0; f < nf; ++f)
    {
        if (! (r[(size_t) f] > mx - 30.0 && r[(size_t) f] > -60.0)) continue;
        std::fill(buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < F; ++i) buf[(size_t) i] = x[f * hop + i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform(buf.data());
        std::vector<float> m2((size_t) nb);
        for (int k = 0; k < nb; ++k) { const double p = (double) buf[(size_t) k] * buf[(size_t) k]; pw[(size_t) k] += p; m2[(size_t) k] = (float) p; }
        std::vector<double> one(m2.begin(), m2.end());
        const double es = meanPw(one, 5000.0f, 9000.0f, 1.0), em = meanPw(one, 1000.0f, 3000.0f, 1.0);
        sibFrames.push_back({ (float) (10.0 * std::log10((es + 1e-20) / (em + 1e-20))), (int) mags.size() });
        mags.push_back(std::move(m2));
        msq += std::pow(10.0, r[(size_t) f] / 10.0);
        ++nv;
    }
    if (nv < 4) return a;
    a.valid = true;
    a.voicedFrac = (float) nv / (float) nf;
    a.rmsDb = (float) (10.0 * std::log10(msq / nv + 1e-20)) ;
    a.crestDb = a.peakDb - a.rmsDb;
    const double ref = meanPw(pw, 640.0f, 2400.0f, nv);
    const float* E = bandEdges();
    for (int b = 0; b < kBands; ++b)
        a.prof[b] = (float) (10.0 * std::log10(meanPw(pw, E[b], E[b + 1], nv) + 1e-20) - 10.0 * std::log10(ref + 1e-20));
    // sibilancia: cuánto sobresalen los frames más sibilantes respecto de la mediana
    std::sort(sibFrames.begin(), sibFrames.end(), [](auto& p, auto& q) { return p.first < q.first; });
    const float med = sibFrames[sibFrames.size() / 2].first;
    const size_t top = std::max<size_t>(1, sibFrames.size() / 10);
    float topMean = 0.0f;
    for (size_t i = sibFrames.size() - top; i < sibFrames.size(); ++i)
    {
        topMean += sibFrames[i].first;
        const auto& m2 = mags[(size_t) sibFrames[i].second];
        for (int k = 0; k < nb; ++k) pwSib[(size_t) k] += m2[(size_t) k];
    }
    a.sibTop = topMean / (float) top;      // nivel de la "s" respecto de los medios (dB)
    a.sibDb = a.sibTop - med;
    {   // frecuencia donde está la "s" (pico suavizado entre 4 y 11 kHz)
        float best = -1.0f; int bk = binOf(6500.0f);
        for (int k = binOf(4000.0f); k < binOf(11000.0f); ++k)
        {
            const float v = (float) (pwSib[(size_t) k - 1] + pwSib[(size_t) k] + pwSib[(size_t) k + 1]);
            if (v > best) { best = v; bk = k; }
        }
        a.sibFreq = juce::jlimit(4500.0f, 9500.0f, (float) bk * binHz);
    }
    for (int i = 0; i < 72; ++i)
    {
        const float lo = 60.0f * std::pow(14000.0f / 60.0f, (float) i / 72.0f), hi = 60.0f * std::pow(14000.0f / 60.0f, (float) (i + 1) / 72.0f);
        const double d = 10.0 * std::log10(meanPw(pw, lo, hi, nv) + 1e-20) - 10.0 * std::log10(ref + 1e-20);
        a.ring[i] = juce::jlimit(0.0f, 1.0f, ((float) d + 38.0f) / 46.0f);
    }
    return a;
}

//==============================================================================
inline void setP(OhRightVoxAudioProcessor& p, const char* id, float v)
{
    if (auto* q = p.parameters.getParameter(id)) q->setValueNotifyingHost(q->convertTo0to1(v));
}
inline float getP(OhRightVoxAudioProcessor& p, const char* id)
{
    return p.parameters.getRawParameterValue(id)->load();
}

struct Rendered { std::vector<float> out; float gr76 = 0.0f, grLA = 0.0f; };

// pasa la captura por la copia interna de la cadena (bloques de 512)
inline Rendered render(OhRightVoxAudioProcessor& p, const std::vector<float>& in, float voicedThrDb)
{
    Rendered r;
    juce::AudioBuffer<float> b(2, 512);
    juce::MidiBuffer m;
    const int nBlocks = (int) in.size() / 512;
    r.out.reserve((size_t) nBlocks * 512);
    p.gr1176.store(0.0f); p.grLA2A.store(0.0f);
    double s76 = 0.0, sLA = 0.0; int cnt = 0;
    for (int k = 0; k < nBlocks; ++k)
    {
        double e = 0.0;
        for (int i = 0; i < 512; ++i) { const float v = in[(size_t) (k * 512 + i)]; b.setSample(0, i, v); b.setSample(1, i, v); e += (double) v * v; }
        const float lvl = juce::Decibels::gainToDecibels((float) std::sqrt(e / 512.0), -120.0f);
        p.processBlock(b, m);
        const float g76 = p.gr1176.exchange(0.0f), gLA = p.grLA2A.exchange(0.0f);
        if (lvl > voicedThrDb) { s76 += g76; sLA += gLA; ++cnt; }
        for (int i = 0; i < 512; ++i) r.out.push_back(0.5f * (b.getSample(0, i) + b.getSample(1, i)));
    }
    if (cnt > 0) { r.gr76 = (float) (s76 / cnt); r.grLA = (float) (sLA / cnt); }
    return r;
}

struct Row { juce::String name, value; };

struct Result
{
    bool ok = false;
    Analysis before, after;
    std::map<juce::String, float> values;   // todos los parámetros resultantes
    std::vector<Row> rows;
    float score = 0.0f;
    float clipGainDb = 0.0f;
    juce::String clipHint;
    float gr76 = 0.0f, grLA = 0.0f;
};

inline juce::String U(const char* t) { return juce::String::fromUTF8(t); }
inline juce::String U8(const char* t) { return juce::String::fromUTF8(t); }
inline juce::String sgn(float v, int d = 1) { return (v >= 0 ? "+" : "") + juce::String(v, d); }

// style: 0 = ENZOCEROBULTO, 1 = LITHE · intensity: 0 = NATURAL, 1 = BALANCE, 2 = PEGADA
inline Result run(const std::vector<float>& cap, double sr, float currentInGain, int style, int intensity,
                  const std::function<void(float)>& progress = nullptr)
{
    Result res;
    res.before = analyse(cap.data(), (int) cap.size(), sr);
    if (! res.before.valid) return res;
    auto tick = [&](float f) { if (progress) progress(f); };
    tick(0.05f);

    auto sp = std::make_unique<OhRightVoxAudioProcessor>();
    sp->prepareToPlay(sr, 512);
    const char* baseName = style == 0 ? "Chain Nueva (AGUA)" : "LITH";
    {
        const auto& fl = OhRightVoxAudioProcessor::factoryPresets();
        for (int i = 0; i < (int) fl.size(); ++i) if (juce::String(fl[(size_t) i].name) == baseName) { sp->loadFactoryPreset(i); break; }
    }
    auto& p = *sp;
    const float baseOut = getP(p, "output");

    // 1) nivel de entrada: la voz tiene que llegar con picos entre -18 y -6 dB (ideal -12)
    float delta = 0.0f;
    if (res.before.peakDb > -6.0f || res.before.peakDb < -18.0f) delta = juce::jlimit(-24.0f, 24.0f, -12.0f - res.before.peakDb);
    res.clipGainDb = delta;
    setP(p, "inGain", juce::jlimit(-24.0f, 24.0f, delta));
    // para medir: sin delay/reverb
    setP(p, "delayOn", 0.0f); setP(p, "reverbOn", 0.0f);
    const float vthr = res.before.rmsDb - 10.0f;   // umbral de "hay voz" por bloque (se mide sobre la captura, antes del delta)
    const float* T = targetProfile(style);
    const float lim = intensity == 0 ? 2.5f : (intensity == 1 ? 4.0f : 5.5f);
    const float baseLoMid = getP(p, "eqLoMidGain"), baseHigh = getP(p, "eqHighGain");
    float gLoMid = 0.0f, gX1 = 0.0f, gX2 = 0.0f, gHi = 0.0f;
    setP(p, "eqX1Freq", 3300.0f); setP(p, "eqX1Q", 1.1f); setP(p, "eqX1Type", 0.0f); setP(p, "eqX1On", 1.0f); setP(p, "eqX1Gain", 0.0f);
    setP(p, "eqX2Freq", 5400.0f); setP(p, "eqX2Q", 1.5f); setP(p, "eqX2Type", 0.0f); setP(p, "eqX2On", 1.0f); setP(p, "eqX2Gain", 0.0f);
    // compresores en la medición: arrancan como el preset

    // 2) lazo de EQ: medir → corregir (3 vueltas)
    Analysis cur;
    for (int it = 0; it < 3; ++it)
    {
        auto rr = render(p, cap, vthr);
        cur = analyse(rr.out.data(), (int) rr.out.size(), sr);
        if (! cur.valid) return res;
        float err[kBands];
        for (int b = 0; b < kBands; ++b) err[b] = T[b] - cur.prof[b];
        auto cl = [](float v, float a) { return juce::jlimit(-a, a, v); };
        gLoMid = cl(gLoMid + cl(0.6f * 0.5f * (err[2] + err[3]), 3.0f), juce::jmin(lim, 3.0f));
        gX1    = cl(gX1 + cl(0.8f * err[6], 3.0f), lim);
        gX2    = cl(gX2 + cl(0.7f * 0.5f * (err[7] + err[8]), 3.0f), lim);
        gHi    = cl(gHi + cl(0.7f * err[9], 3.0f), lim);
        setP(p, "eqLoMidGain", baseLoMid + gLoMid);
        setP(p, "eqX1Gain", gX1);
        setP(p, "eqX2Gain", gX2);
        setP(p, "eqHighGain", juce::jlimit(-18.0f, 18.0f, baseHigh + gHi));
        tick(0.1f + 0.2f * (float) (it + 1) / 3.0f);
    }
    // grave: si sobra por debajo de 160 Hz, el corte sube
    {
        auto rr = render(p, cap, vthr);
        cur = analyse(rr.out.data(), (int) rr.out.size(), sr);
        const float over = juce::jmax(cur.prof[0] - T[0], cur.prof[1] - T[1]);
        const float baseHpf = getP(p, "hpfFreq");
        float hpf = baseHpf;
        if (over > 4.0f) hpf = juce::jmax(baseHpf, 100.0f); else if (over > 2.0f) hpf = juce::jmax(baseHpf, 80.0f);
        setP(p, "hpfOn", 1.0f); setP(p, "hpfFreq", hpf);
    }
    tick(0.4f);

    // 3) de-esser según la sibilancia medida
    {
        const float k = intensity == 0 ? 0.8f : (intensity == 1 ? 1.0f : 1.25f);
        const float amount = juce::jlimit(5.0f, 60.0f, (14.6f + (res.before.sibTop - 5.0f) * 4.0f) * k);
        const float fq = juce::jlimit(5000.0f, 8500.0f, res.before.sibFreq);
        setP(p, "deessOn", 1.0f); setP(p, "deessAmount", amount); setP(p, "deessFreq", fq);
        // v0.9.2: de-esser estilo Sibilance (mismo criterio que la conversión de sesiones viejas)
        setP(p, "deessThr", juce::jlimit(-48.0f, 0.0f, 84.744f - 0.20972f * amount - 13.5075f * std::log(fq)));
        setP(p, "deessDet", juce::jlimit(0.0f, 100.0f, 100.0f - 50.0f * std::log(0.74f * fq / 2488.35f) / std::log(4801.32f / 2488.35f)));
        setP(p, "deessMode", 50.0f);
    }
    // 4) compresores: llevar la reducción media a la meta (bisección sobre la entrada)
    const float tgt76 = intensity == 0 ? 2.0f : (intensity == 1 ? 3.0f : 4.5f);
    const float tgtLA = intensity == 0 ? 1.5f : (intensity == 1 ? 2.5f : 3.5f);
    setP(p, "c76On", 1.0f); setP(p, "laOn", 1.0f);
    {
        float lo = 0.0f, hi = 95.0f;   // FET-76 v0.8: escala real del equipo (con voces fuertes alcanza con poco INPUT)
        setP(p, "laOn", 0.0f);
        for (int it = 0; it < 6; ++it)
        {
            const float mid = 0.5f * (lo + hi);
            setP(p, "c76In", mid);
            const auto rr = render(p, cap, vthr);
            if (rr.gr76 < tgt76) lo = mid; else hi = mid;
            tick(0.4f + 0.2f * (float) (it + 1) / 6.0f);
        }
        setP(p, "c76In", 0.5f * (lo + hi));
        setP(p, "laOn", 1.0f);
        lo = 5.0f; hi = 95.0f;
        for (int it = 0; it < 6; ++it)
        {
            const float mid = 0.5f * (lo + hi);
            setP(p, "laPeak", mid);
            const auto rr = render(p, cap, vthr);
            if (rr.grLA < tgtLA) lo = mid; else hi = mid;
            tick(0.6f + 0.2f * (float) (it + 1) / 6.0f);
        }
        setP(p, "laPeak", 0.5f * (lo + hi));
    }
    // 5) delay / reverb como en tu criterio: filtrados (400 Hz / 9 kHz) y con ducking desde la voz
    setP(p, "delayLow", 400.0f); setP(p, "delayHigh", 9000.0f); setP(p, "reverbLow", 400.0f); setP(p, "reverbHigh", 9000.0f);
    setP(p, "delayDuck", 35.0f); setP(p, "reverbDuck", 35.0f);
    // 6) medición final y nivel de salida (pico ≈ -6 dB)
    Rendered fin = render(p, cap, vthr);
    res.after = analyse(fin.out.data(), (int) fin.out.size(), sr);
    res.gr76 = fin.gr76; res.grLA = fin.grLA;
    {
        const float outTrim = juce::jlimit(-6.0f, 6.0f, -6.0f - res.after.peakDb);
        setP(p, "output", juce::jlimit(-18.0f, 12.0f, baseOut + outTrim));
    }
    {   // puntaje: qué tan cerca quedó del perfil objetivo
        double s = 0.0; int n = 0;
        for (int b = 2; b < kBands; ++b) { const double d = T[b] - res.after.prof[b]; s += d * d; ++n; }
        const float rmsErr = (float) std::sqrt(s / n);
        res.score = juce::jlimit(0.0f, 100.0f, 100.0f - 7.0f * rmsErr);
    }
    tick(0.95f);

    // resultado: todos los parámetros (salvo bypass y HQ, que siguen como estaban); el INPUT es relativo a lo que ya tenía el plugin
    for (auto* prm : p.getParameters())
        if (auto* ap = dynamic_cast<juce::AudioProcessorParameterWithID*>(prm))
        {
            if (ap->paramID == "bypass" || ap->paramID == "hq") continue;
            res.values[ap->paramID] = p.parameters.getRawParameterValue(ap->paramID)->load();
        }
    res.values["inGain"] = juce::jlimit(-24.0f, 24.0f, currentInGain + delta);

    auto g = [&](const char* id) { return getP(p, id); };
    res.rows.push_back({ "HPF", juce::String(juce::roundToInt(g("hpfFreq"))) + U(" Hz  ·  ") + juce::String(juce::roundToInt(g("hpfSlope")) == 0 ? 12 : juce::roundToInt(g("hpfSlope")) == 1 ? 24 : 48) + " dB/oct" });
    res.rows.push_back({ U("EQ · cuerpo"),   sgn(gLoMid) + " dB @ " + juce::String(juce::roundToInt(g("eqLoMidFreq"))) + " Hz" });
    res.rows.push_back({ U("EQ · presencia"), sgn(g("eqX1Gain")) + " dB @ 3.3 kHz" });
    res.rows.push_back({ U("EQ · zona áspera"), sgn(g("eqX2Gain")) + " dB @ 5.4 kHz" });
    res.rows.push_back({ U("EQ · aire"), sgn(gHi) + " dB shelf" });
    res.rows.push_back({ "DE-ESSER", juce::String(g("deessThr"), 1) + U(" dB  ·  DETECTION ") + juce::String(juce::roundToInt(g("deessDet"))) });
    res.rows.push_back({ "FET-76", U("reducción ~") + juce::String(res.gr76, 1) + " dB" });
    res.rows.push_back({ "OPTO-2A", U("reducción ~") + juce::String(res.grLA, 1) + " dB" });
    res.rows.push_back({ "DELAY / REVERB", U("400 Hz – 9 kHz · duck 35 %") });
    res.rows.push_back({ "ENTRADA", "pico " + juce::String(res.before.peakDb, 1) + " dB" + (delta == 0.0f ? U("  ·  zona ideal") : U("  ·  INPUT ") + sgn(delta) + " dB") });
    if (delta != 0.0f)
        res.clipHint = U("Mejor: clip gain ") + sgn(delta) + U(" dB en Ableton y dejá INPUT en 0 (el pico ideal está entre -18 y -6 dB).");
    else
        res.clipHint = U("El nivel de entrada ya está en la zona ideal (pico entre -18 y -6 dB).");
    res.ok = true;
    return res;
}

//==============================================================================
// AJUSTAR A MI VOZ: compara el balance de tu voz (con tu micrófono y tu sala) contra el de las voces con las que
// se calibraron todos los presets y corrige la diferencia con un EQ de entrada + nivel. No toca el preset:
// sirve para cualquier preset, y se mantiene al cambiar de preset.
// referencia: voz cruda grabada con Sony C-800G (toma que el usuario eligió como "perfectamente grabada")
inline const float* refProfile() { static const float r[kBands] = { -10.9f, -22.0f, 4.5f, 5.6f, 2.6f, -2.1f, -10.0f, -12.5f, -14.0f, -22.1f }; return r; }
constexpr float kRefRms = -18.4f;

inline void applyMatchEq(std::vector<float>& x, double sr, const float* G, float trimDb)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    juce::dsp::IIR::Filter<float> f[kBands];
    for (int b = 0; b < kBands; ++b) f[b].coefficients = orvdsp::matchCoeffs(sr, b, G[b]);
    const float t = juce::Decibels::decibelsToGain(trimDb);
    for (auto& v : x) { float y = v * t; for (auto& q : f) y = q.processSample(y); v = y; }
    juce::ignoreUnused(sizeof(C));
}

inline Result runMatch(const std::vector<float>& cap, double sr, float strength, const std::function<void(float)>& progress = nullptr,
                       const float* refOverride = nullptr, float refRms = kRefRms)
{
    Result res;
    res.before = analyse(cap.data(), (int) cap.size(), sr);
    if (! res.before.valid) return res;
    auto tick = [&](float f) { if (progress) progress(f); };
    const float* R = refOverride != nullptr ? refOverride : refProfile();
    const float* U = res.before.prof;
    // las diferencias se centran en su mediana (bandas 160 Hz–10 kHz): así no importa que la referencia
    // del perfil (640 Hz–2.4 kHz) también se mueva cuando la corrección toca esa zona
    auto centred = [](float* d)
    {
        float t[7]; for (int b = 2; b <= 8; ++b) t[b - 2] = d[b];
        std::sort(t, t + 7); const float med = t[3];
        for (int b = 0; b < kBands; ++b) d[b] -= med;
    };
    // 1) corrección deseada por banda
    float D[kBands], raw[kBands];
    for (int b = 0; b < kBands; ++b) raw[b] = R[b] - U[b];
    centred(raw);
    for (int b = 0; b < kBands; ++b)
    {
        const float diff = raw[b];
        if (b <= 1) D[b] = diff < -6.0f ? juce::jmax(-6.0f, (diff + 6.0f) * 0.6f) : 0.0f;   // graves: solo se saca el retumbe de más
        else if (b == 2) D[b] = juce::jlimit(-4.0f, 3.0f, diff);                              // cuerpo / efecto de proximidad
        else if (b == 9) D[b] = juce::jlimit(-5.0f, 4.0f, diff);
        else D[b] = juce::jlimit(-5.0f, 5.0f, diff);                                            // corrección moderada: no deforma la voz
    }
    float Ds[kBands];
    for (int b = 0; b < kBands; ++b)
        Ds[b] = (b == 0 || b == kBands - 1) ? D[b] : 0.2f * D[b - 1] + 0.6f * D[b] + 0.2f * D[b + 1];
    for (auto& v : Ds) v *= strength;
    // 2) ganancias del EQ: medir el resultado sobre tu voz y corregir (4 vueltas)
    float G[kBands]; for (int b = 0; b < kBands; ++b) G[b] = Ds[b];
    float target[kBands]; for (int b = 0; b < kBands; ++b) target[b] = U[b] + Ds[b];
    Analysis cur;
    for (int it = 0; it < 4; ++it)
    {
        std::vector<float> y = cap; applyMatchEq(y, sr, G, 0.0f);
        cur = analyse(y.data(), (int) y.size(), sr);
        if (! cur.valid) return res;
        float e[kBands]; for (int b = 0; b < kBands; ++b) e[b] = target[b] - cur.prof[b];
        centred(e);
        for (int b = 0; b < kBands; ++b) G[b] = juce::jlimit(-12.0f, 12.0f, G[b] + 0.8f * e[b]);
        tick(0.2f + 0.15f * (float) it);
    }
    // 3) nivel: que tu voz llegue a la cadena como las voces de calibración (así los compresores trabajan como en el preset)
    std::vector<float> y = cap; applyMatchEq(y, sr, G, 0.0f);
    const auto a1 = analyse(y.data(), (int) y.size(), sr);
    const float trim = juce::jlimit(-24.0f, 24.0f, refRms - a1.rmsDb);
    applyMatchEq(y = cap, sr, G, trim);
    res.after = analyse(y.data(), (int) y.size(), sr);
    tick(0.9f);
    res.values["matchOn"] = 1.0f;
    res.values["matchTrim"] = trim;
    for (int b = 0; b < kBands; ++b) res.values["mG" + juce::String(b)] = std::round(G[b] * 10.0f) / 10.0f;
    {
        double s = 0.0; int n = 0;
        for (int b = 2; b < kBands; ++b) { const double d = R[b] - res.after.prof[b]; s += d * d; ++n; }
        res.score = juce::jlimit(0.0f, 100.0f, 100.0f - 7.0f * (float) std::sqrt(s / n));
    }
    // filas para la pantalla
    static const char* nm[kBands] = { "GRAVE PROFUNDO", "GRAVE", "CUERPO", "MEDIOS GRAVES", "MEDIOS", "MEDIOS ALTOS", "PRESENCIA", "BRILLO", "ESES / AIRE", "AIRE" };
    static const char* hz[kBands] = { "40-80 Hz", "80-160 Hz", "160-320 Hz", "320-640 Hz", "640 Hz-1.2k", "1.2-2.4 kHz", "2.4-4 kHz", "4-6.5 kHz", "6.5-10 kHz", "10-16 kHz" };
    res.rows.push_back({ "NIVEL", sgn(trim) + " dB  " + U8("(tu voz llega a ") + juce::String(res.before.rmsDb, 1) + " dB RMS)" });
    for (int b = 0; b < kBands; ++b)
        if (std::abs(G[b]) >= 0.5f) res.rows.push_back({ U8(nm[b]), sgn(G[b]) + " dB  " + hz[b] });
    if (res.rows.size() == 1) res.rows.push_back({ "EQ", U8("tu voz ya tiene el balance de los presets") });
    res.clipHint = U8("Se mantiene al cambiar de preset. A/B para comparar con y sin ajuste.");
    res.ok = true;
    tick(1.0f);
    return res;
}

}} // namespace orv::am
