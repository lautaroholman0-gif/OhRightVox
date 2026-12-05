#pragma once
#include <array>
#include <atomic>
#include <JuceHeader.h>
#include "License.h"

// Filtros compartidos entre el procesador y los gráficos (así lo que se dibuja es lo que suena)
namespace orvdsp
{
    using C = juce::dsp::IIR::Coefficients<float>;


    // Reverb tipo FDN v2: 16 líneas + matriz Hadamard + difusores dentro del lazo (cola muy densa, sin "metal"),
    // modulación lenta por línea (chorus en la cola, estilo plate/hall de estudio) y decaimiento en dos bandas:
    // los graves pueden durar menos que los agudos (BASS MULT) para que la cola no embarre la voz.
    struct Fdn
    {
        static constexpr int N = 16;
        static constexpr int AP = 4;
        double sr = 44100.0;
        std::vector<float> line[N], lap[N];
        int wr[N] {}, lapW[N] {}, lapLen[N] {};
        float lenSm[N] {}, lenTg[N] {}, lp[N] {}, lo[N] {}, ph[N] {}, phInc[N] {}, gHi[N] {}, gLo[N] {};
        std::vector<float> ap[2][AP];
        int apW[2][AP] {}, apLen[2][AP] {};
        float dampA = 0.3f, loA = 0.03f, modDepth = 0.0f, apG = 0.6f, lapG = 0.5f;
        static constexpr float baseMs[N] = { 23.1f, 26.9f, 29.7f, 33.1f, 37.1f, 41.1f, 43.7f, 47.9f,
                                             53.1f, 57.7f, 61.3f, 67.7f, 71.3f, 77.9f, 83.3f, 89.9f };
        static constexpr int apBase[AP] = { 142, 107, 379, 277 };
        static constexpr float lapMs[N] = { 3.1f, 4.3f, 5.3f, 3.7f, 6.1f, 4.7f, 5.9f, 3.3f, 6.7f, 4.1f, 5.1f, 7.3f, 3.9f, 6.3f, 4.9f, 5.7f };

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            const float m = (float) (sr * 0.001);
            for (int i = 0; i < N; ++i)
            {
                line[i].assign ((size_t) (baseMs[i] * 2.4f * m + 64.0f), 0.0f);
                lapLen[i] = juce::jmax (2, (int) (lapMs[i] * m));
                lap[i].assign ((size_t) lapLen[i] + 1, 0.0f);
                wr[i] = 0; lapW[i] = 0; lp[i] = 0.0f; lo[i] = 0.0f;
                ph[i] = 0.39f * (float) i;
                phInc[i] = juce::MathConstants<float>::twoPi * (0.09f + 0.031f * (float) i) / (float) sr;
                lenSm[i] = lenTg[i] = baseMs[i] * m;
                gHi[i] = gLo[i] = 0.8f;
            }
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < AP; ++k)
                {
                    apLen[c][k] = (int) ((float) apBase[k] * (float) (sr / 44100.0) * (c == 0 ? 1.0f : 1.13f)) + 1;
                    ap[c][k].assign ((size_t) apLen[c][k] + 1, 0.0f);
                    apW[c][k] = 0;
                }
            loA = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 300.0f / (float) sr);
        }
        void reset()
        {
            for (int i = 0; i < N; ++i) { std::fill (line[i].begin(), line[i].end(), 0.0f); std::fill (lap[i].begin(), lap[i].end(), 0.0f); lp[i] = lo[i] = 0.0f; }
            for (auto& a : ap) for (auto& v : a) std::fill (v.begin(), v.end(), 0.0f);
        }
        // scale: tamaño (0.5..2.2), rt60 en segundos, dampHz: corte de los agudos en la cola, bassMult: duración de los graves (x rt60)
        void set (float scale, float rt60, float dampHz, float modMs, float diffusion, float bassMult = 1.0f)
        {
            const float m = (float) (sr * 0.001);
            rt60 = juce::jmax (0.05f, rt60);
            const float rtLo = juce::jmax (0.05f, rt60 * juce::jlimit (0.3f, 1.5f, bassMult));
            for (int i = 0; i < N; ++i)
            {
                lenTg[i] = baseMs[i] * scale * m;
                const float len = lenTg[i] + lapMs[i] * m;   // el difusor también suma recorrido
                gHi[i] = std::pow (10.0f, -3.0f * len / ((float) sr * rt60));
                gLo[i] = juce::jmin (0.9995f, std::pow (10.0f, -3.0f * len / ((float) sr * rtLo)));
            }
            dampA = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (dampHz, (float) (0.45 * sr)) / (float) sr);
            modDepth = modMs * m;
            apG = diffusion;
            lapG = 0.35f + 0.3f * juce::jlimit (0.0f, 1.0f, diffusion);
        }
        float readLine (int i, float d) const
        {
            const int sz = (int) line[i].size();
            float rp = (float) wr[i] - d;
            while (rp < 0.0f) rp += (float) sz;
            while (rp >= (float) sz) rp -= (float) sz;
            int i0 = (int) rp; if (i0 < 0) i0 = 0; if (i0 >= sz) i0 = sz - 1;
            const float fr = juce::jlimit (0.0f, 1.0f, rp - (float) i0);
            const int i1 = (i0 + 1) % sz;
            return line[i][(size_t) i0] * (1.0f - fr) + line[i][(size_t) i1] * fr;
        }
        float allpass (int c, int k, float x)
        {
            auto& b = ap[c][k]; const int sz = (int) b.size();
            const int rd = (apW[c][k] + sz - apLen[c][k]) % sz;
            const float d = b[(size_t) rd];
            const float v = x - apG * d;
            b[(size_t) apW[c][k]] = v;
            if (++apW[c][k] >= sz) apW[c][k] = 0;
            return d + apG * v;
        }
        float loopAllpass (int i, float x)
        {
            auto& b = lap[i]; const int sz = (int) b.size();
            const int rd = (lapW[i] + sz - lapLen[i]) % sz;
            const float d = b[(size_t) rd];
            const float v = x - lapG * d;
            b[(size_t) lapW[i]] = v;
            if (++lapW[i] >= sz) lapW[i] = 0;
            return d + lapG * v;
        }
        void process (float inL, float inR, float& outL, float& outR)
        {
            float dl = inL, dr = inR;
            for (int k = 0; k < AP; ++k) { dl = allpass (0, k, dl); dr = allpass (1, k, dr); }
            float y[N];
            for (int i = 0; i < N; ++i)
            {
                lenSm[i] += 0.0004f * (lenTg[i] - lenSm[i]);
                ph[i] += phInc[i]; if (ph[i] > juce::MathConstants<float>::twoPi) ph[i] -= juce::MathConstants<float>::twoPi;
                const float d = juce::jmax (4.0f, lenSm[i] + modDepth * std::sin (ph[i]));
                float v = loopAllpass (i, readLine (i, d));
                lp[i] += dampA * (v - lp[i]);              // agudos que se apagan
                lo[i] += loA * (lp[i] - lo[i]);            // separación graves / resto
                y[i] = lo[i] * gLo[i] + (lp[i] - lo[i]) * gHi[i];
            }
            // Hadamard 16x16 (rápida)
            for (int h = 1; h < N; h <<= 1)
                for (int a = 0; a < N; a += h << 1)
                    for (int b = a; b < a + h; ++b) { const float u = y[b], w = y[b + h]; y[b] = u + w; y[b + h] = u - w; }
            const float sc = 0.25f;
            float oL = 0.0f, oR = 0.0f;
            for (int i = 0; i < N; ++i)
            {
                const float inj = (i % 2 == 0) ? dl : dr;
                float w = y[i] * sc + inj * 0.5f;
                if (! std::isfinite (w)) w = 0.0f;
                w = juce::jlimit (-4.0f, 4.0f, w);   // protección: la cola nunca puede crecer sin control
                line[i][(size_t) wr[i]] = w;
                if (++wr[i] >= (int) line[i].size()) wr[i] = 0;
                const float sg = (i & 2) ? -1.0f : 1.0f;    // signos alternados: más ancho y sin coloración
                if (i % 2 == 0) oL += sg * w; else oR += sg * w;
            }
            outL = oL * 0.25f; outR = oR * 0.25f;
        }
    };

    // Filtro de campana "matched" (Vicanek): respeta la curva analógica también cerca de los agudos.
    // La campana normal (bilineal) se angosta y se achata por encima de ~8 kHz; esta no.
    inline C::Ptr peakMatched (double sr, float freq, float Q, float gainFactor)
    {
        const double f0 = juce::jmin ((double) freq, 0.45 * sr);
        const double G = (double) gainFactor, A = std::sqrt (G);
        if (std::abs (G - 1.0) < 1.0e-4 || Q <= 0.0f)
            return C::makePeakFilter (sr, (float) f0, juce::jmax (0.1f, Q), gainFactor);
        const double w0 = 6.283185307179586 * f0 / sr;
        const double zeta = 1.0 / (2.0 * A * (double) Q);
        const double a1 = zeta <= 1.0 ? -2.0 * std::exp (-zeta * w0) * std::cos (std::sqrt (1.0 - zeta * zeta) * w0)
                                      : -2.0 * std::exp (-zeta * w0) * std::cosh (std::sqrt (zeta * zeta - 1.0) * w0);
        const double a2 = std::exp (-2.0 * zeta * w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2), A2 = -4.0 * a2;
        const double s2 = std::sin (w0 * 0.5) * std::sin (w0 * 0.5), p0 = 1.0 - s2, p1 = s2;
        const double p2 = 4.0 * p0 * p1;
        const double R1 = (A0 * p0 + A1 * p1 + A2 * p2) * G * G;
        const double R2 = (-A0 + A1 + 4.0 * (p0 - p1) * A2) * G * G;
        const double B0 = A0, B2 = (R1 - R2 * p1 - B0) / (4.0 * p1 * p1), B1 = R2 + B0 + 4.0 * (p1 - p0) * B2;
        if (B0 < 0.0 || B1 < 0.0) return C::makePeakFilter (sr, (float) f0, Q, gainFactor);
        const double W = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
        const double disc = W * W + B2;
        if (disc < 0.0) return C::makePeakFilter (sr, (float) f0, Q, gainFactor);
        const double b0 = 0.5 * (W + std::sqrt (disc)), b1 = 0.5 * (std::sqrt (B0) - std::sqrt (B1)), b2 = -B2 / (4.0 * b0);
        if (! std::isfinite (b0) || ! std::isfinite (b1) || ! std::isfinite (b2) || ! std::isfinite (a1) || ! std::isfinite (a2) || b0 == 0.0)
            return C::makePeakFilter (sr, (float) f0, Q, gainFactor);
        return new C ((float) b0, (float) b1, (float) b2, 1.0f, (float) a1, (float) a2);
    }

    // tanh con anti-aliasing (ADAA de 1er orden): suena suave, sin latencia y casi sin costo de CPU

    // Sobremuestreo x2 local para saturadores (modo HQ): evalúa la curva al doble de velocidad y filtra.
    // Devuelve también la entrada alineada (para mezclas paralelas) — retardo fijo: Os2::delay muestras.
    struct Os2
    {
        static constexpr int delay = 5;
        float xh[4] {}; float st[13] {}; int sp = 0; float dl[8] {}; int dp = 0;
        static const float* taps()
        {
            static float h[13]; static bool init = false;
            if (! init)
            {
                float sum = 0.0f;
                for (int k = -6; k <= 6; ++k)
                {
                    const float x = (float) k * 0.5f;
                    const float sinc = k == 0 ? 1.0f : std::sin (3.14159265f * x) / (3.14159265f * x);
                    const float w = 0.5f + 0.5f * std::cos (3.14159265f * (float) k / 7.0f);
                    h[k + 6] = 0.5f * sinc * w; sum += h[k + 6];
                }
                for (auto& v : h) v /= sum;
                init = true;
            }
            return h;
        }
        void push (float v) { st[sp] = v; sp = (sp + 1) % 13; }
        template <typename F> float process (float x, F&& nl, float& aligned)
        {
            xh[0] = xh[1]; xh[1] = xh[2]; xh[2] = xh[3]; xh[3] = x;
            dl[dp] = x; aligned = dl[(dp + 8 - delay) % 8]; dp = (dp + 1) % 8;
            const float g = nl (xh[1]);
            const float m = nl ((-xh[0] + 9.0f * xh[1] + 9.0f * xh[2] - xh[3]) * 0.0625f);
            push (g);
            const float* h = taps();
            float y = 0.0f;
            for (int k = 0; k < 13; ++k) y += h[12 - k] * st[(sp + k) % 13];
            push (m);
            return y;
        }
    };

    struct AdaaTanh
    {
        float xp = 0.0f, Fp = 0.0f;
        static float lnCosh(float x) { x = std::abs(x); return x + std::log1p(std::exp(-2.0f * x)) - 0.69314718f; }
        float process(float x)
        {
            const float d = x - xp;
            const float F = lnCosh(x);
            const float y = std::abs(d) < 1.0e-4f ? std::tanh(0.5f * (x + xp)) : (F - Fp) / d;
            xp = x; Fp = F;
            return y;
        }
        void reset() { xp = Fp = 0.0f; }
    };

    // ---- compresor FET estilo 1176 (UAD): el INPUT es ganancia contra un umbral fijo ----
    // Subir INPUT comprime más Y levanta el nivel (como el equipo); OUTPUT es la ganancia de salida.
    struct Fet76
    {
        struct Params { float inG = 1.0f, thrDb = -20.0f, ratio = 4.0f, knee = 6.0f, atkF = 0, atkS = 0, relF = 0, relS = 0, outG = 1.0f, grit = 0.05f; bool all = false; };
        static Params make (float inKnob, int ratioIdx, float atkMs, float relMs, float outDb, float sr)
        {
            static const float ratios[5] = { 4.0f, 8.0f, 12.0f, 20.0f, 20.0f };
            Params p;
            p.all = ratioIdx == 4;
            const float inDb = (inKnob - 40.0f) * 0.45f;            // 40 = 0 dB (≈ '24' en el 1176: compresión moderada en voz)
            p.inG = juce::Decibels::decibelsToGain (inDb);
            static const float thrOfs[5] = { 0.0f, 1.5f, 3.0f, 4.5f, -4.0f };   // en el 1176 el umbral sube con el ratio
            p.thrDb = -14.0f + thrOfs[juce::jlimit (0, 4, ratioIdx)];
            p.ratio = ratios[juce::jlimit (0, 4, ratioIdx)];
            p.knee = p.all ? 2.0f : 5.0f;                             // el FET tiene rodilla bastante dura
            static const float atkMul[5] = { 1.0f, 1.15f, 1.3f, 1.6f, 0.5f };    // ratios altos: ataque algo más lento (como el original)
            const float a = atkMs * atkMul[juce::jlimit (0, 4, ratioIdx)], r = relMs * (p.all ? 0.6f : 1.0f);
            p.atkF = std::exp (-1.0f / (juce::jmax (0.01f, a) * 0.001f * sr));
            p.atkS = std::exp (-1.0f / (juce::jmax (0.01f, a) * 6.0f * 0.001f * sr));
            p.relF = std::exp (-1.0f / (juce::jmax (15.0f, r * 0.2f) * 0.001f * sr));
            p.relS = std::exp (-1.0f / (r * 0.001f * sr));
            p.outG = juce::Decibels::decibelsToGain (outDb);
            p.grit = juce::jlimit (0.03f, 0.35f, 0.04f + 0.006f * juce::jmax (0.0f, inDb)) * (p.all ? 1.8f : 1.0f);
            return p;
        }
        float st = 0.0f, stF = 0.0f, stS = 0.0f;
        Os2 os[2];
        float dry[2][8] {}; int dp = 0;
        void reset() { st = stF = stS = 0.0f; for (auto& o : os) o = {}; for (auto& d : dry) for (auto& v : d) v = 0.0f; dp = 0; }
        // procesa una muestra estéreo; mix < 1 mezcla con la señal sin comprimir (alineada en tiempo)
        void process (float* s, int numCh, const Params& p, float mix = 1.0f)
        {
            float pk = std::abs (s[0]) * p.inG;
            if (numCh > 1) pk = juce::jmax (pk, std::abs (s[1]) * p.inG);
            const float over = juce::Decibels::gainToDecibels (pk, -100.0f) - p.thrDb;
            const float rEff = p.ratio * (1.0f + 0.03f * st);
            const float slope = 1.0f - 1.0f / rEff;
            float target = 0.0f;
            if (2.0f * over > p.knee) target = over * slope;
            else if (2.0f * over > -p.knee) { const float t = over + p.knee * 0.5f; target = slope * t * t / (2.0f * p.knee); }
            stF = target + (target > stF ? p.atkF : p.relF) * (stF - target);
            stS = target + (target > stS ? p.atkS : p.relS) * (stS - target);
            st = juce::jmax (stF, stS);
            const float g = p.inG * juce::Decibels::decibelsToGain (-st) * p.outG;
            const float depth = juce::jlimit (0.0f, 1.0f, st / 12.0f);
            const float grit = p.grit * (0.6f + 0.8f * depth);
            for (int c = 0; c < numCh; ++c)
            {
                float xd; const float y = os[c].process (s[c] * g, [] (float v) { return 0.5f * std::tanh (2.0f * v); }, xd);
                const float wet = xd + grit * (y - xd);
                dry[c][dp] = s[c];
                const float d = dry[c][(dp + 8 - Os2::delay) % 8];
                s[c] = mix >= 1.0f ? wet : d * (1.0f - mix) + wet * mix;
            }
            dp = (dp + 1) % 8;
        }
    };

    inline float lowFreqHz(int i)     { static const float f[4] = { 20.0f, 30.0f, 60.0f, 100.0f }; return f[juce::jlimit(0, 3, i)]; }
    inline float hiBoostHz(int i)     { static const float f[7] = { 3000.0f, 4000.0f, 5000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f }; return f[juce::jlimit(0, 6, i)]; }
    inline float hiAttenHz(int i)     { static const float f[3] = { 5000.0f, 10000.0f, 20000.0f }; return f[juce::jlimit(0, 2, i)]; }

    inline C::Ptr deessBand(double sr, float freq)
    {
        return C::makeBandPass(sr, juce::jmin(freq, (float) (0.45 * sr)), 1.4f);
    }

    // Ajustes del EQ tipo Pultec: 8 valores ya convertidos a Hz / dB / Q
    struct PultecSettings { float v[8]; };   // lowF, lowBoostDb, lowAttenDb, hiF, hiBoostDb, hiQ, hiAttF, hiAttenDb

    inline PultecSettings pultecSettings(int lowIdx, float lowBoost, float lowAtten, int hiIdx, float hiBoost,
                                         float bandwidth, int attIdx, float hiAtten)
    {
        PultecSettings s;
        s.v[0] = lowFreqHz(lowIdx);
        s.v[1] = lowBoost * 1.35f;                    // 0..10 -> 0..+13.5 dB (como el manual del EQP-1A)
        s.v[2] = -lowAtten * 1.75f;                   // 0..10 -> 0..-17.5 dB
        s.v[3] = hiBoostHz(hiIdx);
        s.v[4] = hiBoost * 1.6f;                      // 0..10 -> 0..+16 dB
        s.v[5] = 3.0f * std::pow(0.35f / 3.0f, juce::jlimit(0.0f, 10.0f, bandwidth) / 10.0f);   // 0 = agudo, 10 = ancho
        s.v[6] = hiAttenHz(attIdx);
        s.v[7] = -hiAtten * 1.6f;                     // 0..10 -> 0..-16 dB
        return s;
    }

    // 0 = refuerzo de graves, 1 = atenuación de graves, 2 = refuerzo de agudos, 3 = atenuación de agudos
    inline void pultecCoeffs(double sr, const PultecSettings& s, C::Ptr (&out)[4])
    {
        auto g = [](float db) { return juce::Decibels::decibelsToGain(db); };
        const float nyq = (float) (0.45 * sr);
        // Los dos circuitos interactúan: cuanto más boost, más arriba y más ancha queda la atenuación.
        // Resultado (60 Hz, boost 5 + atten 5): ≈ +3 dB debajo de 30 Hz y un pozo de ≈ -2 dB entre 100 y 300 Hz.
        const float w = juce::jlimit(0.0f, 1.0f, s.v[1] / 4.0f);
        out[0] = C::makeLowShelf(sr, juce::jmin(s.v[0], nyq), 0.7f, g(s.v[1]));
        out[1] = C::makeLowShelf(sr, juce::jmin(s.v[0] * (1.0f + w), nyq), 0.55f - 0.25f * w, g(s.v[2] * (1.0f - 0.5f * w)));
        out[2] = C::makePeakFilter(sr, juce::jmin(s.v[3], nyq), s.v[5], g(s.v[4]));
        out[3] = C::makeHighShelf(sr, juce::jmin(s.v[6], nyq), 0.6f, g(s.v[7]));
    }
}

class OhRightVoxAudioProcessor : public juce::AudioProcessor
{
public:
    explicit OhRightVoxAudioProcessor(bool isCopyEngine = false);
    ~OhRightVoxAudioProcessor() override = default;

    // ===== módulos repetidos: cada copia es otro motor igual que corre solo su parte de la cadena =====
    // en la cadena, una copia se guarda como id + 100 * número de copia (101 = EQ #2, 201 = EQ #3)
    static constexpr int numCopies = 2;
    std::array<std::unique_ptr<OhRightVoxAudioProcessor>, numCopies> copies;
    OhRightVoxAudioProcessor* copyEngine(int copyIdx) { return copyIdx >= 1 && copyIdx <= numCopies ? copies[(size_t) (copyIdx - 1)].get() : this; }
    void processChainOnly(juce::AudioBuffer<float>& stage, int numCh, int numSamples, const int* chain, int len);
    const bool isCopy;
    // reverb: carácter de cada tipo (rt60 min/max en segundos, tamaño, damping, difusión, modulación, filtros, ancho, ganancia)
    struct RevType { float rtMin, rtMax, scMin, scMax, damp, diff, modMs, hp, lp, width, gain, bassMult; };
    static const RevType& revType (int i)
    {
        static const RevType types[7] = {
            { 0.8f, 4.5f, 0.8f, 1.4f, 9500.0f, 0.70f, 0.40f, 150.0f, 14000.0f, 1.0f, 1.88f, 0.9f },   // Plate: brillante y densa
            { 1.5f, 9.0f, 1.2f, 2.2f, 5500.0f, 0.72f, 0.55f, 100.0f,  9000.0f, 1.0f, 1.48f, 0.8f },   // Hall: enorme, cola larga
            { 0.25f, 1.3f, 0.5f, 0.9f, 4500.0f, 0.55f, 0.15f, 120.0f,  7000.0f, 0.7f, 2.79f, 1.0f },  // Room: chica y cálida
            { 0.12f, 0.6f, 0.5f, 0.75f, 7000.0f, 0.50f, 0.10f, 250.0f, 12000.0f, 1.0f, 4.6f, 1.0f },  // Ambience: reflexiones cortas
            { 1.0f, 8.0f, 1.5f, 2.2f, 3800.0f, 0.78f, 1.10f, 180.0f,  7500.0f, 1.0f, 1.94f, 0.6f },  // Concert Hall: oscura, ataque lento y con chorus
            { 1.0f, 8.0f, 1.3f, 2.1f, 9500.0f, 0.74f, 1.00f, 160.0f, 13000.0f, 1.0f, 1.69f, 0.7f },   // Bright Hall: brillante y con chorus
            { 0.5f, 4.0f, 0.8f, 1.4f, 6000.0f, 0.80f, 0.45f, 120.0f,  9000.0f, 0.9f, 2.07f, 0.9f } };  // Chamber: densa y pareja
        return types[juce::jlimit (0, 6, i)];
    }
    static float reverbSeconds (int type, float decay01) { const auto& t = revType (type); return t.rtMin * std::pow (t.rtMax / t.rtMin, juce::jlimit (0.0f, 1.0f, decay01)); }
    static juce::String chainName (int id) { return juce::String (moduleName (id % 100)) + (id >= 100 ? " " + juce::String (id / 100 + 1) : juce::String()); }
    // el parámetro de encendido de un elemento de la cadena (sea del motor principal o de una copia)
    juce::RangedAudioParameter* chainOnParam (int id) { const char* op = moduleOnParam (id % 100); auto* e = copyEngine (id / 100); return (op != nullptr && e != nullptr) ? e->parameters.getParameter (op) : nullptr; }
    juce::ValueTree fullState();
    void applyFullState(juce::ValueTree vt);

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return parameters.getParameter("bypass"); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "OhRightVox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Escucha solo la banda del de-esser (no se guarda en presets ni en el proyecto)
    std::atomic<bool> deessListen { false };
    orvlic::Licensing licensing;
    std::atomic<int> eqSolo { -1 };
    std::array<float, 4096> spectrumFifo {};          // últimas muestras (después del EQ) para dibujar el espectro
    std::atomic<uint32_t> spectrumWrite { 0 };       // punto del EQ en SOLO (-1 = ninguno)

    juce::AudioProcessorValueTreeState parameters;

    // Presets: de fábrica (en código) y del usuario (archivos en la carpeta de datos de la app)
    struct FactoryPreset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<FactoryPreset>& factoryPresets();
    juce::File presetFolder() const;
    juce::StringArray getUserPresetNames() const;
    bool saveUserPreset(const juce::String& name);
    bool loadUserPreset(const juce::String& name);
    bool deleteUserPreset(const juce::String& name);
    void loadFactoryPreset(int index);
    juce::String getPresetName() const;
    void setPresetName(const juce::String& name);
    // favoritos (se guardan en un archivo al lado de los presets del usuario)
    juce::StringArray getFavorites() const;
    void toggleFavorite(const juce::String& name);
    // A/B: dos memorias de ajustes para comparar
    void switchAB(int to);
    int abCurrent() const { return abCur; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(bool withCopyParams = true);
    static bool isCopyableParam(const juce::String& id);

    // ---- cadena modular (v33) ----
    enum ModuleId { M_PRE = 0, M_EQ, M_BUS, M_DEESS, M_FET, M_PULT, M_DENS, M_VT, M_LA, M_VM, M_AIR, M_RESO, M_NY, M_COUNT };
    // módulos que se usan (los demás quedan solo por compatibilidad con proyectos viejos y no suenan)
    static bool isModuleAvailable (int id) { const int b = id % 100, k = id / 100; return id >= 0 && b > M_PRE && b < M_COUNT && b != M_NY && b != M_VM && b != M_RESO && k <= numCopies; }   // sin PRE-73, NY-76, VARI-MU ni RESO
    static const char* moduleName (int id);
    static const char* moduleOnParam (int id);
    juce::Array<int> getChain() const;
    void setChain (const juce::Array<int>& order);
    std::atomic<float> grBus { 0.0f }, grVm { 0.0f }, grReso { 0.0f }, grNy { 0.0f };
    std::atomic<float> preDriveMeter { 0.0f };

    // Niveles para los medidores (el editor los lee y los pone a cero)
    std::atomic<float> inPeak[2] { { 0.0f }, { 0.0f } }, outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> gr1176 { 0.0f }, grLA2A { 0.0f }, grDeess { 0.0f }, grGate { 0.0f };

    // Captura de la voz para el análisis de AUTO MIX (la señal que entra a la cadena, ya con INPUT aplicado)
    // espejo del audio de entrada (siempre activo) para el anillo en vivo del AUTO MIX
    static constexpr int liveN = 4096;
    float liveBuf[liveN] {};
    std::atomic<int> livePos { 0 };
    std::vector<float> capBuf;
    std::atomic<int> capState { 0 };   // 0 = libre, 1 = grabando, 2 = lista
    std::atomic<int> capPos { 0 };
    int capLen = 0;
    void startCapture(double seconds)
    {
        capState.store(0);
        capLen = (int) (seconds * currentSampleRate);
        capBuf.assign((size_t) capLen, 0.0f);
        capPos.store(0);
        capState.store(1, std::memory_order_release);
    }

private:
    std::array<std::atomic<int>, 16> chainAtom;
    bool chainOnly = false; int coChain[16] = {}; int coLen = 0;
    juce::AudioBuffer<float> stageBuf;
    std::atomic<int> chainLen { 0 };
    void syncChainFromState();

    using Filter = juce::dsp::IIR::Filter<float>;
    // PRE-73
    Filter preHp[2][2], preLf[2], preMid[2], preHf[2];
    float preCache[8] = {};
    orvdsp::AdaaTanh adaaPre[2]; orvdsp::Os2 osPre[2];
    float preDc[2] = {};
    // BUS-4K
    Filter busF[2][4];
    float busCache[10] = {};
    float busEnv = 0.0f, busGr = 0.0f, busGrS = 0.0f;
    // VARI-MU
    float vmEnv = 0.0f, vmGr = 0.0f, vmGrSlow = 0.0f, vmGrSlow2 = 0.0f;
    orvdsp::AdaaTanh adaaVm[2];
    // AIR
    Filter airMidF[2], airHiF[2];
    float airEnvM = 0.0f, airEnvH = 0.0f, airEnvF = 0.0f; Filter airExcF[2];
    orvdsp::AdaaTanh adaaAir[2][2];
    // RESO
    static constexpr int resoN = 14;
    Filter resoBp[2][resoN];
    float resoEnv[resoN] = {}, resoGr[resoN] = {}, resoRef = 0.0f;
    float resoCache[2] = { -1.0f, -1.0f };

    void updateEq(const float (&v)[44]);
    void updatePultec(const orvdsp::PultecSettings&);
    void updateVt(const float (&v)[11]);

    std::vector<float> laBuf[2];   // anticipación del gate (2 ms): el gate "ve" la voz antes de que suene
    int laLen = 0, laPos = 0;
    orvdsp::Fdn fdn;
    float revDuckEnv = 0.0f, revDuckGain = 1.0f;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> reverbBuf;
    std::vector<float> preBuf[2];          // pre-delay de la reverb
    int preWrite = 0;
    Filter wetHp[2], wetLp[2];             // color de la cola de reverb según el tipo
    int revTypeCache = -1;
    bool revLoOn = false, revHiOn = false;
    bool reverbWasOn = true;
    float revRamp = 0.0f;   // entrada suave al prender el reverb
    double currentSampleRate = 44100.0;

    Filter hpf[2], lpf[2], bandF[2][8];
    Filter lpfX[2][3];
    int lpfStages = 1;
    float eqCache[44] = {};
    Filter hpfX[2][3];   // etapas extra del corte de graves (24 y 48 dB/oct)
    int hpfStages = 1;
    float laMs = 0.0f, laSlow = 0.0f, laMem = 0.0f, laHp[2] = {};
    float vtDc[2][2] = {};
    float state1176 = 0.0f, stF1176 = 0.0f, stS1176 = 0.0f, stateLA = 0.0f;
    orvdsp::Fet76 fetMain, fetNy;   // reducción de ganancia actual (dB)
    orvdsp::Os2 osColor[2], osFet[2], osVt[2], osVtOut[2], osTape[2], osDly[2];
    orvdsp::AdaaTanh adaaRadio[2], adaaRadio2[2];
    float radioEnv[2] = {}, radioDc[2] = {};
    float dsLow[2][2] = {}, deessLowEnv = 0.0f, sibSm = 0.0f;
    orvdsp::AdaaTanh adaaFet[2], adaaTape[2], adaaColor[2], adaaVt[2];

    // TUBE-5 EQ (estilo VT-5: low cut, low boost, mid cut, high boost con Q, high cut)
    Filter vtLoCut[2], vtLoBoost[2], vtMid[2], vtHiBoost[2], vtHiCut[2];
public:
    float vtCache[11] = {};   // lo lee el gráfico del TUBE-5
    static void vtMakeCoeffs(double sr, const float (&v)[11], juce::dsp::IIR::Coefficients<float>::Ptr (&out)[5]);
private:

    // DENSITY (multibanda, compresión hacia arriba y hacia abajo)
    juce::dsp::LinkwitzRileyFilter<float> dLp1, dHp1, dLp2, dHp2, dAp2;
    float densLastXLo = 88.0f, densLastXHi = 2500.0f;
    float dEnv[3] = { 0.0f, 0.0f, 0.0f }, dGainDb[3] = { 0.0f, 0.0f, 0.0f };
public:
    std::atomic<float> densAct[3] { { 0.0f }, { 0.0f }, { 0.0f } };   // lo que hace cada banda (dB), para los indicadores
private:

    // ducking del delay
    float duckEnv = 0.0f, duckGain = 1.0f;

    // SFX (doubler / chorus / widener / tape sat)
    std::vector<float> stackBuf; int stackSize = 0, stackWrite = 0;   // STACK
    float stackPh[6] = {}, stackHp[2] = {}, stackMixSm = 0.0f;
    juce::ValueTree abSlot[2]; int abCur = 0;
    std::vector<float> sfxBuf[18];          // izquierda, derecha y centro (suma)
    int sfxSize = 0, sfxWrite = 0;
    float sfxPh[4] = { 0.0f, 1.7f, 3.1f, 4.4f };
    float sfxWn[3] = { 0.0f, 0.0f, 0.0f }, sfxDblLp[2] = { 0.0f, 0.0f };   // deriva lenta al azar (doubler/chorus más naturales)
    juce::uint32 sfxSeed = 12345u;
    orvdsp::AdaaTanh adaaDly[2];
    float sfxLp[6][2] = {};
    float flFb[2] = {}, flPh = 0.0f, pitchPh = 0.0f;   // FLANGER y PITCH
    float tapeLp[2] = { 0.0f, 0.0f };
    float sfxLp2[6][2] = {}, sfxHp[6][2] = {};   // filtros del tono de las voces agregadas
    float radioHp[2][2] = {}, radioLp[2][3] = {};   // filtros del efecto radio
    float lofiHold[2] = { 0.0f, 0.0f };  int lofiCount = 0;

    // de-esser
    int64_t demoSamples = 0;
    float demoGain = 1.0f;
    juce::AudioBuffer<float> dryBuf;   // copia de la señal de entrada para el BYPASS total
    float bypassMix = 1.0f;            // 1 = procesado, 0 = bypass (cambia suave)
    std::vector<float> listenBuf[2];
    std::vector<float> eqSoloBuf[2];
    Filter soloF[2];
    float soloCache[3] = { -2.0f, 0.0f, 0.0f };
    Filter deessBand[2];
    Filter boxyBand[2], harshBand[2];      // de-esser: CAJA y FILO
    float dynEnv[3] = {}, dynState[2] = {};
    float deessCache = -1.0f, deessEnv = 0.0f, deessState = 0.0f;

    // EQ tipo Pultec (al final de la cadena)
    Filter pLowB[2], pLowA[2], pHiB[2], pHiA[2];
    float pultCache[8] = {};

    // noise gate
    float gateEnv = 0.0f, gateGain = 1.0f;
    bool gateOpen = false;
    int gateHold = 0;

    // delay
    std::vector<float> delayBuf[2];
    int delaySize = 0, delayWrite = 0;
    float fbLp[2] = { 0.0f, 0.0f };
    float outLimG = 1.0f;                 // ganancia del limitador de salida
    float dTimeSm = -1.0f, dTimeSmR = -1.0f, dWetSm = 0.0f, dNormSm = 1.0f, dFbSm = 0.0f;   // valores suavizados del delay (evitan clics)
    float dEq[2][4] = {};                  // filtros de tono del delay (low cut / high cut, 12 dB/oct)
    Filter revLo[2], revHi[2];             // tono extra de la reverb
    float lfoPhase = 0.0f;

    // copias: los parámetros que ve el DAW (automatizables) son los del motor principal con prefijo c2_ / c3_.
    // La copia los lee de ahí para sonar, y su página se mantiene sincronizada en las dos direcciones.
    juce::AudioProcessorValueTreeState* paramParent = nullptr;
    juce::String copyPrefix;
    bool copySoloActive = false, copyListenActive = false;
    struct Fwd : juce::AudioProcessorParameter::Listener   // copia un parámetro a otro (valor y, si corresponde, gestos)
    {
        juce::AudioProcessorParameter *src, *dst; bool gestures;
        Fwd(juce::AudioProcessorParameter* s, juce::AudioProcessorParameter* d, bool g) : src(s), dst(d), gestures(g) { src->addListener(this); }
        ~Fwd() override { src->removeListener(this); }
        void parameterValueChanged(int, float) override
        {
            static thread_local int depth = 0;   // sin ida y vuelta infinita (los de pasos redondean el valor)
            if (depth > 0) return;
            const float sv = src->getValue();
            if (std::abs(dst->getValue() - sv) > 1.0e-6f) { ++depth; dst->setValueNotifyingHost(sv); --depth; }
        }
        void parameterGestureChanged(int, bool starting) override { if (! gestures) return; if (starting) dst->beginChangeGesture(); else dst->endChangeGesture(); }
    };
    struct Link
    {
        Fwd up, down;   // up: página de la copia -> parámetro del DAW (con gestos, así se graba la automatización); down: DAW -> página
        Link(juce::AudioProcessorParameter* copyP, juce::AudioProcessorParameter* hostP) : up(copyP, hostP, true), down(hostP, copyP, false) {}
    };
    std::vector<std::unique_ptr<Link>> links;
    void syncCopiesFromHostParams();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OhRightVoxAudioProcessor)
};
