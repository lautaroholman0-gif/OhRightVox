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
            const auto& L = line[i];
            const float ym1 = L[(size_t) ((i0 + sz - 1) % sz)], y0 = L[(size_t) i0], y1 = L[(size_t) ((i0 + 1) % sz)], y2 = L[(size_t) ((i0 + 2) % sz)];
            const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
            return ((c3 * fr + c2) * fr + c1) * fr + y0;   // cúbica: la cola no se opaca por la modulación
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

    // ---- coeficientes del EQ en double, sin reservar memoria (para moverlos suave mientras suena) ----
    // orden: b0, b1, b2, a1, a2 (a0 = 1), como los guarda JUCE
    struct Bq5 { double k[5] { 1.0, 0.0, 0.0, 0.0, 0.0 }; };
    inline Bq5 bqNorm (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        Bq5 r; const double ia = 1.0 / a0; r.k[0] = b0 * ia; r.k[1] = b1 * ia; r.k[2] = b2 * ia; r.k[3] = a1 * ia; r.k[4] = a2 * ia;
        for (double x : r.k) if (! std::isfinite (x)) return Bq5 {};
        return r;
    }
    inline Bq5 bqHighPass (double sr, double f, double Q)
    {
        const double n = std::tan (3.141592653589793 * f / sr), nSq = n * n, iq = 1.0 / Q, c1 = 1.0 / (1.0 + iq * n + nSq);
        return bqNorm (c1, -2.0 * c1, c1, 1.0, c1 * 2.0 * (nSq - 1.0), c1 * (1.0 - iq * n + nSq));
    }
    inline Bq5 bqLowPass (double sr, double f, double Q)
    {
        const double n = 1.0 / std::tan (3.141592653589793 * f / sr), nSq = n * n, iq = 1.0 / Q, c1 = 1.0 / (1.0 + iq * n + nSq);
        return bqNorm (c1, 2.0 * c1, c1, 1.0, c1 * 2.0 * (1.0 - nSq), c1 * (1.0 - iq * n + nSq));
    }
    inline Bq5 bqShelf (double sr, double f, double Q, double gainFactor, bool high)
    {
        const double A = std::sqrt (std::max (0.0, gainFactor)), am = A - 1.0, ap = A + 1.0;
        const double w = 6.283185307179586 * f / sr, cw = std::cos (w), beta = std::sin (w) * std::sqrt (A) / Q, amc = am * cw;
        if (! high) return bqNorm (A * (ap - amc + beta), A * 2.0 * (am - ap * cw), A * (ap - amc - beta), ap + amc + beta, -2.0 * (am + ap * cw), ap + amc - beta);
        return bqNorm (A * (ap + amc + beta), A * -2.0 * (am + ap * cw), A * (ap + amc - beta), ap - amc + beta, 2.0 * (am - ap * cw), ap - amc - beta);
    }
    inline Bq5 bqPeakRbj (double sr, double f, double Q, double gainFactor)
    {
        const double A = std::sqrt (std::max (0.0, gainFactor)), w = 6.283185307179586 * f / sr, al = std::sin (w) / (2.0 * Q), c2 = -2.0 * std::cos (w);
        return bqNorm (1.0 + al * A, c2, 1.0 - al * A, 1.0 + al / A, c2, 1.0 - al / A);
    }
    // campana "matched" (Vicanek) en double: misma curva que la analógica hasta arriba
    inline Bq5 bqPeakMatched (double sr, double freq, double Q, double G)
    {
        const double f0 = std::min (freq, 0.45 * sr), A = std::sqrt (G);
        if (std::abs (G - 1.0) < 1.0e-6 || Q <= 0.0) return Bq5 {};
        const double w0 = 6.283185307179586 * f0 / sr, zeta = 1.0 / (2.0 * A * Q);
        const double a1 = zeta <= 1.0 ? -2.0 * std::exp (-zeta * w0) * std::cos (std::sqrt (1.0 - zeta * zeta) * w0)
                                      : -2.0 * std::exp (-zeta * w0) * std::cosh (std::sqrt (zeta * zeta - 1.0) * w0);
        const double a2 = std::exp (-2.0 * zeta * w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2), A2 = -4.0 * a2;
        const double s2 = std::sin (w0 * 0.5) * std::sin (w0 * 0.5), p0 = 1.0 - s2, p1 = s2, p2 = 4.0 * p0 * p1;
        const double R1 = (A0 * p0 + A1 * p1 + A2 * p2) * G * G, R2 = (-A0 + A1 + 4.0 * (p0 - p1) * A2) * G * G;
        const double B0 = A0, B2 = (R1 - R2 * p1 - B0) / (4.0 * p1 * p1), B1 = R2 + B0 + 4.0 * (p1 - p0) * B2;
        if (B0 < 0.0 || B1 < 0.0) return bqPeakRbj (sr, f0, Q, G);
        const double W = 0.5 * (std::sqrt (B0) + std::sqrt (B1)), disc = W * W + B2;
        if (disc < 0.0) return bqPeakRbj (sr, f0, Q, G);
        const double b0 = 0.5 * (W + std::sqrt (disc)), b1 = 0.5 * (std::sqrt (B0) - std::sqrt (B1)), b2 = -B2 / (4.0 * b0);
        if (! std::isfinite (b0) || ! std::isfinite (b1) || ! std::isfinite (b2) || ! std::isfinite (a1) || ! std::isfinite (a2) || b0 == 0.0)
            return bqPeakRbj (sr, f0, Q, G);
        return bqNorm (b0, b1, b2, 1.0, a1, a2);
    }

    // tanh con anti-aliasing (ADAA de 1er orden): suena suave, sin latencia y casi sin costo de CPU

    // Sobremuestreo x2 local para saturadores (modo HQ): evalúa la curva al doble de velocidad y filtra.
    // Devuelve también la entrada alineada (para mezclas paralelas) — retardo fijo: Os2::delay muestras.
    struct Os2
    {
        // v0.6: filtros largos (interpolador 16 coef. + media banda 31 coef.): plano hasta ~18 kHz a 48 kHz
        // (antes perdía 3 dB arriba y opacaba cada módulo con saturación). Retardo fijo: 15 muestras.
        static constexpr int L = 8, N = 31, delay = L + (N - 1) / 4;
        float xw[2 * L] {}; float u[N] {}; float dl[32] {}; int dp = 0;
        static double besselI0 (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; }
        static const float* hu()
        {
            static float h[2 * L]; static bool init = false;
            if (! init)
            {
                double sum = 0.0, w[2 * L];
                for (int j = 0; j < 2 * L; ++j)
                {
                    const double k = j - (L - 0.5), r = (2.0 * j - (2 * L - 1)) / (double) (2 * L - 1);
                    const double sinc = std::sin (3.14159265358979 * k) / (3.14159265358979 * k);
                    w[j] = sinc * besselI0 (7.0 * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / besselI0 (7.0); sum += w[j];
                }
                for (int j = 0; j < 2 * L; ++j) h[j] = (float) (w[j] / sum);
                init = true;
            }
            return h;
        }
        static const float* hd()
        {
            static float h[N]; static bool init = false;
            if (! init)
            {
                double sum = 0.0, w[N];
                for (int j = 0; j < N; ++j)
                {
                    const double k = j - (N - 1) * 0.5, r = 2.0 * j / (double) (N - 1) - 1.0;
                    const double sinc = k == 0.0 ? 1.0 : std::sin (3.14159265358979 * k * 0.5) / (3.14159265358979 * k * 0.5);
                    w[j] = 0.5 * sinc * besselI0 (7.0 * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / besselI0 (7.0); sum += w[j];
                }
                for (int j = 0; j < N; ++j) h[j] = (float) (w[j] / sum);
                init = true;
            }
            return h;
        }
        template <typename F> float process (float x, F&& nl, float& aligned)
        {
            for (int j = 0; j < 2 * L - 1; ++j) xw[j] = xw[j + 1];
            xw[2 * L - 1] = x;
            dl[dp] = x; aligned = dl[(dp + 32 - delay) % 32]; dp = (dp + 1) % 32;
            const float* a = hu();
            float m = 0.0f;
            for (int j = 0; j < 2 * L; ++j) m += a[j] * xw[j];
            for (int j = 0; j < N - 2; ++j) u[j] = u[j + 2];
            u[N - 2] = nl (xw[L - 1]);
            u[N - 1] = nl (m);
            const float* d = hd();
            float y = 0.0f;
            for (int j = 0; j < N; ++j) y += d[j] * u[j];
            return y;
        }
    };

    // ---- AJUSTAR A MI VOZ: EQ de entrada (10 bandas) que lleva el balance de tu voz/micrófono al de las voces
    // con las que se calibraron los presets. Bandas = las del analizador del AUTO MIX.
    inline C::Ptr matchCoeffs (double sr, int b, float gainDb)
    {
        static const float fc[10] = { 75.0f, 113.0f, 226.0f, 453.0f, 877.0f, 1697.0f, 3098.0f, 5099.0f, 8062.0f, 11000.0f };
        static const float q[10]  = { 0.7f, 1.3f, 1.3f, 1.3f, 1.5f, 1.4f, 1.9f, 1.9f, 1.6f, 0.7f };
        const float g = juce::Decibels::decibelsToGain (gainDb);
        const float f = juce::jmin (fc[b], (float) (0.42 * sr));
        if (b == 0) return C::makeLowShelf (sr, f, q[b], g);
        if (b == 9) return C::makeHighShelf (sr, f, q[b], g);
        return C::makePeakFilter (sr, f, q[b], g);
    }

    // ---- PITCH (v0.7): cambio de tono por granos con empalme sincronizado (SOLA). Cada vez que un grano
    // vuelve a empezar, busca el punto donde la forma de onda coincide con el otro grano: no hay "batido" ni
    // temblor de fase como en el cambio de tono por granos fijos.
    struct SolaShifter
    {
        std::vector<float> buf; int size = 0, w = 0; float ph = 0.0f, offA = 0.0f, offB = 0.0f; double sr = 48000.0;
        void prepare (double sampleRate)
        {
            sr = sampleRate; size = 1; while (size < (int) (0.3 * sr)) size <<= 1;
            buf.assign ((size_t) size, 0.0f); w = 0; ph = 0.0f; offA = offB = 0.0f;
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); ph = 0.0f; offA = offB = 0.0f; }
        float at (float d) const
        {
            float rp = (float) w - d; while (rp < 0.0f) rp += (float) size;
            const int i0 = (int) rp; const float fr = rp - (float) i0; const int m = size - 1;
            const float ym1 = buf[(size_t) ((i0 - 1) & m)], y0 = buf[(size_t) (i0 & m)], y1 = buf[(size_t) ((i0 + 1) & m)], y2 = buf[(size_t) ((i0 + 2) & m)];
            const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
            return ((c3 * fr + c2) * fr + c1) * fr + y0;
        }
        float sample (int d) const { return buf[(size_t) ((w - d) & (size - 1))]; }
        // busca el retraso extra (0..maxOff) que hace que el grano nuevo arranque "en fase" con el que suena
        float bestOffset (float dNew, float dRef) const
        {
            const int L = (int) (0.010 * sr), maxOff = (int) (0.014 * sr);
            auto score = [&] (int off, int step)
            {
                double s = 0.0, ea = 0.0, eb = 0.0;
                for (int k = 0; k < L; k += step)
                {
                    const float a = sample ((int) dNew + off - k), b = sample ((int) dRef - k);
                    s += (double) a * b; ea += (double) a * a; eb += (double) b * b;
                }
                return s / std::sqrt (ea * eb + 1e-12);
            };
            int best = 0; double bs = -2.0;
            for (int off = 0; off <= maxOff; off += 4) { const double v = score (off, 4); if (v > bs) { bs = v; best = off; } }
            const int c = best; bs = -2.0;
            for (int off = juce::jmax (0, c - 4); off <= juce::jmin (maxOff, c + 4); ++off) { const double v = score (off, 1); if (v > bs) { bs = v; best = off; } }
            return (float) best;
        }
        float process (float x, float ratio)
        {
            buf[(size_t) w] = x;
            const float W = (float) (0.040 * sr), minD = 3.0f;
            const float pb = std::fmod (ph + 0.5f, 1.0f);
            const float dA = minD + ph * W + offA, dB = minD + pb * W + offB;
            const float gA = std::sin (juce::MathConstants<float>::pi * ph), gB = std::sin (juce::MathConstants<float>::pi * pb);
            const float y = at (dA) * gA * gA + at (dB) * gB * gB;
            const float inc = (1.0f - ratio) / W;
            ph += inc;
            if (ph >= 1.0f || ph < 0.0f)   // el grano A vuelve a empezar (su ventana está en cero: el cambio no se oye)
            {
                ph -= std::floor (ph);
                offA = bestOffset (minD + ph * W, minD + std::fmod (ph + 0.5f, 1.0f) * W + offB);
            }
            const float pbNew = std::fmod (ph + 0.5f, 1.0f);
            if ((inc > 0.0f && pbNew < pb) || (inc < 0.0f && pbNew > pb))   // ídem grano B
                offB = bestOffset (minD + pbNew * W, minD + ph * W + offA);
            w = (w + 1) & (size - 1);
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

    // ---- compresor FET (v0.8): medido contra un 1176 Rev A (10 tomas: input, ratio, ataque, release) ----
    // INPUT = ganancia real (como el equipo: subirlo levanta el nivel y comprime más; empieza a comprimir
    // siempre en el mismo punto interno). Detector en dB con ataque de 0.3–3 ms, una segunda etapa lenta
    // (~0.5 s) que sigue apretando, y release gradual de 0.12 s (rápido) a ~1.6 s (lento).
    // El "gruñido" con release rápido sale solo: el detector se mueve dentro de cada ciclo de la onda.
    // Color: FET (2da armónica) + transformador de salida (satura más en graves, +0.6 dB a 30 Hz).
    struct Fet76
    {
        struct Params { float inG = 1.0f, thr = -26.2f, slope = 0.81f, knee = 6.0f, aA = 0.5f, aR = 0.001f, aSlow = 0.0001f,
                        slowFrac = 0.15f, outG = 1.0f, asym = 0.82f, h2 = 0.006f, tr = 0.02f, lfA = 0.001f, bumpA = 0.0f, bumpG = 0.0f, rip = 0.0f, aBoost = 0.15f, gs = 0.001f; bool all = false; };
        static Params make (float inKnob, int ratioIdx, float atkMs, float relMs, float outDb, float sr)
        {
            static const float thrs[5]   = { -14.0f, -11.0f, -10.0f, -8.0f, -9.3f };   // umbral interno (mismo nivel de salida que antes)
            static const float slopes[5] = { 0.845f, 0.925f, 0.955f, 0.98f, 0.99f };
            Params p;
            const int ri = juce::jlimit (0, 4, ratioIdx);
            p.all = ri == 4;
            p.inG = juce::Decibels::decibelsToGain (-2.0f + 0.48f * inKnob);       // 0..100 = -48..0 dB del INPUT del equipo
            p.thr = thrs[ri];
            p.slope = slopes[ri];
            p.knee = (ri == 0 ? 6.0f : 4.5f);
            // ataque: 0.02 ms (perilla 7) .. 0.8 ms (perilla 1) → constante real del detector en dB
            const float a = juce::jlimit (0.02f, 0.8f, atkMs);
            const float tA = 0.25f * std::pow (a / 0.02f, 0.62f) * 0.001f;
            p.aA = 1.0f - std::exp (-1.0f / (juce::jmax (1.0e-5f, tA) * sr));
            // release: 50 ms (7) .. 1100 ms (1) → constante real (curva log medida: 0.12 / 0.44 / 1.6 s)
            const float r = juce::jlimit (50.0f, 1100.0f, relMs);
            const float lr = std::log (r / 50.0f) / std::log (22.0f);           // 0..1
            const float tR = 0.12f * std::exp (4.56f * lr + -1.97f * lr * lr);
            p.rip = 0.1103f * juce::jlimit (0.0f, 1.0f, 0.12f / tR);
            p.aR = 1.0f - std::exp (-1.0f / (tR * sr));
            p.aSlow = 1.0f - std::exp (-1.0f / (0.45f * sr));
            p.slowFrac = 0.16f;
            p.outG = juce::Decibels::decibelsToGain (outDb);
            p.asym = 0.1872f;
            p.h2 = (p.all ? 2.5f : 1.0f) * 0.00602f;
            p.tr = 0.00261f;
            p.lfA = 1.0f - std::exp (-6.2831853f * 90.0f / sr);
            p.bumpA = 1.0f - std::exp (-6.2831853f * 22.0f / sr);
            p.aBoost = 0.15f;
            p.bumpG = 0.3124f;
            p.gs = 1.0f - std::exp (-1.0f / (0.02f * sr));   // INPUT/OUTPUT suavizados (sin clics al mover la perilla)
            return p;
        }
        float st = 0.0f, stF = 0.0f, stS = 0.0f;      // st = reducción actual (dB) para el medidor
        float grF = 0.0f, grS = 0.0f, lp[2] {}, bp[2] {}, dc[2] {}, inGs = -1.0f, outGs = -1.0f;
        Os2 os[2];
        float dry[2][32] {}; int dp = 0;
        void reset() { st = stF = stS = grF = grS = 0.0f; for (int c = 0; c < 2; ++c) lp[c] = bp[c] = dc[c] = 0.0f; for (auto& o : os) o = {}; for (auto& d : dry) for (auto& v : d) v = 0.0f; dp = 0; }
        void process (float* s, int numCh, const Params& p, float mix = 1.0f)
        {
            float y[2] = { 0.0f, 0.0f }, rect = 0.0f;
            if (inGs < 0.0f) { inGs = p.inG; outGs = p.outG; }
            inGs += p.gs * (p.inG - inGs); outGs += p.gs * (p.outG - outGs);
            for (int c = 0; c < numCh; ++c)
            {
                y[c] = s[c] * inGs;
                bp[c] += p.bumpA * (y[c] - bp[c]);            // transformador de entrada: +0.6 dB alrededor de 30 Hz
                y[c] += p.bumpG * bp[c];
                rect = juce::jmax (rect, juce::jmax (y[c], -p.asym * y[c]));
            }
            // computadora de ganancia: nivel instantáneo contra umbral fijo, rodilla suave
            const float over = juce::Decibels::gainToDecibels (rect, -120.0f) - p.thr;
            float t = 0.0f;
            if (2.0f * over > p.knee) t = over;
            else if (2.0f * over > -p.knee) { const float q = over + p.knee * 0.5f; t = q * q / (2.0f * p.knee); }
            float target = p.slope * t;
            if (p.all && over > 3.0f) target += 0.12f * (over - 3.0f) * (over - 3.0f) / 6.0f;   // todos los botones: se pasa de largo
            const float tF = target * (1.0f - p.slowFrac), tS = target * p.slowFrac;
            if (tF > grF) grF += juce::jmin (1.0f, p.aA * (1.0f + p.aBoost * (tF - grF))) * (tF - grF);   // cuanto más se pasa, más rápido agarra
            else grF += p.aR * (tF - grF);
            grS += (tS > grS ? p.aSlow : juce::jmin (p.aR, p.aSlow)) * (tS - grS);
            st = stF = stS = juce::jlimit (0.0f, 40.0f, grF + grS);
            // dentro de cada ciclo el FET se suelta un poco entre picos: eso es el "gruñido" con release rápido
            const float g = juce::Decibels::decibelsToGain (-juce::jmax (0.0f, st + p.rip * juce::jmin (0.0f, tF - grF) * 0.1f));
            const float c2 = p.h2 * (0.4f + juce::jlimit (0.0f, 1.5f, st / 12.0f));
            for (int c = 0; c < numCh; ++c)
            {
                float xd;
                const float u0 = y[c] * g;
                lp[c] += p.lfA * (u0 - lp[c]);                 // la parte grave satura más en el transformador
                const float trv = p.tr, lo = lp[c];
                float v = os[c].process (u0, [c2] (float u) { return u + c2 * u * u; }, xd);
                v += -trv * lo * lo * lo * 4.0f;
                dc[c] += 0.00078f * (v - dc[c]);
                const float wet = (v - dc[c]) * outGs;
                dry[c][dp] = s[c];
                const float d = dry[c][(dp + 32 - Os2::delay) % 32];
                s[c] = mix >= 1.0f ? wet : d * (1.0f - mix) + wet * mix;
            }
            dp = (dp + 1) % 32;
        }
    };
    // ---- de-esser (v0.9.2): medido contra Sibilance (Waves) con ráfagas de ruido por banda, una "aaa-sss-aaa"
    // sintética, tonos y 4 voces reales en 8 ajustes. Error: < 0.3 dB en ráfagas, 0.1-0.6 dB cuadro a cuadro en voz.
    //  - DETECTION elige desde dónde escucha eses (≈ 2.5 kHz en 100, ≈ 4.8 kHz en 50, nada en 0)
    //  - solo actúa cuando la zona alta domina sobre el cuerpo de la voz (una vocal brillante no se toca)
    //  - THRESHOLD absoluto en dB, RANGE = reducción máxima, curva muy suave (como el original)
    //  - MODE: 0 = WIDE (más parejo y más fuerte), 100 = SPLIT (más suave, más arriba)
    //  - la reducción es un shelf dinámico (x - parte alta * reducción): sin cambios de fase cuando no actúa
    struct Sib
    {
        struct BQ { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
            float p (float x, int c) { const float y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; }
            void reset() { for (int c = 0; c < 2; ++c) z1[c] = z2[c] = 0.0f; }
            void set (bool hp, double f, double q, double sr)
            { const double w = 6.283185307 * juce::jmin (f, 0.45 * sr) / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
              b0 = (float) ((hp ? (1 + cw) : (1 - cw)) / 2 / a0); b1 = (float) ((hp ? -(1 + cw) : (1 - cw)) / a0); b2 = b0;
              a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0); } };
        BQ sh[2], ll[2], xl, tl;
        float shC[4] {}, sz[2][2][2] {};   // estantes dinámicos: coseno/seno de cada uno y estado por canal
        float env = 0.0f, lenv = 0.0f, gr = 0.0f, thr = -24.0f, R = 12.0f, m = 1.0f, tilt = 0.1f, detOff = 0.0f, aE = 0.01f, aA = 0.1f, aR = 0.001f;
        bool active = true;
        void reset() { env = lenv = gr = 0.0f; for (auto* b : { &sh[0], &sh[1], &ll[0], &ll[1], &xl, &tl }) b->reset(); for (auto& a : sz) for (auto& b : a) b[0] = b[1] = 0.0f; }
        void setup (float thrDb, float range, float det, float mode, double sr)
        {
            thr = thrDb; R = juce::jmax (0.1f, range);
            det = juce::jlimit (0.0f, 100.0f, det); mode = juce::jlimit (0.0f, 100.0f, mode);
            active = det > 0.5f;
            const double fd = juce::jmin (20000.0, 2488.35 * std::pow (4801.32 / 2488.35, (100.0 - det) / 50.0));
            detOff = det < 50.0f ? (50.0f - det) / 50.0f * 52.0f : 0.0f;
            sh[0].set (true, fd, 0.5412, sr); sh[1].set (true, fd, 1.3066, sr);
            ll[0].set (false, 2217.5, 0.5412, sr); ll[1].set (false, 2217.5, 1.3066, sr);
            xl.set (false, fd * 0.2205, 0.7071, sr); tl.set (false, 10000.0, 0.7071, sr);
            // v0.9.8: la reducción es un estante agudo dinámico que arranca cerca de donde se detectan las eses
            // (antes bajaba casi todo desde ~1 kHz y la voz entera "se hundía" en cada ese)
            const double wS = 6.283185307 * juce::jmin (fd * 0.75, 0.45 * sr) / sr, wT = 6.283185307 * juce::jmin (9000.0, 0.45 * sr) / sr;
            shC[0] = (float) std::cos (wS); shC[1] = (float) (std::sin (wS) / 0.7071);
            shC[2] = (float) std::cos (wT); shC[3] = (float) (std::sin (wT) / 0.7071);
            m = mode <= 50.0f ? 1.5329f + (1.0f - 1.5329f) * (mode / 50.0f) : 1.0f + (0.5073f - 1.0f) * ((mode - 50.0f) / 50.0f);
            tilt = mode <= 50.0f ? 0.1095f * (mode / 50.0f) : 0.1095f + (0.2767f - 0.1095f) * ((mode - 50.0f) / 50.0f);
            auto co = [sr] (double ms) { return (float) (1.0 - std::exp (-1.0 / (ms * 1.0e-3 * sr))); };
            aE = co (1.561); aA = co (0.324); aR = co (12.923);
        }
        // procesa una muestra (todas las voces del estéreo juntas); deja en removed[] lo que se sacó (para ESCUCHAR)
        void process (float* s, int numCh, float* removed)
        {
            float hp2 = 0.0f, lp2 = 0.0f, h1[2] {}, h2[2] {};
            for (int c = 0; c < numCh; ++c)
            {
                const float a = sh[1].p (sh[0].p (s[c], c), c);  hp2 = juce::jmax (hp2, a * a);
                const float l = ll[1].p (ll[0].p (s[c], c), c);  lp2 = juce::jmax (lp2, l * l);
                h1[c] = s[c] - xl.p (s[c], c);
                h2[c] = s[c] - tl.p (s[c], c);
            }
            env += aE * (hp2 - env); lenv += aE * (lp2 - lenv);
            float tgt = 0.0f;
            if (active)
            {
                const float rr = 10.0f * std::log10 ((env + 1.0e-20f) / (lenv + 1.0e-20f));
                const float wsib = 1.0f / (1.0f + std::exp (-(rr - 4.2f) / 1.2f));      // ¿es una ese? (la zona alta manda)
                const float e = 10.0f * std::log10 (env + 1.0e-20f) - thr - detOff;
                const float sp = 5.835f * std::log1p (std::exp (juce::jmin (60.0f, (e - 6.84f) / 5.835f)));
                const float u = 32.2966f * sp / R;
                tgt = wsib * R * u / std::pow (1.0f + std::pow (u, 0.3888f), 1.0f / 0.3888f);
            }
            gr += (tgt > gr ? aA : aR) * (tgt - gr);
            juce::ignoreUnused (h1, h2);
            const float d1 = -gr * m * (1.0f - tilt), d2 = -gr * m * 2.0f * tilt;
            // coeficientes del estante agudo (RBJ) con la ganancia del momento; la frecuencia está fija
            auto shelf = [] (float dB, float cw, float sq, float* k)
            {
                const float A = std::pow (10.0f, dB / 40.0f), am = A - 1.0f, ap = A + 1.0f, beta = std::sqrt (A) * sq, amc = am * cw;
                const float a0 = ap - amc + beta, ia = 1.0f / a0;
                k[0] = A * (ap + amc + beta) * ia; k[1] = -2.0f * A * (am + ap * cw) * ia; k[2] = A * (ap + amc - beta) * ia;
                k[3] = 2.0f * (am - ap * cw) * ia; k[4] = (ap - amc - beta) * ia;
            };
            float k1[5], k2[5];
            const bool on1 = d1 < -0.001f, on2 = d2 < -0.001f;
            if (on1) shelf (d1, shC[0], shC[1], k1);
            if (on2) shelf (d2, shC[2], shC[3], k2);
            for (int c = 0; c < numCh; ++c)
            {
                float out = s[c];
                auto run = [&out] (const float* k, float* z) { const float y = k[0] * out + z[0]; z[0] = k[1] * out - k[3] * y + z[1]; z[1] = k[2] * out - k[4] * y; out = y; };
                if (on1) run (k1, sz[c][0]); else { const float y = out + sz[c][0][0]; sz[c][0][0] = sz[c][0][1]; sz[c][0][1] = 0.0f; out = y; }
                if (on2) run (k2, sz[c][1]); else { const float y = out + sz[c][1][0]; sz[c][1][0] = sz[c][1][1]; sz[c][1][1] = 0.0f; out = y; }
                if (removed != nullptr) removed[c] = s[c] - out;
                s[c] = out;
            }
        }
        float grDb() const { return gr * m; }
    };

    // ---- compresor óptico (v0.9.1): medido contra un LA-2A Silver (UADx) con escalones de nivel, ráfagas de
    // ataque/liberación, barridos, distorsión y voz. Error medio: curva estática 0.5 dB, envolventes 0.9 dB,
    // voz 0.5 dB. PEAK REDUCTION y GAIN usan la escala del equipo (GAIN 30 ≈ +8 dB, cada paso ≈ 0.45 dB).
    //  - la celda (panel EL + fotorresistencia) mira la SALIDA del atenuador (realimentación), con una ley de
    //    conductancia muy empinada que se ablanda cuando comprime mucho: ≈ 4:1 en COMPRESS
    //  - LIMIT suma un poco de la entrada a la cadena lateral: queda plano y hasta baja con señales muy fuertes
    //  - la cadena lateral escucha menos los agudos (como el equipo: los agudos se comprimen un poco menos)
    //  - dos celdas: una rápida (~16 ms) y una lenta que tarda en entrar (~190 ms) y suelta en ~0.1 s
    //  - 2da armónica de la válvula de entrada (≈ -52 dB a -12 dBFS) y salida casi limpia
    struct Opto
    {
        struct Params { float S = 1.0f, lam = 0.0f, mk = 1.0f, aEu = 0.1f, aEd = 0.01f, aAt = 0.001f, aRf = 0.001f, aAtS = 0.0001f,
                        sMin = 0.01f, sMax = 0.1f, mU = 0.0f, mD = 0.0f, lpA = 0.1f, scE = 0.0f, nrm = 1.0f, dcA = 0.001f, sr = 48000.0f; };
        static constexpr float kA = 0.24156f;      // 10^-0.6169
        static constexpr float kGam = 6.8114f, kB = 0.030115f /* 10^-1.5214 */, kBeta = 0.7312f, kW = 0.521f, kH2 = 0.02f, kMemRef = 0.527f;
        static Params make (float peak, float gainKnob, int mode, float sr)
        {
            Params p; const bool lim = mode == 1;
            const float pr = juce::jlimit (0.0f, 100.0f, peak);
            p.S = juce::Decibels::decibelsToGain (4.3559f + 0.35682f * pr + 0.0013394f * pr * pr + (lim ? 0.2439f : 0.0f));
            p.lam = lim ? 0.04683f : 0.0f;
            p.mk = juce::Decibels::decibelsToGain (7.943f + 0.4515f * (juce::jlimit (0.0f, 100.0f, gainKnob) - 30.0f));
            auto co = [sr] (float sec) { return 1.0f - std::exp (-1.0f / (sec * sr)); };
            p.aEu = co (0.0000742f); p.aEd = co (0.0010447f);
            p.aAt = co (0.023366f);  p.aRf = co (0.016253f);  p.aAtS = p.aAt * 0.1254f;
            p.sMin = 0.0034056f; p.sMax = 0.10306f;
            p.mU = co (3.366f); p.mD = co (1229.8f);
            p.lpA = 1.0f - std::exp (-6.2831853f * juce::jmin (666.77f, 0.45f * sr) / sr); p.scE = 0.46994f;
            {   // el filtro de la cadena lateral se normaliza a 1 kHz
                const float wc = 6.2831853f * 1000.0f / sr, q = 1.0f - p.lpA;
                const float re = 1.0f - q * std::cos (wc), im = q * std::sin (wc), den = re * re + im * im;
                const float hr = p.lpA * re / den, hi = -p.lpA * im / den;
                const float r = 1.0f - p.scE * (1.0f - hr), i = p.scE * hi;
                p.nrm = 1.0f / std::sqrt (r * r + i * i);
            }
            p.dcA = 1.0f - std::exp (-6.2831853f * 5.0f / sr);
            p.sr = sr;
            return p;
        }
        float gr = 0.0f, g = 1.0f, el = 0.0f, cF = 0.0f, cS = 0.0f, mem = 0.0f, lp[2] {}, dc[2] {};
        Os2 os[2];
        float mkS = -1.0f;
        void reset() { gr = el = cF = cS = mem = 0.0f; g = 1.0f; for (int c = 0; c < 2; ++c) lp[c] = dc[c] = 0.0f; for (auto& o : os) o = {}; }
        void process (float* s, int numCh, const Params& p)
        {
            if (mkS < 0.0f) mkS = p.mk;
            mkS += 0.0005f * (p.mk - mkS);   // GAIN suavizado (~40 ms a 48 kHz)
            float a[2] = { 0.0f, 0.0f }, drv = 0.0f;
            for (int c = 0; c < numCh; ++c)
            {
                const float xs = s[c] + kH2 * s[c] * s[c];        // válvula de entrada
                a[c] = xs * g;                                    // atenuador óptico
                lp[c] += p.lpA * (a[c] - lp[c]);
                drv = juce::jmax (drv, std::abs ((a[c] - p.scE * (a[c] - lp[c])) * p.nrm + p.lam * xs));
            }
            const float d = drv * p.S;
            el += (d > el ? p.aEu : p.aEd) * (d - el);
            const float v = std::pow (el + 1.0e-9f, kGam);
            const float G = juce::jmin (1.0e5f, kA * v / std::pow (1.0f + kB * v, kBeta));
            const float on = juce::jlimit (0.0f, 1.0f, gr / kMemRef);
            mem += (on > mem ? p.mU : p.mD) * (on - mem);
            const float aRs = 1.0f / ((p.sMin + (p.sMax - p.sMin) * mem) * p.sr);
            cF += (G > cF ? p.aAt : p.aRf) * (G - cF);
            cS += (G > cS ? p.aAtS : aRs) * (G - cS);
            g = 1.0f / (1.0f + kW * cF + (1.0f - kW) * cS);
            gr = -juce::Decibels::gainToDecibels (g, -100.0f);
            for (int c = 0; c < numCh; ++c)
            {
                float xd;
                const float v2 = os[c].process (a[c] * mkS, [] (float u) { return std::tanh (u * 0.5f) * 2.0f; }, xd);
                dc[c] += p.dcA * (v2 - dc[c]);
                s[c] = v2 - dc[c];
            }
        }
    };

    inline float lowFreqHz(int i)     { static const float f[4] = { 20.0f, 30.0f, 60.0f, 100.0f }; return f[juce::jlimit(0, 3, i)]; }
    inline float hiBoostHz(int i)     { static const float f[7] = { 3000.0f, 4000.0f, 5000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f }; return f[juce::jlimit(0, 6, i)]; }
    inline float hiAttenHz(int i)     { static const float f[3] = { 5000.0f, 10000.0f, 20000.0f }; return f[juce::jlimit(0, 2, i)]; }

    inline C::Ptr deessBand(double sr, float freq)
    {
        return C::makeBandPass(sr, juce::jmin(freq, (float) (0.45 * sr)), 1.4f);
    }

    // Ajustes del EQ tipo Pultec: las perillas tal cual (0..10) y las frecuencias elegidas.
    struct PultecSettings { float v[8]; };   // lowF, lowBoost, lowAtten, hiF, hiBoost, bandwidth, hiAttF, hiAtten
    constexpr int kPultBands = 6;

    inline PultecSettings pultecSettings(int lowIdx, float lowBoost, float lowAtten, int hiIdx, float hiBoost,
                                         float bandwidth, int attIdx, float hiAtten)
    {
        PultecSettings s;
        s.v[0] = lowFreqHz(lowIdx);
        s.v[1] = juce::jlimit(0.0f, 10.0f, lowBoost);
        s.v[2] = juce::jlimit(0.0f, 10.0f, lowAtten);
        s.v[3] = hiBoostHz(hiIdx);
        s.v[4] = juce::jlimit(0.0f, 10.0f, hiBoost);
        s.v[5] = juce::jlimit(0.0f, 10.0f, bandwidth);
        s.v[6] = hiAttenHz(attIdx);
        s.v[7] = juce::jlimit(0.0f, 10.0f, hiAtten);
        return s;
    }

    // v0.9.1: curvas medidas contra un EQP-1A (UADx) con barridos, una por una (error < 0.1 dB en graves y en la
    // atenuación de agudos, < 0.5 dB en el refuerzo de agudos). Las curvas del Pultec son muy anchas: los graves
    // empiezan a subir ya desde ~1 kHz, por eso no alcanza con un shelf común.
    // 0 = refuerzo de graves, 1 = atenuación de graves, 2 = pozo cuando se usan los dos (el "truco Pultec"),
    // 3/4 = refuerzo de agudos (campana principal + falda ancha), 5 = atenuación de agudos
    inline void pultecCoeffs(double sr, const PultecSettings& s, C::Ptr (&out)[kPultBands])
    {
        auto g = [](float db) { return juce::Decibels::decibelsToGain(db); };
        const float nyq = (float) (0.45 * sr);
        auto amt = [](float k) { return std::pow(juce::jmax(0.0f, k) * 0.1f, 0.96f); };   // perilla 0..10 -> 0..1 (casi lineal en dB)
        auto spread = [](float k) { return std::pow(10.0f / juce::jlimit(1.0f, 10.0f, k), 0.55f); };   // con poca perilla la curva queda más arriba
        const float fL = s.v[0], kB = s.v[1], kA = s.v[2];
        const float rB = fL > 80.0f ? 3.38f : 2.40f;
        out[0] = C::makeLowShelf(sr, juce::jmin(fL * rB * spread(kB), nyq), 0.449f + 0.0077f * (10.0f - juce::jmax(kB, 0.0f)), g(16.52f * amt(kB)));
        const float w = juce::jlimit(0.0f, 1.0f, kB * 0.1f);                         // cuánto interactúan los dos circuitos
        out[1] = C::makeLowShelf(sr, juce::jmin(fL * 4.10f * spread(kA), nyq), 0.428f, g(-20.26f * amt(kA) * (1.0f - w)));
        out[2] = C::makePeakFilter(sr, juce::jmin(fL * 8.04f, nyq), 0.62f, g(-8.13f * amt(kA) * w));
        // agudos: el ancho (0 = agudo, 10 = ancho) mezcla las dos curvas medidas
        const float fH = s.v[3], b = s.v[5] * 0.1f, kH = amt(s.v[4]);
        auto lg = [b](float a0, float a1) { return a0 * std::pow(a1 / a0, b); };
        auto ln = [b](float a0, float a1) { return a0 + (a1 - a0) * b; };
        out[3] = C::makePeakFilter(sr, juce::jmin(fH * lg(0.9135f, 0.7793f), nyq), lg(0.942f, 0.579f), g(ln(7.05f, 1.90f) * kH));
        out[4] = C::makePeakFilter(sr, juce::jmin(fH * 1.40f, nyq), lg(0.196f, 0.134f), g(ln(12.53f, 9.40f) * kH));
        out[5] = C::makeHighShelf(sr, juce::jmin(s.v[6] * 0.362f, nyq), 0.43f, g(-19.14f * amt(s.v[7])));
    }
    inline void pultecRaw(double sr, const PultecSettings& s, Bq5 (&out)[kPultBands])   // igual que pultecCoeffs, sin reservar memoria
    {
        auto g = [](float db) { return juce::Decibels::decibelsToGain(db); };
        const float nyq = (float) (0.45 * sr);
        auto amt = [](float k) { return std::pow(juce::jmax(0.0f, k) * 0.1f, 0.96f); };   // perilla 0..10 -> 0..1 (casi lineal en dB)
        auto spread = [](float k) { return std::pow(10.0f / juce::jlimit(1.0f, 10.0f, k), 0.55f); };   // con poca perilla la curva queda más arriba
        const float fL = s.v[0], kB = s.v[1], kA = s.v[2];
        const float rB = fL > 80.0f ? 3.38f : 2.40f;
        out[0] = bqShelf(sr, juce::jmin(fL * rB * spread(kB), nyq), 0.449f + 0.0077f * (10.0f - juce::jmax(kB, 0.0f)), g(16.52f * amt(kB)), false);
        const float w = juce::jlimit(0.0f, 1.0f, kB * 0.1f);                         // cuánto interactúan los dos circuitos
        out[1] = bqShelf(sr, juce::jmin(fL * 4.10f * spread(kA), nyq), 0.428f, g(-20.26f * amt(kA) * (1.0f - w)), false);
        out[2] = bqPeakRbj(sr, juce::jmin(fL * 8.04f, nyq), 0.62f, g(-8.13f * amt(kA) * w));
        // agudos: el ancho (0 = agudo, 10 = ancho) mezcla las dos curvas medidas
        const float fH = s.v[3], b = s.v[5] * 0.1f, kH = amt(s.v[4]);
        auto lg = [b](float a0, float a1) { return a0 * std::pow(a1 / a0, b); };
        auto ln = [b](float a0, float a1) { return a0 + (a1 - a0) * b; };
        out[3] = bqPeakRbj(sr, juce::jmin(fH * lg(0.9135f, 0.7793f), nyq), lg(0.942f, 0.579f), g(ln(7.05f, 1.90f) * kH));
        out[4] = bqPeakRbj(sr, juce::jmin(fH * 1.40f, nyq), lg(0.196f, 0.134f), g(ln(12.53f, 9.40f) * kH));
        out[5] = bqShelf(sr, juce::jmin(s.v[6] * 0.362f, nyq), 0.43f, g(-19.14f * amt(s.v[7])), true);
    }
}

class OhRightVoxAudioProcessor : public juce::AudioProcessor
{
public:
    std::atomic<float> lvlMatchDb { 0.0f };   // compensación actual de IGUALAR NIVEL (para mostrarla)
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
    static bool isMatchParam(const juce::String& id);
    std::vector<std::pair<juce::String, float>> matchSnapshot();
    void restoreMatch(const std::vector<std::pair<juce::String, float>>& v);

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
    float lmPin = 0.0f, lmPout = 0.0f, lmDb = 0.0f; double lmEi = 0.0, lmEo = 0.0; int lmAcc = 0; bool lmInit = false; float lmT = 0.0f;   // IGUALAR NIVEL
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
    float busLp[2] = {};   // BUS-4K: filtro de la cadena lateral
    static constexpr int kPCache = 400; const char* pCacheId[kPCache] {}; std::atomic<float>* pCacheV[kPCache] {}; int pCacheN = 0;
    float vtInS = 1.0f, vxGainS = 1.0f, revLoCache = -1.0f, revHiCache = -1.0f;   // ganancias suavizadas (sin clics)
    float vxGr = 0.0f, vxMs = 0.0f, vxDet = -160.0f, vxWinCur = -160.0f, vxWinPrev = -160.0f, vxGateDb = 0.0f, vxLim = 1.0f; int vxGateHold = 0, vxHold = 0;   // VOX-1
    // VARI-MU
    float vmEnv = 0.0f, vmGr = 0.0f, vmGrSlow = 0.0f, vmGrSlow2 = 0.0f;
    orvdsp::AdaaTanh adaaVm[2];
    // AIR
    Filter airMidF[2], airHiF[2];
    Filter airExcLp[2][2]; float airGmS = 0.0f, airGhS = 0.0f;   // AIR: entrada del excitador limitada a < 7 kHz (sin aliasing)
    float airEnvM = 0.0f, airEnvH = 0.0f, airEnvF = 0.0f; Filter airExcF[2];
    orvdsp::AdaaTanh adaaAir[2][2];
    // RESO
    static constexpr int resoN = 14;
    Filter resoBp[2][resoN];
    float resoEnv[resoN] = {}, resoGr[resoN] = {}, resoRef = 0.0f;
    float resoCache[2] = { -1.0f, -1.0f };

    void updateEq(const float (&v)[44]);
    void applyEqCoeffs(const float* v, bool rebuild);
    void stepEqSmooth(int n);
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
    float eqTgt[44] = {}, eqSm[44] = {};   // EQ: valores pedidos y valores suavizados (las perillas se mueven sin clics)
    bool eqMoving = false; int eqCountdown = 0;
    Filter hpfX[2][3];   // etapas extra del corte de graves (24 y 48 dB/oct)
    int hpfStages = 1;
    float laMs = 0.0f, laSlow = 0.0f, laMem = 0.0f, laHp[2] = {};
    float vtDc[2][2] = {};
    float state1176 = 0.0f, stF1176 = 0.0f, stS1176 = 0.0f, stateLA = 0.0f;
    orvdsp::Fet76 fetMain, fetNy;
    orvdsp::Opto opto;   // reducción de ganancia actual (dB)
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
    juce::dsp::LinkwitzRileyFilter<float> dsXo;
    orvdsp::SolaShifter pitchSh;
    float dFull = 0.0f;   // MULTI: nivel de toda la voz
    static constexpr int kMaxOs = 7;   // saturadores sobremuestreados posibles en la cadena (latencia fija)
    std::vector<float> compBuf[4]; int compW = 0, compCur = -1, compPrev = -1; float compX = 1.0f;
    float modFade[32]; float modTgt[32] {}; float outGainSm = -1.0f, inGainSm = -1.0f;   // fundidos al prender/apagar y perillas suaves
    Filter matchF[2][10]; float matchCache[11] = { -99.0f };    // de-esser: corte de bandas que suma plano
    float dsE = 0.0f, dsB = 0.0f;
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
    orvdsp::Sib sib;
    float sibCache[5] = { -1.0e9f, 0, 0, 0, 0 };
    Filter boxyBand[2], harshBand[2];      // de-esser: CAJA y FILO
    float dynEnv[3] = {}, dynState[2] = {};
    float deessCache = -1.0f, deessEnv = 0.0f, deessState = 0.0f;

    // EQ tipo Pultec (al final de la cadena)
    Filter pultF[orvdsp::kPultBands][2];
    orvdsp::PultecSettings pultTgt, pultSm; bool pultMoving = false; int pultCountdown = 0;
    void stepPultSmooth(int n);
    float pultCache[8] = {};

    // noise gate
    float gateEnv = 0.0f, gateGain = 1.0f;
    bool gateOpen = false;
    int gateHold = 0;

    // delay
    std::vector<float> delayBuf[2];
    int delaySize = 0, delayWrite = 0;
    float fbLp[2] = { 0.0f, 0.0f };
    std::vector<float> olBuf[2], olDry[2], olMinBuf, olBox; double olBoxSum = 0.0; int olLen = 48, olPos = 0;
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
