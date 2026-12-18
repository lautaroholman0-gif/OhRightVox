#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Estética v0.9 "Niebla": fondo blanco con niebla, tinta gris oscura y controles hechos de partículas.
namespace pui
{
    inline juce::Font mono (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
    }

    // paleta clara: "white(a)" quedó como nombre histórico = la TINTA de la interfaz con transparencia
    const juce::Colour kInk   { 0xff16181b };
    const juce::Colour kPaper { 0xffe9ebed };   // fondo
    const juce::Colour kCard  { 0xfff7f8f9 };   // paneles / perillas
    const juce::Colour kGold  { 0xffb8873e };   // dorado del visor: lo activo y MI VOZ
    inline juce::Colour white (float a) { return kInk.withAlpha (juce::jlimit (0.0f, 1.0f, a)); }

    // ruido determinístico (las partículas no "tiemblan" al repintar si no cambia el valor)
    struct Rng
    {
        uint32_t s;
        explicit Rng (uint32_t seed) : s (seed * 2654435761u + 12345u) {}
        float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / 16777216.0f; }
        float gauss() { return (next() + next() + next() + next() - 2.0f) * 0.5f; }
    };

    inline void dot (juce::Graphics& g, float x, float y, float a, float sz = 1.0f)
    {
        g.setColour (white (a));
        g.fillRect (x, y, sz, sz);
    }

    inline void text (juce::Graphics& g, const juce::String& s, float x, float y, float h, float a,
                      juce::Justification j = juce::Justification::centred, bool bold = false, float w = 200.0f)
    {
        g.setFont (mono (h, bold));
        g.setColour (white (a));
        juce::Rectangle<float> r (x, y - h, w, h * 1.6f);
        if (j == juce::Justification::centred) r = r.withX (x - w * 0.5f);
        else if (j == juce::Justification::centredRight) r = r.withX (x - w);
        g.drawText (s, r, j, false);
    }

    //==============================================================================
    // Perilla de partículas: el arco se llena de puntitos hasta el valor; escala con los números del original.
    class PKnob : public juce::Slider
    {
    public:
        PKnob (juce::String nameIn, juce::StringArray scaleIn, float startDeg = -225.0f, float sweepDeg = 270.0f)
            : name (std::move (nameIn)), scale (std::move (scaleIn)), a0 (startDeg), sweep (sweepDeg)
        {
            setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setVelocityBasedMode (false);
            setMouseDragSensitivity (220);
        }

        // doble clic = valor por defecto · Shift/Cmd al arrastrar = ajuste fino · la ruedita también mueve
        void setDefaultFrom (juce::RangedAudioParameter& prm) { setDoubleClickReturnValue (true, prm.convertFrom0to1 (prm.getDefaultValue())); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            fine = e.mods.isShiftDown() || e.mods.isCommandDown();
            setMouseDragSensitivity (fine ? 1400 : 220);
            juce::Slider::mouseDown (e);
        }
        void mouseUp (const juce::MouseEvent& e) override { juce::Slider::mouseUp (e); fine = false; setMouseDragSensitivity (220); }
        bool fine = false;

        bool stepped = false;        // por pasos: resalta el número elegido
        float radiusScale = 1.0f;
        std::function<juce::String (double)> valueText;

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            const float labH = 34.0f;
            const float r = juce::jmin (b.getWidth() * 0.5f - 26.0f, (b.getHeight() - labH) * 0.5f - 20.0f) * radiusScale;
            const float cx = b.getCentreX(), cy = b.getY() + (b.getHeight() - labH) * 0.5f;
            const float s0 = juce::degreesToRadians (a0), s1 = s0 + juce::degreesToRadians (sweep);
            const double norm = valueToProportionOfLength (getValue());
            const float av = s0 + (s1 - s0) * (float) norm;
            Rng rng ((uint32_t) (getName().hashCode() + (int) (norm * 1000.0)));

            // cuerpo de la perilla: blanco mate con sombra suave (estética Niebla)
            {
                const float fr = r * 0.86f;
                juce::ColourGradient sh (kInk.withAlpha (0.16f), cx, cy + fr * 0.25f, kInk.withAlpha (0.0f), cx, cy + fr * 0.25f + fr * 1.25f, true);
                g.setGradientFill (sh); g.fillEllipse (cx - fr * 1.25f, cy + fr * 0.25f - fr * 1.25f, fr * 2.5f, fr * 2.5f);
                juce::ColourGradient face (juce::Colours::white, cx, cy - fr, kCard.darker (0.04f), cx, cy + fr, false);
                g.setGradientFill (face); g.fillEllipse (cx - fr, cy - fr, fr * 2, fr * 2);
                g.setColour (white (0.12f)); g.drawEllipse (cx - fr, cy - fr, fr * 2, fr * 2, 1.0f);
            }

            const int n = scale.size();
            int sel = -1;
            if (stepped && n > 1) sel = juce::roundToInt (norm * (n - 1));
            for (int i = 0; i < n; ++i)
            {
                const float a = n > 1 ? s0 + (s1 - s0) * (float) i / (float) (n - 1) : s0;
                const bool on = i == sel;
                const float dx = std::cos (a), dy = std::sin (a);
                dot (g, cx + (r + 7) * dx - (on ? 1.5f : 0.5f), cy + (r + 7) * dy - (on ? 1.5f : 0.5f), on ? 1.0f : 0.6f, on ? 3.0f : 1.6f);
                if (scale[i].isNotEmpty())
                    text (g, scale[i], cx + (r + 19) * dx, cy + (r + 19) * dy + 4, 9.0f, on ? 1.0f : 0.5f, juce::Justification::centred, on, 40.0f);
                if (on)
                    for (int k = 0; k < 70; ++k)
                        dot (g, cx + (r + 7) * dx + rng.gauss() * 4.0f, cy + (r + 7) * dy + rng.gauss() * 4.0f, rng.next());
            }

            // arco del valor en dorado (con un poco de polvo de partículas alrededor)
            if (! stepped && norm > 0.001)
            {
                juce::Path arc; arc.addCentredArc (cx, cy, r, r, 0.0f, s0 + juce::MathConstants<float>::halfPi, av + juce::MathConstants<float>::halfPi, true);
                g.setColour (kGold); g.strokePath (arc, juce::PathStrokeType (r > 30 ? 2.6f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                const int cnt = (int) (160.0f * (float) norm * r / 40.0f);
                for (int i = 0; i < cnt; ++i)
                {
                    const float a = s0 + (av - s0) * rng.next(), rr = r + rng.gauss() * 4.0f;
                    g.setColour (kGold.withAlpha (0.15f + 0.5f * rng.next())); g.fillRect (cx + rr * std::cos (a), cy + rr * std::sin (a), 1.0f, 1.0f);
                }
            }
            g.setColour (white (0.95f));
            g.drawLine (cx + r * 0.18f * std::cos (av), cy + r * 0.18f * std::sin (av), cx + r * 0.74f * std::cos (av), cy + r * 0.74f * std::sin (av), r > 30 ? 2.6f : 2.0f);

            text (g, name, cx, b.getBottom() - 18.0f, 10.0f, 0.85f, juce::Justification::centred, true, b.getWidth() + 40);
            const auto vt = valueText ? valueText (getValue()) : getTextFromValue (getValue());
            text (g, vt, cx, b.getBottom() - 3.0f, 12.0f, 1.0f, juce::Justification::centred, true, b.getWidth() + 40);
        }

    private:
        juce::String name;
        juce::StringArray scale;
        float a0, sweep;
    };

    //==============================================================================
    // Botón de texto: encendido = relleno de partículas.
    class PButton : public juce::Button
    {
    public:
        explicit PButton (const juce::String& t) : juce::Button (t)
        {
            setClickingTogglesState (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            const bool on = getToggleState();
            if (on)
            {
                g.setColour (kInk); g.fillRoundedRectangle (b, 4.0f);
            }
            else
            {
                g.setColour (white (over ? 0.6f : 0.3f));
                g.drawRect (b, 1.0f);
            }
            g.setFont (mono (10.5f, on));
            g.setColour (white (over ? 0.95f : 0.65f));
            if (on) g.setColour (kCard);
            g.drawText (getButtonText(), b, juce::Justification::centred);
        }
    };

    //==============================================================================
    // Grupo de opciones (una sola elegida) conectado a un parámetro de tipo choice.
    class PChoice : public juce::Component
    {
    public:
        PChoice (juce::RangedAudioParameter& p, juce::StringArray labelsIn, bool vertical = false)
            : param (p), labels (std::move (labelsIn)), vert (vertical),
              attach (p, [this] (float) { repaint(); })
        {
            attach.sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        void paint (juce::Graphics& g) override
        {
            const int n = labels.size(); if (n == 0) return;
            const int sel = juce::roundToInt (param.convertFrom0to1 (param.getValue()));
            for (int i = 0; i < n; ++i)
            {
                auto r = cell (i).reduced (2.0f);
                if (i == sel)
                {
                    g.setColour (kInk); g.fillRoundedRectangle (r, 4.0f);
                }
                else { g.setColour (white (0.3f)); g.drawRect (r, 1.0f); }
                g.setFont (mono (10.5f, i == sel));
                g.setColour (i == sel ? kCard : white (0.6f));
                g.drawText (labels[i], r, juce::Justification::centred);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < labels.size(); ++i)
                if (cell (i).contains (e.position)) { attach.setValueAsCompleteGesture ((float) i); repaint(); }
        }
    private:
        juce::Rectangle<float> cell (int i) const
        {
            auto b = getLocalBounds().toFloat();
            const int n = labels.size();
            return vert ? juce::Rectangle<float> (b.getX(), b.getY() + b.getHeight() * i / n, b.getWidth(), b.getHeight() / n)
                        : juce::Rectangle<float> (b.getX() + b.getWidth() * i / n, b.getY(), b.getWidth() / n, b.getHeight());
        }
        juce::RangedAudioParameter& param;
        juce::StringArray labels;
        bool vert;
        juce::ParameterAttachment attach;
    };

    //==============================================================================
    // VU de aguja (reducción de ganancia), hecho de líneas y partículas.
    class PVu : public juce::Component
    {
    public:
        PVu (juce::String lab, juce::StringArray sc, float maxDbIn) : label (std::move (lab)), scale (std::move (sc)), maxDb (maxDbIn) {}
        // vintage = cara de VU real (1176 / LA-2A): escala -20..+3 VU, la aguja descansa en 0 y cae con la reducción
        bool vintage = false; juce::String brand;
        void setDb (float db)
        {
            // balística de VU (ANSI C16.5): aguja con masa y resorte, ~300 ms al 99 %, sobrepico ~1,5 %
            const float wn = 13.0f, z = 0.78f, dt = (1.0f / 30.0f) / 8.0f;
            for (int i = 0; i < 8; ++i) { const float acc = wn * wn * (db - value) - 2.0f * z * wn * vel; vel += acc * dt; value += vel * dt; }
            value = juce::jlimit (-2.0f, maxDb + 4.0f, value);
            repaint();
        }
        static float vuPos (float dbVu) { return std::pow (10.0f, (juce::jlimit (-24.0f, 3.5f, dbVu) - 3.0f) / 20.0f); }   // posición real de un VU (lineal en tensión)
        void paintVintage (juce::Graphics& g)
        {
            auto b = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (kCard); g.fillRoundedRectangle (b, 6.0f); g.setColour (white (0.14f)); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
            auto f = b.reduced (7.0f);
            juce::ColourGradient cg (juce::Colours::white, f.getCentreX(), f.getY(), juce::Colour (0xfff1efea), f.getCentreX(), f.getBottom(), false);
            g.setGradientFill (cg); g.fillRoundedRectangle (f, 3.0f);
            const float cx = f.getCentreX(), cy = f.getBottom() + f.getHeight() * 0.30f;
            const float r = juce::jmin (f.getHeight() * 0.95f, (f.getWidth() - 34.0f) / 1.18f - f.getHeight() * 0.15f);
            const float a0 = -juce::MathConstants<float>::pi * 0.70f, a1 = -juce::MathConstants<float>::pi * 0.30f;
            auto ang = [&] (float dbVu) { return a0 + (a1 - a0) * (vuPos (dbVu) - vuPos (-20.0f)) / (1.0f - vuPos (-20.0f)); };
            auto pt = [&] (float a, float rr) { return juce::Point<float> (cx + rr * std::cos (a), cy + rr * std::sin (a)); };
            const auto ink = kInk, red = kGold;
            // arco negro (-20..0) y rojo (0..+3)
            auto arc = [&] (float d0, float d1, juce::Colour c, float th)
            { juce::Path p; p.addCentredArc (cx, cy, r, r, 0.0f, ang (d0) + juce::MathConstants<float>::halfPi, ang (d1) + juce::MathConstants<float>::halfPi, true);
              g.setColour (c); g.strokePath (p, juce::PathStrokeType (th)); };
            arc (-20.0f, 0.0f, ink, 1.2f); arc (0.0f, 3.0f, red, 4.0f);
            g.setFont (juce::FontOptions (juce::jmax (8.0f, f.getHeight() * 0.085f)).withStyle ("Bold"));
            for (float d : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
            {
                const float a = ang (d); const bool hot = d > 0.0f;
                g.setColour (hot ? red : ink);
                g.drawLine (juce::Line<float> (pt (a, r), pt (a, r + f.getHeight() * 0.07f)), 1.2f);
                if (d == -2.0f) continue;
                const auto lp = pt (a, r + f.getHeight() * 0.15f);
                g.drawText (d > 0.0f ? "+" + juce::String ((int) d) : juce::String ((int) std::abs (d)), juce::Rectangle<float> (26.0f, 12.0f).withCentre (lp), juce::Justification::centred);
            }
            // escala de porcentaje de abajo (como el VU original)
            g.setFont (juce::FontOptions (juce::jmax (7.0f, f.getHeight() * 0.065f)));
            g.setColour (ink.withAlpha (0.75f));
            for (int pc : { 0, 20, 40, 60, 80, 100 })
            {
                const float d = pc == 0 ? -24.0f : 20.0f * std::log10 (pc / 100.0f);
                if (pc == 0) continue;
                const float a = ang (d);
                g.drawLine (juce::Line<float> (pt (a, r - 2.0f), pt (a, r - f.getHeight() * 0.06f)), 1.0f);
                g.drawText (juce::String (pc), juce::Rectangle<float> (24.0f, 10.0f).withCentre (pt (a, r - f.getHeight() * 0.13f)), juce::Justification::centred);
            }
            g.setColour (ink);
            g.setFont (juce::FontOptions (f.getHeight() * 0.14f).withStyle ("Bold"));
            g.drawText ("VU", juce::Rectangle<float> (60.0f, f.getHeight() * 0.16f).withCentre ({ cx, f.getY() + f.getHeight() * 0.66f }), juce::Justification::centred);
            g.setFont (juce::FontOptions (juce::jmax (7.0f, f.getHeight() * 0.06f)));
            g.drawText (brand, juce::Rectangle<float> (f.getWidth(), 12.0f).withCentre ({ cx, f.getY() + f.getHeight() * 0.80f }), juce::Justification::centred);
            // aguja: 0 VU = sin reducción; cae hacia la izquierda con la reducción
            const float a = ang (-value);
            g.setColour (ink); g.drawLine (juce::Line<float> (pt (a, f.getHeight() * 0.42f), pt (a, r + f.getHeight() * 0.05f)), 1.6f);
            // tapa del pivote (la sombra de abajo del original)
            g.setColour (kCard); g.fillRect (f.withTop (f.getBottom() - f.getHeight() * 0.12f));
            g.setColour (white (0.75f));
            g.setFont (juce::FontOptions (9.0f).withStyle ("Bold"));
            g.drawText (label + "   -" + juce::String (juce::jmax (0.0f, value), 1) + " dB", f.withTop (f.getBottom() - f.getHeight() * 0.12f), juce::Justification::centred);
            g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (f.withHeight (f.getHeight() * 0.22f), 3.0f);   // reflejo del vidrio
        }
        void paint (juce::Graphics& g) override
        {
            if (vintage) { paintVintage (g); return; }
            auto b = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (white (0.2f)); g.drawRect (b, 1.0f);
            const float cx = b.getCentreX(), cy = b.getBottom() + b.getHeight() * 0.1f, r = b.getHeight() * 0.82f;
            const float a0 = -juce::MathConstants<float>::pi * 0.78f, a1 = -juce::MathConstants<float>::pi * 0.22f;
            juce::Path arc; arc.addCentredArc (cx, cy, r, r, 0.0f, a0 + juce::MathConstants<float>::halfPi, a1 + juce::MathConstants<float>::halfPi, true);
            g.setColour (white (0.35f)); g.strokePath (arc, juce::PathStrokeType (1.0f));
            for (int i = 0; i < scale.size(); ++i)
            {
                const float a = a0 + (a1 - a0) * (float) i / (float) juce::jmax (1, scale.size() - 1);
                dot (g, cx + r * std::cos (a) - 1, cy + r * std::sin (a) - 1, 0.9f, 2.0f);
                text (g, scale[i], cx + (r + 13) * std::cos (a), cy + (r + 13) * std::sin (a) + 4, 9.0f, 0.55f, juce::Justification::centred, false, 30.0f);
            }
            // la aguja reposa a la derecha (0 dB de reducción) y cae hacia la izquierda
            const float t = 1.0f - juce::jlimit (0.0f, 1.0f, value / maxDb);
            const float a = a0 + (a1 - a0) * t;
            Rng rng (7);
            for (int i = 0; i < 380; ++i)
            {
                const float k = rng.next(), sp = (1.0f - k) * 3.5f;
                dot (g, cx + r * k * std::cos (a) + rng.gauss() * sp, cy + r * k * std::sin (a) + rng.gauss() * sp, 0.3f * rng.next());
            }
            g.setColour (white (0.95f));
            g.drawLine (cx, cy, cx + r * 1.02f * std::cos (a), cy + r * 1.02f * std::sin (a), 1.5f);
            text (g, label, cx, b.getBottom() - 8, 9.5f, 0.6f, juce::Justification::centred, false, b.getWidth());
            text (g, "-" + juce::String (value, 1) + " dB", b.getRight() - 6, b.getY() + 16, 10.0f, 0.85f, juce::Justification::centredRight, true, 80.0f);
        }
    private:
        juce::String label; juce::StringArray scale; float maxDb; float value = 0.0f, vel = 0.0f;
    };

    //==============================================================================
    // Escalera de LEDs de reducción, como la consola SSL: 1 2 3 4 6 8 10 14 20 dB
    class LedGr : public juce::Component
    {
    public:
        void setDb (float db)
        {
            value = db > value ? db : value + 0.25f * (db - value);   // sube al instante, baja suave
            peakHold = value >= peakHold ? (holdFrames = 24, value) : (--holdFrames > 0 ? peakHold : peakHold * 0.9f);
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            const int ns = juce::jmax (1, (int) steps.size());
            auto b = getLocalBounds().toFloat();
            g.setColour (kCard); g.fillRoundedRectangle (b, 6.0f);
            g.setColour (white (0.14f)); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
            auto in = b.reduced (18.0f, 14.0f);
            const float slot = in.getWidth() / (float) ns, ledW = slot * 0.62f, ledH = juce::jmin (in.getHeight() * 0.42f, 26.0f);
            for (int i = 0; i < ns && i < (int) steps.size(); ++i)
            {
                const float x = in.getX() + slot * ((float) i + 0.5f);
                const float st = steps[(size_t) i]; const bool lit = value >= st - 0.05f, held = ! lit && peakHold >= st - 0.05f;
                const auto c = i < ns * 4 / 9 ? juce::Colour (0xff3ddc6a) : (i < ns * 7 / 9 ? juce::Colour (0xffffc93c) : juce::Colour (0xffff3b30));
                auto led = juce::Rectangle<float> (ledW, ledH).withCentre ({ x, in.getY() + ledH * 0.5f + 2.0f });
                if (lit) { g.setColour (c.withAlpha (0.25f)); g.fillRoundedRectangle (led.expanded (4.0f), 6.0f); }
                g.setColour (lit ? c : (held ? c.withAlpha (0.45f) : c.withAlpha (0.16f)));
                g.fillRoundedRectangle (led, 3.0f);
                g.setColour (white (lit ? 0.9f : 0.5f));
                g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
                g.drawText (juce::String ((int) steps[(size_t) i]), juce::Rectangle<float> (slot, 14.0f).withCentre ({ x, led.getBottom() + 14.0f }), juce::Justification::centred);
            }
            g.setColour (white (0.6f));
            g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
            g.drawText (title, in.withTop (in.getBottom() - 12.0f), juce::Justification::centredLeft);
            g.drawText ((value >= 0.05f ? "-" : "") + juce::String (juce::jmax (0.0f, value), 1) + " dB", in.withTop (in.getBottom() - 12.0f), juce::Justification::centredRight);
        }
        juce::String title { "GAIN REDUCTION  dB" };
        std::vector<float> steps { 1, 2, 3, 4, 6, 8, 10, 14, 20 };
    private:
        float value = 0.0f, peakHold = 0.0f; int holdFrames = 0;
    };

    //==============================================================================
    // De-esser: anillo de reducción alrededor de la perilla THRESHOLD. Se enciende con cada ese.
    class DsRing : public juce::Component
    {
    public:
        DsRing() { setInterceptsMouseClicks (false, false); }
        float cx = 0, cy = 0, radius = 100;   // centro y radio en coordenadas propias
        float maxDb = 12.0f;
        void setDb (float db)
        {
            db = juce::jmax (0.0f, db);
            value = db > value ? db : value + 0.22f * (db - value);   // sube al instante, baja suave
            peakHold = value >= peakHold ? (holdFrames = 30, value) : (--holdFrames > 0 ? peakHold : peakHold * 0.92f);
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            const float s0 = juce::degreesToRadians (-225.0f), s1 = juce::degreesToRadians (45.0f);
            const float hp = juce::MathConstants<float>::halfPi;
            auto arcTo = [&] (float a, float b, float r) { juce::Path p; p.addCentredArc (cx, cy, r, r, 0.0f, a + hp, b + hp, true); return p; };
            const float th = juce::jmax (6.0f, radius * 0.055f);
            g.setColour (white (0.07f));
            g.strokePath (arcTo (s0, s1, radius), juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            for (float d : { 3.0f, 6.0f, 9.0f, 12.0f })   // marcas de 3 en 3 dB
            {
                const float a = s0 + (s1 - s0) * juce::jmin (1.0f, d / maxDb);
                const float ca = std::cos (a), sa = std::sin (a);
                g.setColour (white (0.35f));
                g.drawLine (cx + (radius + th * 0.9f) * ca, cy + (radius + th * 0.9f) * sa, cx + (radius + th * 1.6f) * ca, cy + (radius + th * 1.6f) * sa, 1.0f);
                text (g, juce::String ((int) d), cx + (radius + th * 2.9f) * ca, cy + (radius + th * 2.9f) * sa + 3.0f, 9.0f, 0.45f, juce::Justification::centred, false, 30.0f);
            }
            const float fr = juce::jlimit (0.0f, 1.0f, value / maxDb);
            const auto red = juce::Colour (0xffd9534f);
            auto col = [&] (float f) { return f < 0.5f ? kGold : kGold.interpolatedWith (red, juce::jmin (1.0f, (f - 0.5f) * 2.0f)); };
            if (fr > 0.002f)
            {
                const float av = s0 + (s1 - s0) * fr;
                const auto c = col (fr);
                g.setColour (c.withAlpha (0.18f));
                g.strokePath (arcTo (s0, av, radius), juce::PathStrokeType (th * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (c);
                g.strokePath (arcTo (s0, av, radius), juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                Rng rng ((uint32_t) (frame++ * 2654435761u));
                const int cnt = (int) (260.0f * fr);
                for (int i = 0; i < cnt; ++i)   // polvo de partículas sobre lo encendido
                {
                    const float a = s0 + (av - s0) * rng.next(), rr = radius + rng.gauss() * th * 0.9f;
                    g.setColour (c.withAlpha (0.12f + 0.45f * rng.next())); g.fillRect (cx + rr * std::cos (a), cy + rr * std::sin (a), 1.2f, 1.2f);
                }
            }
            if (peakHold > 0.05f)
            {
                const float a = s0 + (s1 - s0) * juce::jlimit (0.0f, 1.0f, peakHold / maxDb);
                g.setColour (col (peakHold / maxDb));
                g.drawLine (cx + (radius - th) * std::cos (a), cy + (radius - th) * std::sin (a), cx + (radius + th) * std::cos (a), cy + (radius + th) * std::sin (a), 2.0f);
            }
            const float ty = cy + radius * 0.71f;
            text (g, juce::String (juce::CharPointer_UTF8 ("REDUCCIÓN")), cx, ty, 9.0f, 0.5f, juce::Justification::centred, true, 120.0f);
            text (g, (value >= 0.05f ? "-" : "") + juce::String (value, 1) + " dB", cx, ty + 15.0f, 12.0f, value >= 0.05f ? 1.0f : 0.5f, juce::Justification::centred, true, 120.0f);
        }
    private:
        float value = 0.0f, peakHold = 0.0f; int holdFrames = 0; uint32_t frame = 1;
    };

    //==============================================================================
    // Anillo reactivo a la voz: centro negro casi fijo, las partículas blancas respiran con cada banda.
    class Ring : public juce::Component
    {
    public:
        explicit Ring (OhRightVoxAudioProcessor& p) : proc (p), fft (11)
        {
            Rng rng (42);
            for (int i = 0; i < numP; ++i) { th[i] = rng.next() * 6.2831853f; base[i] = rng.gauss() * 1.7f; spd[i] = 0.3f + rng.next(); }
            setInterceptsMouseClicks (false, false);
        }
        bool small = false;
        juce::String centreText;

        void tick()
        {
            // últimas 2048 muestras de la entrada
            const int w = proc.livePos.load (std::memory_order_acquire);
            for (int i = 0; i < 2048; ++i)
            {
                int idx = w - 2048 + i; while (idx < 0) idx += OhRightVoxAudioProcessor::liveN;
                buf[(size_t) i] = proc.liveBuf[idx % OhRightVoxAudioProcessor::liveN] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / 2047.0f));
            }
            std::fill (buf.begin() + 2048, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            float rms = 0.0f;
            for (int k = 0; k < bands; ++k)
            {
                const int lo = (int) std::pow (2.0, 1.5 + 8.4 * k / bands), hi = juce::jmax (lo + 1, (int) std::pow (2.0, 1.5 + 8.4 * (k + 1) / bands));
                float m = 0.0f; for (int i = lo; i < hi && i < 1024; ++i) m = juce::jmax (m, buf[(size_t) i]);
                const float v = juce::jlimit (0.0f, 1.0f, std::log1p (m) / 4.0f - 0.12f);
                band[k] = juce::jmax (v, band[k] * 0.84f);
                rms += band[k];
            }
            level = juce::jmax (rms / bands, level * 0.9f);
            levelSlow += 0.04f * (level - levelSlow);
            punch = juce::jmax (punch * 0.82f, juce::jlimit (0.0f, 1.0f, (level - levelSlow) * 5.0f));   // golpes de voz
            float low = 0.0f; for (int k = 0; k < 10; ++k) low += band[k]; low *= 0.1f;
            lowLvl += 0.25f * (low - lowLvl);
            rot += 0.004f + 0.05f * level;   // gira más rápido cuando cantás
            if (rot > 6283.0f) rot -= 6283.0f;
            t += 1.0f / 30.0f;
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const int W = getWidth(), H = getHeight();
            if (W <= 0 || H <= 0) return;
            if (img.getWidth() != W || img.getHeight() != H) img = juce::Image (juce::Image::SingleChannel, W, H, true);
            img.clear (img.getBounds());
            {
                juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
                const float cx = W * 0.5f, cy = H * 0.5f;
                const float r0 = juce::jmin (W, H) * (small ? 0.30f : 0.26f);
                const float sc = r0 / 160.0f;
                const int n = small ? numP / 5 : numP;
                for (int i = 0; i < n; ++i)
                {
                    float a = std::fmod (th[i], 6.2831853f); if (a < 0) a += 6.2831853f;
                    const float m = std::abs (a / 3.14159265f - 1.0f);
                    const float bv = band[juce::jlimit (0, bands - 1, (int) (m * (bands - 1)))];
                    const float b = base[i];
                    const float ang = th[i] + t * 0.04f * spd[i] + rot * (0.6f + 0.4f * spd[i]);
                    const float wob = sc * (10.0f * lowLvl + 4.0f * level) * std::sin (3.0f * ang + t * 1.7f)      // se deforma con los graves
                                    + sc * 6.0f * level * std::sin (5.0f * ang - t * 2.3f);
                    const float burst = sc * punch * (20.0f + 70.0f * std::abs (b)) * (0.4f + 0.6f * spd[i] / 1.3f);   // explota hacia afuera en cada golpe
                    const float rad = (r0 + 16.0f * level * sc) + sc * (bv * 45.0f * std::abs (b) * 1.3f + b * (8.0f + 20.0f * bv)) + 3.0f * sc * std::sin (th[i] * 7.0f + t)
                                    + wob + burst;
                    const int x = (int) (cx + rad * std::cos (ang)), y = (int) (cy + rad * std::sin (ang));
                    if (x < 0 || y < 0 || x >= W || y >= H) continue;
                    auto* px = bd.getPixelPointer (x, y);
                    const int add = (int) (90.0f + 200.0f * bv);
                    *px = (juce::uint8) juce::jmin (255, (int) *px + add);
                }
            }
            g.setColour (kInk.withAlpha (0.92f));   // el mismo círculo de partículas, en tinta sobre la niebla
            g.drawImageAt (img, 0, 0, true);
            if (centreText.isNotEmpty())
                text (g, centreText, W * 0.5f, H * 0.5f + 4, small ? 8.0f : 10.0f, 0.5f, juce::Justification::centred, false, 120.0f);
        }

    private:
        OhRightVoxAudioProcessor& proc;
        juce::dsp::FFT fft;
        std::array<float, 4096> buf {};
        static constexpr int bands = 64, numP = 26000;
        float band[bands] {};
        float level = 0.0f, t = 0.0f, levelSlow = 0.0f, punch = 0.0f, lowLvl = 0.0f, rot = 0.0f;
        float th[numP], base[numP], spd[numP];
        juce::Image img;
    };
}
