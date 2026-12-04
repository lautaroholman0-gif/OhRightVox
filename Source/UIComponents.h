#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Todo lo visual de OhRightVox (diseño v2): colores, perillas, faders, VU, medidores y gráficos.
namespace orv
{
    namespace col
    {
        const juce::Colour bg       { 0xff000000 };
        const juce::Colour panelTop { 0xff0a0a0a };
        const juce::Colour panelBot { 0xff050505 };
        const juce::Colour well     { 0xff000000 };
        const juce::Colour border   { 0xff3a3a3a };
        const juce::Colour text     { 0xfff2f2f2 };
        const juce::Colour dim      { 0xff8a8a8a };
        const juce::Colour off      { 0xff4a4a4a };
        const juce::Colour teal     { 0xffffffff };   // v33: blanco (estética partículas)
        const juce::Colour magenta  { 0xffd0d0d0 };
        const juce::Colour amber    { 0xffe6e6e6 };
        const juce::Colour green    { 0xffcfcfcf };
        const juce::Colour red      { 0xffffffff };
        const juce::Colour coral    { 0xffbdbdbd };
        const juce::Colour ink      { 0xff111111 };
    }

    inline juce::Font font (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline void strokeGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w = 2.5f)
    {
        g.setColour (c.withAlpha (0.16f));
        g.strokePath (p, juce::PathStrokeType (w * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.interpolatedWith (juce::Colours::white, 0.82f));
        g.strokePath (p, juce::PathStrokeType (juce::jmax (1.2f, w * 0.62f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    inline juce::String formatFreq (float f)
    {
        return f >= 1000.0f ? juce::String (f / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz";
    }

    //==========================================================================
    class ORVLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        void drawLabel (juce::Graphics& g, juce::Label& l) override
        {
            if (dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr && l.findColour (juce::Label::textColourId).getBrightness() > 0.5f)   // los valores de paneles claros mantienen su estilo
            {
                auto b = l.getLocalBounds().toFloat().reduced (0.5f);
                g.setColour (juce::Colour (0xff09090c));
                g.fillRoundedRectangle (b, 4.0f);
                juce::ColourGradient in (juce::Colour (0xb0000000), 0.0f, b.getY(), juce::Colours::transparentBlack, 0.0f, b.getY() + 7.0f, false);
                g.setGradientFill (in);
                g.fillRoundedRectangle (b, 4.0f);
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.drawLine (b.getX() + 3.0f, b.getBottom(), b.getRight() - 3.0f, b.getBottom(), 1.0f);
                g.setColour (juce::Colour (0xff000000));
                g.drawRoundedRectangle (b, 4.0f, 1.0f);
                g.setColour (l.findColour (juce::Label::textColourId));
                g.setFont (l.getFont());
                g.drawText (l.getText(), l.getLocalBounds().reduced (2, 0), juce::Justification::centred, false);
                return;
            }
            juce::LookAndFeel_V4::drawLabel (g, l);
        }

        // cartel de ayuda: ventanita chica, translúcida, con el borde violeta
        static juce::TextLayout tipLayout (const juce::String& text, float maxW)
        {
            juce::AttributedString a;
            a.setJustification (juce::Justification::topLeft);
            a.append (text, font (12.5f, false), col::text);
            juce::TextLayout l;
            l.createLayout (a, maxW);
            return l;
        }
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
        {
            const auto l = tipLayout (tipText, 250.0f);
            const int w = (int) std::ceil (l.getWidth()) + 22, h = (int) std::ceil (l.getHeight()) + 16;
            return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - w - 12 : screenPos.x + 14,
                                         screenPos.y + h + 22 > parentArea.getBottom() ? screenPos.y - h - 6 : screenPos.y + 20, w, h)
                       .constrainedWithin (parentArea);
        }
        void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
        {
            auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
            g.setColour (juce::Colour (0xcc101015));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (juce::Colour (0xb09061ff));
            g.drawRoundedRectangle (r, 7.0f, 1.0f);
            tipLayout (text, 250.0f).draw (g, juce::Rectangle<float> (11.0f, 8.0f, (float) width - 22.0f, (float) height - 16.0f));
        }

        ORVLookAndFeel()
        {
            setColour (juce::PopupMenu::backgroundColourId, col::panelTop);
            setColour (juce::PopupMenu::textColourId, col::text);
            setColour (juce::PopupMenu::headerTextColourId, col::dim);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, col::teal.withAlpha (0.35f));
            setColour (juce::PopupMenu::highlightedTextColourId, col::text);
            setColour (juce::TextButton::buttonColourId, col::well);
            setColour (juce::TextButton::textColourOffId, col::text);
            setColour (juce::TextButton::textColourOnId, col::text);
            setColour (juce::AlertWindow::backgroundColourId, col::panelTop);
            setColour (juce::AlertWindow::textColourId, col::text);
            setColour (juce::AlertWindow::outlineColourId, col::border);
            setColour (juce::TextEditor::backgroundColourId, col::well);
            setColour (juce::TextEditor::textColourId, col::text);
            setColour (juce::TextEditor::outlineColourId, col::border);
            setColour (juce::TextEditor::focusedOutlineColourId, col::teal);
        }

        // Perilla negra con raya de color. Si el slider tiene la propiedad "silver"
        // se dibuja con escala 0-100 (para el panel plateado).
        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
            const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
            const auto c = bounds.getCentre();
            const float r = size * 0.5f;
            const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
            const float angle = startAngle + pos * (endAngle - startAngle);
            const bool silver = static_cast<bool> (s.getProperties()["silver"]);
            const bool pultec = static_cast<bool> (s.getProperties()["pultec"]);   // estilo Pultec: escala impresa en el panel
            const auto stepNames = juce::StringArray::fromTokens (s.getProperties()["steps"].toString(), "|", "");
            const auto marks = juce::StringArray::fromTokens (s.getProperties()["marks"].toString(), "|", "");
            const bool teardrop = static_cast<bool> (s.getProperties()["teardrop"]);
            const juce::Colour ink = s.getProperties().contains ("inkcol") ? juce::Colour ((juce::uint32) (int) s.getProperties()["inkcol"]) : col::ink;
            const juce::Colour hilite = s.getProperties().contains ("hilite") ? juce::Colour ((juce::uint32) (int) s.getProperties()["hilite"]) : juce::Colour (0xffa31f1f);
            const float sx = std::sin (angle), cy = std::cos (angle);

            float bodyR;
            if ((pultec || teardrop) && stepNames.size() > 1)   // selector de frecuencia: valores impresos alrededor
            {
                bodyR = r * (teardrop ? 0.40f : 0.48f);
                const int n = stepNames.size();
                const int sel = juce::roundToInt (pos * (float) (n - 1));
                for (int i = 0; i < n; ++i)
                {
                    const float a = startAngle + (float) i / (float) (n - 1) * (endAngle - startAngle);
                    const bool on = i == sel;
                    g.setColour (ink);
                    g.drawLine (c.x + std::sin (a) * r * 0.60f, c.y - std::cos (a) * r * 0.60f,
                                c.x + std::sin (a) * r * 0.70f, c.y - std::cos (a) * r * 0.70f, on ? 2.0f : 1.2f);
                    g.setColour (on ? hilite : ink);
                    g.setFont (font (on ? 11.0f : 9.5f, true));
                    g.drawText (stepNames[i],
                                juce::Rectangle<float> (30.0f, 12.0f).withCentre ({ c.x + std::sin (a) * r * 0.90f, c.y - std::cos (a) * r * 0.90f }),
                                juce::Justification::centred);
                }
                if (teardrop)   // perilla en forma de gota, como los selectores de un equalizador de válvulas
                {
                    const float dx = sx, dy = -cy;
                    const float px = -dy, py = dx;
                    juce::Path drop;
                    drop.startNewSubPath (c.x + dx * bodyR * 2.0f, c.y + dy * bodyR * 2.0f);
                    drop.lineTo (c.x + px * bodyR * 0.95f - dx * bodyR * 0.1f, c.y + py * bodyR * 0.95f - dy * bodyR * 0.1f);
                    drop.addCentredArc (c.x, c.y, bodyR, bodyR, 0.0f, angle + 1.2f, angle + juce::MathConstants<float>::twoPi - 1.2f, false);
                    drop.lineTo (c.x - px * bodyR * 0.95f - dx * bodyR * 0.1f, c.y - py * bodyR * 0.95f - dy * bodyR * 0.1f);
                    drop.closeSubPath();
                    g.setColour (juce::Colour (0x88000000));
                    g.fillPath (drop, juce::AffineTransform::translation (1.5f, 3.0f));
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a4048), c.x - bodyR, c.y - bodyR, juce::Colour (0xff0a0c0f), c.x + bodyR, c.y + bodyR, false));
                    g.fillPath (drop);
                    g.setColour (juce::Colour (0x33ffffff));
                    g.strokePath (drop, juce::PathStrokeType (1.0f));
                    return;
                }
            }
            else if (marks.size() > 1)   // perilla con marcas impresas a medida (por ejemplo Flat ... -18)
            {
                bodyR = r * 0.56f;
                const double mn = s.getMinimum(), mx = s.getMaximum();
                for (const auto& mk : marks)
                {
                    const double v = mk.upToFirstOccurrenceOf (":", false, false).getDoubleValue();
                    const auto txt = mk.fromFirstOccurrenceOf (":", false, false);
                    const float a = startAngle + (float) ((v - mn) / (mx - mn)) * (endAngle - startAngle);
                    g.setColour (ink);
                    g.drawLine (c.x + std::sin (a) * r * 0.68f, c.y - std::cos (a) * r * 0.68f,
                                c.x + std::sin (a) * r * 0.78f, c.y - std::cos (a) * r * 0.78f, 1.4f);
                    g.setFont (font (9.0f, true));
                    g.drawText (txt, juce::Rectangle<float> (30.0f, 11.0f).withCentre ({ c.x + std::sin (a) * r * 0.93f, c.y - std::cos (a) * r * 0.93f }),
                                juce::Justification::centred);
                }
            }
            else if (silver || pultec)
            {
                bodyR = r * 0.56f;
                for (int i = 0; i <= 10; ++i)
                {
                    const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
                    const bool major = (i % 2) == 0;
                    g.setColour (col::ink);
                    g.drawLine (c.x + std::sin (a) * r * 0.70f, c.y - std::cos (a) * r * 0.70f,
                                c.x + std::sin (a) * r * (major ? 0.82f : 0.77f), c.y - std::cos (a) * r * (major ? 0.82f : 0.77f),
                                major ? 1.6f : 1.0f);
                    if (major)
                    {
                        g.setFont (font (10.0f, true));
                        g.drawText (juce::String (pultec ? i : i * 10),
                                    juce::Rectangle<float> (26.0f, 12.0f).withCentre ({ c.x + std::sin (a) * r * 0.93f, c.y - std::cos (a) * r * 0.93f }),
                                    juce::Justification::centred);
                    }
                }
            }
            else
            {
                // estilo moderno: arco grueso violeta + marcas finas + cuerpo oscuro con relieve suave
                const juce::Colour vio (0xff9061ff);
                const float arcR = r - 5.0f, arcW = juce::jmax(3.5f, r * 0.075f);
                {
                    juce::Path groove;
                    groove.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
                    g.setColour (juce::Colour (0xff1d1d22));
                    g.strokePath (groove, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                if (pos > 0.002f)
                {
                    juce::Path value;
                    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
                    g.setColour (vio.withAlpha (0.28f));
                    g.strokePath (value, juce::PathStrokeType (arcW + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    g.setColour (vio);
                    g.strokePath (value, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                if (r > 30.0f)   // marcas finas alrededor (solo en perillas grandes)
                {
                    const float tr0 = r * 0.77f, tr1 = r * 0.82f;
                    for (int i = 0; i < 21; ++i)
                    {
                        const float a = startAngle + (float) i / 20.0f * (endAngle - startAngle);
                        g.setColour (juce::Colour (i % 5 == 0 ? 0x66ffffff : 0x2effffff));
                        g.drawLine (c.x + std::sin (a) * tr0, c.y - std::cos (a) * tr0, c.x + std::sin (a) * tr1, c.y - std::cos (a) * tr1, i % 5 == 0 ? 1.4f : 1.0f);
                    }
                }
                bodyR = r * (r > 30.0f ? 0.70f : 0.74f);
            }

            const bool plain0 = ! (silver || pultec || teardrop || marks.size() > 1);
            for (int k = 6; k >= 1; --k)   // sombra suave debajo de la perilla
            {
                g.setColour (juce::Colour ((juce::uint8) 0, (juce::uint8) 0, (juce::uint8) 0, plain0 ? 0.16f : 0.20f));
                g.fillEllipse (c.x - bodyR - (float) k, c.y - bodyR + 2.0f - (float) k * 0.5f, (bodyR + (float) k) * 2.0f, (bodyR + (float) k) * 2.0f + (float) k);
            }
            if (plain0)
            {
                juce::ColourGradient rim (juce::Colour (0xff3a3a40), c.x, c.y - bodyR, juce::Colour (0xff0c0c0e), c.x, c.y + bodyR, false);
                g.setGradientFill (rim);
                g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
                const float fr = bodyR * 0.88f;
                juce::ColourGradient face (juce::Colour (0xff222226), c.x, c.y - fr, juce::Colour (0xff131316), c.x, c.y + fr, false);
                g.setGradientFill (face);
                g.fillEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f);
                g.setColour (juce::Colour (0xff050506));
                g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);
                // punto indicador cerca del borde
                const float ir = bodyR * 0.70f, dr = juce::jmax(2.2f, bodyR * 0.07f);
                g.setColour (juce::Colour (0xff9061ff).withAlpha (0.35f));
                g.fillEllipse (c.x + sx * ir - dr * 2.0f, c.y - cy * ir - dr * 2.0f, dr * 4.0f, dr * 4.0f);
                g.setColour (juce::Colour (0xfff2eeff));
                g.fillEllipse (c.x + sx * ir - dr, c.y - cy * ir - dr, dr * 2.0f, dr * 2.0f);
                return;
            }
            juce::ColourGradient grad (juce::Colour (0xff5a5a63), c.x - bodyR * 0.5f, c.y - bodyR,
                                       juce::Colour (0xff0e0e11), c.x + bodyR * 0.5f, c.y + bodyR, false);
            g.setGradientFill (grad);
            g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
            g.setColour (juce::Colour (0xff09090b));
            g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.5f);
            g.setColour (juce::Colour (0x22ffffff));
            g.drawEllipse (c.x - bodyR + 2.0f, c.y - bodyR + 2.0f, bodyR * 2.0f - 4.0f, bodyR * 2.0f - 4.0f, 1.0f);
            const bool plainStyle = ! (silver || pultec || teardrop || marks.size() > 1);
            if (plainStyle)
            {
                g.setColour (juce::Colour (0x18ffffff));   // brillo suave arriba a la izquierda
                g.drawEllipse (c.x - bodyR + 1.0f, c.y - bodyR + 1.0f, bodyR * 2.0f - 2.0f, bodyR * 2.0f - 2.0f, 1.0f);
                // indicador: rayita blanca con brillo del color del módulo
                const float x0 = c.x + sx * bodyR * 0.42f, y0 = c.y - cy * bodyR * 0.42f;
                const float x1 = c.x + sx * bodyR * 0.78f, y1 = c.y - cy * bodyR * 0.78f;
                g.setColour (accent.withAlpha (0.35f));
                g.drawLine (x0, y0, x1, y1, 5.0f);
                g.setColour (juce::Colours::white);
                g.drawLine (x0, y0, x1, y1, 2.2f);
            }
            else
            {
                g.setColour (teardrop || marks.size() > 1 ? juce::Colour (0xfff4ead0) : juce::Colours::white);
                g.drawLine (c.x + sx * bodyR * 0.18f, c.y - cy * bodyR * 0.18f,
                            c.x + sx * bodyR * 0.88f, c.y - cy * bodyR * 0.88f, silver ? 3.0f : 3.2f);
            }
        }

        // Fader vertical con manija negra
        void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                               float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle style,
                               juce::Slider& s) override
        {
            if (style == juce::Slider::LinearBar)   // barra compacta con el valor adentro (MIX de cada capa)
            {
                const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (0.5f);
                const auto accent = s.findColour (juce::Slider::trackColourId);
                g.setColour (col::well);
                g.fillRoundedRectangle (r, 6.0f);
                {
                    juce::Graphics::ScopedSaveState ss (g);
                    juce::Path clip; clip.addRoundedRectangle (r, 6.0f);
                    g.reduceClipRegion (clip);
                    const float prop = (float) s.valueToProportionOfLength (s.getValue());
                    g.setColour (accent.withAlpha (0.45f));
                    g.fillRect (r.withWidth (juce::jmax (0.0f, r.getWidth() * prop)));
                }
                g.setColour (col::border);
                g.drawRoundedRectangle (r, 6.0f, 1.2f);
                g.setColour (col::text);
                g.setFont (font (11.5f, true));
                g.drawText (s.getTextFromValue (s.getValue()), r, juce::Justification::centred);
                return;
            }
            if (style != juce::Slider::LinearVertical)
            {
                juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, s);
                return;
            }
            const float cx = (float) x + (float) width * 0.5f;
            const auto groove = juce::Rectangle<float> (cx - 3.0f, (float) y + 8.0f, 6.0f, (float) height - 16.0f);
            g.setColour (juce::Colour (0xff07090c));
            g.fillRoundedRectangle (groove, 3.0f);
            g.setColour (juce::Colour (0xff222a33));
            g.drawRoundedRectangle (groove, 3.0f, 1.0f);

            // marca del cero
            const float zeroPos = (float) s.valueToProportionOfLength (0.0);
            const float zy = juce::jmap (zeroPos, 0.0f, 1.0f, maxSliderPos, minSliderPos);
            g.setColour (juce::Colour (0x55ffffff));
            g.drawLine (cx - 16.0f, zy, cx - 8.0f, zy, 1.0f);
            g.drawLine (cx + 8.0f, zy, cx + 16.0f, zy, 1.0f);

            const auto thumb = juce::Rectangle<float> (34.0f, 48.0f).withCentre ({ cx, sliderPos });
            g.setColour (juce::Colour (0x88000000));
            g.fillRoundedRectangle (thumb.translated (0.0f, 3.0f), 6.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff48505a), thumb.getX(), thumb.getY(),
                                                     juce::Colour (0xff12161b), thumb.getX(), thumb.getBottom(), false));
            g.fillRoundedRectangle (thumb, 6.0f);
            g.setColour (juce::Colour (0xff05070a));
            g.drawRoundedRectangle (thumb, 6.0f, 1.5f);
            g.setColour (juce::Colour (0x33ffffff));
            for (int i = -1; i <= 1; ++i)
                g.drawLine (thumb.getX() + 6.0f, thumb.getCentreY() + (float) i * 7.0f,
                            thumb.getRight() - 6.0f, thumb.getCentreY() + (float) i * 7.0f, 1.0f);
            g.setColour (col::teal);
            g.drawLine (thumb.getX() + 3.0f, thumb.getCentreY(), thumb.getRight() - 3.0f, thumb.getCentreY(), 2.0f);
        }

        juce::Label* createSliderTextBox (juce::Slider& s) override
        {
            auto* l = juce::LookAndFeel_V4::createSliderTextBox (s);
            l->setFont (font (11.5f, true));
            return l;
        }

        // Botón de encendido (icono) o botón con texto (por ejemplo "Bypass")
        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hover, bool) override
        {
            const auto accent = b.findColour (juce::ToggleButton::tickColourId);
            const bool on = b.getToggleState();

            if (b.getButtonText().isNotEmpty())
            {
                auto r = b.getLocalBounds().toFloat().reduced (1.0f);
                g.setGradientFill (juce::ColourGradient (on ? accent.withAlpha (0.30f) : juce::Colour (0xff2b2b32), 0.0f, r.getY(),
                                                         on ? accent.withAlpha (0.14f) : juce::Colour (0xff141418), 0.0f, r.getBottom(), false));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (juce::Colours::white.withAlpha (on ? 0.14f : 0.10f));   // luz en el borde de arriba: botón en relieve
                g.drawLine (r.getX() + 5.0f, r.getY() + 1.2f, r.getRight() - 5.0f, r.getY() + 1.2f, 1.0f);
                g.setColour (on ? accent : (hover ? col::dim : col::border));
                g.drawRoundedRectangle (r, 6.0f, 1.3f);
                g.setColour (on ? accent : col::dim);
                g.setFont (font (12.0f, true));
                g.drawText (b.getButtonText(), r, juce::Justification::centred);
                return;
            }

            const auto colour = on ? juce::Colour (0xff9061ff) : juce::Colour (0xff7d7d89);   // todos los botones de encendido: gris / violeta fuerte
            auto r = b.getLocalBounds().toFloat().reduced (3.0f);
            const auto c = r.getCentre();
            const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
            if (on)
            {
                g.setColour (colour.withAlpha (0.20f));
                g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
            }
            juce::Path p;
            p.addCentredArc (c.x, c.y, rad * 0.58f, rad * 0.58f, 0.0f, 0.65f,
                             juce::MathConstants<float>::twoPi - 0.65f, true);
            p.startNewSubPath (c.x, c.y - rad * 0.78f);
            p.lineTo (c.x, c.y - rad * 0.12f);
            g.setColour (hover ? colour.brighter (0.3f) : colour);
            g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };

    // Ventana de ayuda: busca el texto en el control y en sus "padres" (así también sale sobre el valor o el nombre de una perilla)
    class OrvTooltipWindow : public juce::TooltipWindow
    {
    public:
        OrvTooltipWindow (juce::Component* parent, int delayMs) : juce::TooltipWindow (parent, 50), holdMs (delayMs) { setOpaque (false); }
        bool enabled = true;
        juce::Component* alwaysOn = nullptr;   // el botón "?" siempre explica qué hace
        // el cartel sale solo cuando el mouse está justo sobre el control (perilla, botón, fader), no sobre su nombre ni su valor,
        // y solo después de quedarse quieto el tiempo indicado (aunque ya se haya visto otro cartel antes)
        int holdMs = 2000;
        juce::String getTipFor (juce::Component& c) override
        {
            juce::String tip;
            if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() && (enabled || &c == alwaysOn))
                if (auto* t = dynamic_cast<juce::TooltipClient*> (&c)) tip = t->getTooltip();

            const auto now = juce::Time::getMillisecondCounter();
            const auto pos = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition();
            if (tip.isEmpty() || &c != lastComp || tip != lastTip || pos.getDistanceFrom (lastPos) > 3.0f)
            {
                lastComp = &c; lastTip = tip; lastPos = pos; stillSince = now;
                return {};
            }
            return (now - stillSince >= (juce::uint32) holdMs) ? tip : juce::String();
        }
    private:
        juce::Component* lastComp = nullptr;
        juce::String lastTip;
        juce::Point<float> lastPos;
        juce::uint32 stillSince = 0;
    };

    //==========================================================================
    // Medidor estéreo vertical. Con showZone dibuja la zona óptima para grabar voces (-18 a -6 dB, picos).
    class StereoMeter : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit StereoMeter (bool zone) : showZone (zone) {}
        void setLevels (float l, float r) { lvl[0] = l; lvl[1] = r; repaint(); }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            const float labelW = 22.0f, barW = 14.0f, gap = 3.0f;
            const float top = b.getY() + 4.0f, h = b.getHeight() - 8.0f;
            const float x0 = b.getX() + labelW;

            // escala
            g.setFont (font (9.0f));
            for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f })
            {
                g.setColour (col::dim);
                g.drawText (db <= -60.0f ? juce::String ("-inf") : juce::String ((int) db),
                            juce::Rectangle<float> (labelW - 2.0f, 12.0f).withCentre ({ b.getX() + (labelW - 2.0f) * 0.5f, yOf (db, top, h) }),
                            juce::Justification::centredRight);
            }

            const int segs = 60;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float bx = x0 + (float) ch * (barW + gap);
                for (int i = 0; i < segs; ++i)
                {
                    const float f0 = (float) i / (float) segs, f1 = (float) (i + 1) / (float) segs;
                    const float db = dbOfFrac ((f0 + f1) * 0.5f);
                    juce::Colour c = db > -3.0f ? col::red : db > -9.0f ? juce::Colour (0xffe9e1ff)
                                   : db > -18.0f ? col::teal : juce::Colour (0xff7c63b8);
                    const float y1 = top + h * (1.0f - f1), y0 = top + h * (1.0f - f0);
                    g.setColour (lvl[ch] >= db ? c : c.withAlpha (0.12f));
                    g.fillRect (bx, y1 + 0.5f, barW, juce::jmax (1.0f, y0 - y1 - 1.0f));
                }
            }

            if (showZone)
            {
                const float yA = yOf (-6.0f, top, h), yB = yOf (-18.0f, top, h);
                const auto zone = juce::Rectangle<float> (x0 - 3.0f, yA, barW * 2.0f + gap + 6.0f, yB - yA);
                g.setColour (col::green.withAlpha (0.14f));
                g.fillRoundedRectangle (zone, 3.0f);
                g.setColour (col::green.withAlpha (0.85f));
                g.drawRoundedRectangle (zone, 3.0f, 1.2f);
                g.setFont (font (8.5f, true));
                g.setColour (col::green);
                g.drawFittedText ("OPTIMAL\nVOCAL\nZONE\n-18 to\n-6 dB",
                                  juce::Rectangle<float> (zone.getRight() + 3.0f, yA - 2.0f, b.getRight() - zone.getRight() - 3.0f, 58.0f).toNearestInt(),
                                  juce::Justification::topLeft, 5, 0.9f);
            }
        }

    private:
        // 0..-24 dB ocupa el 75 % de la altura; -24..-60 dB el resto
        static float dbOfFrac (float f)
        {
            return f >= 0.25f ? -24.0f + (f - 0.25f) / 0.75f * 24.0f : -60.0f + f / 0.25f * 36.0f;
        }
        static float yOf (float db, float top, float h)
        {
            db = juce::jlimit (-60.0f, 0.0f, db);
            const float f = db >= -24.0f ? 0.25f + 0.75f * (db + 24.0f) / 24.0f : 0.25f * (db + 60.0f) / 36.0f;
            return top + h * (1.0f - f);
        }

        bool showZone;
        float lvl[2] = { -100.0f, -100.0f };
    };

    //==========================================================================
    // VU de aguja con bisel negro y cara crema (reducción de ganancia; reposa a la derecha)
    // Slider con ajuste fino: mantené SHIFT antes de arrastrar y se mueve 6 veces más despacio
    class OrvSlider : public juce::Slider
    {
    public:
        using juce::Slider::Slider;
        void mouseDown (const juce::MouseEvent& e) override
        {
            fine = e.mods.isShiftDown();
            if (fine) { savedSens = getMouseDragSensitivity(); setMouseDragSensitivity (savedSens * 6); }
            juce::Slider::mouseDown (e);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            juce::Slider::mouseUp (e);
            if (fine) { setMouseDragSensitivity (savedSens); fine = false; }
        }
    private:
        bool fine = false; int savedSens = 250;
    };

    class VuMeter : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit VuMeter (juce::String cap) : caption (std::move (cap)) {}
        void setGr (float db) { gr = db; repaint(); }

        void paint (juce::Graphics& g) override
        {
            const auto outer = getLocalBounds().toFloat().reduced (0.5f);
            const juce::Colour vio (0xff9061ff);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2f), 0.0f, outer.getY(), juce::Colour (0xff111114), 0.0f, outer.getBottom(), false));
            g.fillRoundedRectangle (outer, 14.0f);
            g.setColour (juce::Colour (0xff3a3a41));
            g.drawRoundedRectangle (outer, 14.0f, 1.0f);
            const auto b = outer.reduced (10.0f);
            g.setColour (juce::Colour (0xff09090b));
            g.fillRoundedRectangle (b, 9.0f);
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path clip; clip.addRoundedRectangle (b, 9.0f);
                g.reduceClipRegion (clip);
                // rejilla fina de fondo
                g.setColour (juce::Colour (0x10ffffff));
                for (float x = b.getX() + 6.0f; x < b.getRight(); x += 7.0f) g.drawVerticalLine ((int) x, b.getY(), b.getBottom());
                for (float y = b.getY() + 6.0f; y < b.getBottom(); y += 7.0f) g.drawHorizontalLine ((int) y, b.getX(), b.getRight());
                g.setGradientFill (juce::ColourGradient (juce::Colour (0x00000000), b.getCentreX(), b.getBottom(), juce::Colour (0xcc000000), b.getCentreX(), b.getY(), false));
                g.fillRect (b);   // oscurece hacia arriba y deja la parte baja luminosa

                const float px = b.getCentreX();
                const float a0 = juce::degreesToRadians (58.0f);
                const float R = juce::jmin (b.getWidth() * 0.5f / std::sin (a0) * 0.80f, b.getHeight() * 0.82f);
                const float py = b.getY() + b.getHeight() * 0.30f + R * 0.90f;
                auto ang = [&] (float db) { return juce::jmap (db, 0.0f, 18.0f, a0, -a0); };
                auto pt = [&] (float a, float rad) { return juce::Point<float> (px + rad * std::sin (a), py - rad * std::cos (a)); };
                const float fs = juce::jlimit (9.0f, 14.0f, b.getHeight() * 0.045f);

                g.setColour (juce::Colour (0xffe9e9ee).withAlpha (0.85f));
                g.setFont (font (fs, false).withExtraKerningFactor (0.16f));
                g.drawText (caption.isNotEmpty() ? caption : juce::String ("GAIN REDUCTION"), b.withHeight (b.getHeight() * 0.20f).withY (b.getY() + b.getHeight() * 0.06f), juce::Justification::centred);

                juce::Path arc;
                arc.addCentredArc (px, py, R, R, 0.0f, -a0, a0, true);
                g.setColour (juce::Colour (0xffd9d9e0));
                g.strokePath (arc, juce::PathStrokeType (2.0f));
                for (int db = 0; db <= 18; ++db)
                {
                    const bool major = db % 3 == 0;
                    g.setColour (juce::Colour (major ? 0xffe9e9ee : 0x88c9c9d0));
                    g.drawLine (juce::Line<float> (pt (ang ((float) db), R * (major ? 0.90f : 0.94f)), pt (ang ((float) db), R)), major ? 1.6f : 1.0f);
                    if (major)
                    {
                        g.setColour (juce::Colour (0xffd0d0d8));
                        g.setFont (font (fs, false));
                        g.drawText (juce::String (db), juce::Rectangle<float> (26.0f, 14.0f).withCentre (pt (ang ((float) db), R * 0.78f)), juce::Justification::centred);
                    }
                }
                const float a = ang (juce::jlimit (0.0f, 18.0f, gr));
                const auto tip = pt (a, R * 0.97f);
                g.setColour (vio.withAlpha (0.35f));
                g.drawLine (px, py, tip.x, tip.y, 5.0f);
                g.setColour (juce::Colour (0xfff4f4f8));
                g.drawLine (juce::Line<float> (juce::Point<float> (px, py), tip), 2.2f);
            }
        }

    private:
        juce::String caption;
        float gr = 0.0f;
    };

    //==========================================================================
    // Botones grandes en fila (ratio, modo compresor)
    class ChoiceButtons : public juce::Component, public juce::TooltipClient
    {
    public:
        juce::StringArray tips;   // un texto de ayuda por opción
        juce::String getTooltip() override
        {
            const int n = labels.size();
            if (n <= 0 || tips.isEmpty()) return {};
            const int idx = juce::jlimit (0, n - 1, (int) ((float) getMouseXYRelative().x / ((float) getWidth() / (float) n)));
            return tips[juce::jmin (idx, tips.size() - 1)];
        }
        ChoiceButtons (OhRightVoxAudioProcessor& p, juce::String paramId, juce::StringArray names, juce::Colour c, bool lightPanel = false, float fontSize = 13.0f)
            : proc (p), id (std::move (paramId)), labels (std::move (names)), accent (c), light (lightPanel), fs (fontSize) {}

        void paint (juce::Graphics& g) override
        {
            const int n = labels.size();
            const int sel = juce::roundToInt (proc.parameters.getRawParameterValue (id)->load());
            const float w = (float) getWidth() / (float) n;
            for (int i = 0; i < n; ++i)
            {
                auto r = juce::Rectangle<float> ((float) i * w, 0.0f, w, (float) getHeight()).reduced (2.0f);
                const bool on = i == sel;
                if (light)
                {
                    g.setColour (on ? juce::Colour (0xff22282f) : juce::Colour (0xffc9cdd2));
                    g.fillRoundedRectangle (r, 6.0f);
                    g.setColour (on ? juce::Colour (0xff000000) : juce::Colour (0xff8c939b));
                    g.drawRoundedRectangle (r, 6.0f, 1.0f);
                    g.setColour (on ? accent : col::ink);
                }
                else
                {
                    g.setGradientFill (juce::ColourGradient (on ? accent.withAlpha (0.30f) : juce::Colour (0xff2b2b32), 0.0f, r.getY(),
                                                             on ? accent.withAlpha (0.12f) : juce::Colour (0xff141418), 0.0f, r.getBottom(), false));
                    g.fillRoundedRectangle (r, 6.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.10f));
                    g.drawLine (r.getX() + 5.0f, r.getY() + 1.2f, r.getRight() - 5.0f, r.getY() + 1.2f, 1.0f);
                    g.setColour (on ? accent : col::border);
                    g.drawRoundedRectangle (r, 6.0f, on ? 1.6f : 1.0f);
                    g.setColour (on ? accent : col::dim);
                }
                g.setFont (font (fs, true));
                g.drawText (labels[i], r, juce::Justification::centred);
            }
        }

        void setParamId (const juce::String& newId) { id = newId; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int n = labels.size();
            const int idx = juce::jlimit (0, n - 1, (int) (e.position.x / ((float) getWidth() / (float) n)));
            if (auto* prm = proc.parameters.getParameter (id))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx));
                prm->endChangeGesture();
            }
            repaint();
        }

    private:
        OhRightVoxAudioProcessor& proc;
        juce::String id;
        juce::StringArray labels;
        juce::Colour accent;
        bool light;
        float fs;
    };

    //==========================================================================
    // Lista vertical con punto indicador (tipo de delay / de reverb)
    class RadioList : public juce::Component, public juce::TooltipClient
    {
    public:
        juce::StringArray tips;   // un texto de ayuda por opción
        juce::String getTooltip() override
        {
            const int n = labels.size();
            if (n <= 0 || tips.isEmpty()) return {};
            const int idx = juce::jlimit (0, n - 1, (int) ((float) getMouseXYRelative().y / ((float) getHeight() / (float) n)));
            return tips[juce::jmin (idx, tips.size() - 1)];
        }
        RadioList (OhRightVoxAudioProcessor& p, juce::String paramId, juce::StringArray names, juce::Colour c)
            : proc (p), id (std::move (paramId)), labels (std::move (names)), accent (c) {}

        void paint (juce::Graphics& g) override
        {
            const int n = labels.size();
            const int sel = juce::roundToInt (proc.parameters.getRawParameterValue (id)->load());
            const float rowH = (float) getHeight() / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float cy = ((float) i + 0.5f) * rowH;
                const bool on = i == sel;
                if (on)
                {
                    g.setColour (accent.withAlpha (0.25f));
                    g.fillEllipse (4.0f, cy - 8.0f, 16.0f, 16.0f);
                }
                g.setColour (on ? accent : col::off);
                g.drawEllipse (7.0f, cy - 5.0f, 10.0f, 10.0f, 1.4f);
                if (on) g.fillEllipse (9.5f, cy - 2.5f, 5.0f, 5.0f);
                g.setColour (on ? col::text : col::dim);
                g.setFont (font (12.0f, on));
                g.drawText (labels[i], 26, (int) (cy - rowH * 0.5f), getWidth() - 26, (int) rowH, juce::Justification::centredLeft);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int n = labels.size();
            const int idx = juce::jlimit (0, n - 1, (int) (e.position.y / ((float) getHeight() / (float) n)));
            if (auto* prm = proc.parameters.getParameter (id))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx));
                prm->endChangeGesture();
            }
            repaint();
        }

    private:
        OhRightVoxAudioProcessor& proc;
        juce::String id;
        juce::StringArray labels;
        juce::Colour accent;
    };

    //==========================================================================
    class GraphBase : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        GraphBase (OhRightVoxAudioProcessor& p, juce::Colour c) : proc (p), accent (c) {}

    protected:
        float param (const char* id) const { return proc.parameters.getRawParameterValue (id)->load(); }

        void drawFrame (juce::Graphics& g) const
        {
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (juce::Colours::black);
            g.fillRect (b);
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.drawRect (b, 1.0f);
        }

        void line (juce::Graphics& g, float x1, float y1, float x2, float y2, float alpha = 0.12f) const
        {
            g.setColour (juce::Colours::white.withAlpha (alpha));
            g.drawLine (x1, y1, x2, y2, 1.0f);
        }

        OhRightVoxAudioProcessor& proc;
        juce::Colour accent;
    };

    //--------------------------------------------------------------------------
    // NOISE GATE: curva entrada/salida con el umbral y el nivel en vivo
    class GateGraph : public GraphBase
    {
    public:
        explicit GateGraph (OhRightVoxAudioProcessor& p) : GraphBase (p, col::teal) {}
        float liveInDb = -100.0f, liveGrDb = 0.0f;

        void paint (juce::Graphics& g) override
        {
            drawFrame (g);
            const auto r = getLocalBounds().toFloat().reduced (16.0f, 18.0f);
            const bool on = param ("gateBypass") < 0.5f;
            const auto c = on ? accent : col::off;
            const float thr = param ("gateThr");

            auto xDb = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, r.getX(), r.getRight()); };
            auto yDb = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, r.getBottom(), r.getY()); };

            for (float db : { -48.0f, -36.0f, -24.0f, -12.0f })
            {
                line (g, xDb (db), r.getY(), xDb (db), r.getBottom(), 0.07f);
                line (g, r.getX(), yDb (db), r.getRight(), yDb (db), 0.07f);
            }
            line (g, xDb (-60.0f), yDb (-60.0f), xDb (0.0f), yDb (0.0f), 0.22f);

            const float tt = juce::jlimit (-60.0f, 0.0f, thr);
            juce::Path p;
            p.startNewSubPath (xDb (-60.0f), yDb (-60.0f));
            p.lineTo (xDb (tt), yDb (-60.0f));
            p.lineTo (xDb (tt), yDb (tt));
            p.lineTo (xDb (0.0f), yDb (0.0f));
            strokeGlow (g, p, c, 2.2f);

            if (on && liveInDb > -60.0f)
            {
                const float li = juce::jmin (liveInDb, 0.0f);
                g.setColour (juce::Colours::white);
                g.fillEllipse (xDb (li) - 4.0f, yDb (li >= thr ? li : -60.0f) - 4.0f, 8.0f, 8.0f);
            }
            if (on && liveGrDb > 0.5f)
            {
                g.setColour (col::dim);
                g.setFont (font (10.0f, true));
                g.drawText ("GR -" + juce::String (liveGrDb, 0) + " dB", getLocalBounds().withTrimmedRight (6).removeFromTop (18), juce::Justification::centredRight);
            }
            g.setColour (col::dim);
            g.setFont (font (9.0f));
            g.drawText ("Input", getLocalBounds().withTrimmedLeft (20).removeFromBottom (14), juce::Justification::centred);
            g.drawText ("Out", 3, 3, 26, 12, juce::Justification::centredLeft);
        }
    };

    //--------------------------------------------------------------------------
    // DE-ESSER: la banda que se controla y cuánto está bajando
    class DeessGraph : public GraphBase
    {
    public:
        explicit DeessGraph (OhRightVoxAudioProcessor& p) : GraphBase (p, col::amber) {}
        float liveGrDb = 0.0f;

        void paint (juce::Graphics& g) override
        {
            drawFrame (g);
            auto area = getLocalBounds().toFloat().reduced (10.0f, 14.0f);
            auto bar = area.removeFromRight (12.0f);
            area.removeFromRight (8.0f);
            const auto r = area.withTrimmedBottom (12.0f);
            const bool on = param ("deessOn") > 0.5f;
            const auto c = on ? accent : col::off;
            const float freq = param ("deessFreq");
            const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
            auto band = orvdsp::deessBand (sr, freq);

            auto xF = [&] (float f) { return r.getX() + r.getWidth() * std::log10 (f / 1000.0f) / std::log10 (20.0f); };
            g.setFont (font (9.0f));
            for (float f : { 2000.0f, 5000.0f, 10000.0f })
            {
                line (g, xF (f), r.getY(), xF (f), r.getBottom(), 0.08f);
                g.setColour (col::dim);
                g.drawText (juce::String ((int) (f / 1000)) + "k", (int) xF (f) - 14, (int) r.getBottom() + 1, 28, 11, juce::Justification::centred);
            }

            juce::Path curve;
            for (int px = 0; px <= (int) r.getWidth(); ++px)
            {
                const float f = 1000.0f * std::pow (20.0f, (float) px / r.getWidth());
                const float mag = juce::jlimit (0.0f, 1.0f, (float) band->getMagnitudeForFrequency (f, sr));
                const float y = r.getBottom() - mag * r.getHeight() * 0.9f;
                if (px == 0) curve.startNewSubPath (r.getX(), y); else curve.lineTo (r.getX() + (float) px, y);
            }
            juce::Path fill (curve);
            fill.lineTo (r.getRight(), r.getBottom());
            fill.lineTo (r.getX(), r.getBottom());
            fill.closeSubPath();
            g.setColour (c.withAlpha (0.18f));
            g.fillPath (fill);
            strokeGlow (g, curve, c, 2.2f);

            g.setColour (c);
            g.setFont (font (11.0f, true));
            g.drawText (formatFreq (freq), r.withHeight (16.0f), juce::Justification::centred);

            g.setColour (juce::Colour (0xff1b2028));
            g.fillRoundedRectangle (bar, 4.0f);
            const float h = bar.getHeight() * juce::jlimit (0.0f, 1.0f, liveGrDb / 15.0f);
            g.setColour (on ? col::red : col::off);
            g.fillRoundedRectangle (bar.withHeight (juce::jmax (h, 0.0f)), 4.0f);
            g.setColour (col::dim);
            g.setFont (font (8.5f, true));
            g.drawText ("GR", (int) bar.getX() - 6, (int) bar.getBottom() - 12, 24, 12, juce::Justification::centred);
        }
    };

    //--------------------------------------------------------------------------
    // EQ tipo Pultec: curva combinada (misma que suena)
    class PultecGraph : public GraphBase
    {
    public:
        explicit PultecGraph (OhRightVoxAudioProcessor& p) : GraphBase (p, col::amber) {}

        void paint (juce::Graphics& g) override
        {
            drawFrame (g);
            const auto r = getLocalBounds().toFloat().reduced (24.0f, 14.0f).withTrimmedBottom (8.0f);
            const bool on = param ("pultOn") > 0.5f;
            const auto c = on ? accent : col::off;
            const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;

            auto xF = [&] (float f) { return r.getX() + r.getWidth() * std::log10 (f / 20.0f) / 3.0f; };
            auto yDb = [&] (float db) { return juce::jmap (juce::jlimit (-18.0f, 18.0f, db), 18.0f, -18.0f, r.getY(), r.getBottom()); };

            g.setFont (font (9.0f));
            for (float f : { 100.0f, 1000.0f, 10000.0f })
            {
                line (g, xF (f), r.getY(), xF (f), r.getBottom(), 0.08f);
                g.setColour (col::dim);
                g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f),
                            (int) xF (f) - 14, (int) r.getBottom() + 0, 28, 10, juce::Justification::centred);
            }
            for (float db : { -12.0f, 0.0f, 12.0f })
            {
                line (g, r.getX(), yDb (db), r.getRight(), yDb (db), db > -1.0f && db < 1.0f ? 0.22f : 0.07f);
                g.setColour (col::dim);
                g.drawText (juce::String ((int) db), (int) r.getX() - 22, (int) yDb (db) - 5, 18, 10, juce::Justification::right);
            }

            const auto st = orvdsp::pultecSettings (juce::roundToInt (param ("pultLowFreq")), param ("pultLowBoost"), param ("pultLowAtten"),
                                                    juce::roundToInt (param ("pultHiFreq")), param ("pultHiBoost"), param ("pultHiBw"),
                                                    juce::roundToInt (param ("pultAttFreq")), param ("pultHiAtten"));
            orvdsp::C::Ptr cf[4];
            orvdsp::pultecCoeffs (sr, st, cf);

            juce::Path curve;
            const float y0 = yDb (0.0f);
            for (int px = 0; px <= (int) r.getWidth(); px += 2)
            {
                const float f = 20.0f * std::pow (10.0f, 3.0f * (float) px / r.getWidth());
                const float mag = cf[0]->getMagnitudeForFrequency (f, sr) * cf[1]->getMagnitudeForFrequency (f, sr)
                                * cf[2]->getMagnitudeForFrequency (f, sr) * cf[3]->getMagnitudeForFrequency (f, sr);
                const float y = yDb (juce::Decibels::gainToDecibels (mag, -60.0f));
                if (px == 0) curve.startNewSubPath (r.getX(), y); else curve.lineTo (r.getX() + (float) px, y);
            }
            juce::Path fill (curve);
            fill.lineTo (r.getRight(), y0);
            fill.lineTo (r.getX(), y0);
            fill.closeSubPath();
            g.setColour (c.withAlpha (0.16f));
            g.fillPath (fill);
            strokeGlow (g, curve, c, 2.2f);
        }
    };

    //--------------------------------------------------------------------------
    // TUBE-5: la curva que está sonando (mismos filtros del procesador)
    class VtGraph : public GraphBase
    {
    public:
        explicit VtGraph (OhRightVoxAudioProcessor& p) : GraphBase (p, col::amber) {}
        void paint (juce::Graphics& g) override
        {
            drawFrame (g);
            const auto r = getLocalBounds().toFloat().reduced (28.0f, 12.0f).withTrimmedBottom (10.0f);
            const auto c = param ("vtOn") > 0.5f ? accent : col::off;
            const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
            auto xF = [&] (float f) { return r.getX() + r.getWidth() * std::log10 (f / 20.0f) / 3.0f; };
            auto yDb = [&] (float db) { return juce::jmap (juce::jlimit (-18.0f, 18.0f, db), 18.0f, -18.0f, r.getY(), r.getBottom()); };
            g.setFont (font (9.0f));
            for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
            {
                line (g, xF (f), r.getY(), xF (f), r.getBottom(), 0.07f);
                g.setColour (col::dim);
                g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) xF (f) - 14, (int) r.getBottom() + 1, 28, 10, juce::Justification::centred);
            }
            for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
            {
                line (g, r.getX(), yDb (db), r.getRight(), yDb (db), std::abs (db) < 1.0f ? 0.22f : 0.06f);
                g.setColour (col::dim);
                g.drawText (juce::String ((int) db), (int) r.getX() - 24, (int) yDb (db) - 5, 20, 10, juce::Justification::right);
            }
            float v[11]; for (int i = 0; i < 11; ++i) v[i] = proc.vtCache[i];
            if (v[0] <= 0.0f) return;
            juce::dsp::IIR::Coefficients<float>::Ptr k[5];
            OhRightVoxAudioProcessor::vtMakeCoeffs (sr, v, k);
            juce::Path curve; const float y0 = yDb (0.0f);
            for (int px = 0; px <= (int) r.getWidth(); px += 2)
            {
                const float f = 20.0f * std::pow (10.0f, 3.0f * (float) px / r.getWidth());
                float mag = 1.0f; for (auto& q : k) mag *= (float) q->getMagnitudeForFrequency (f, sr);
                const float y = yDb (juce::Decibels::gainToDecibels (mag, -60.0f));
                if (px == 0) curve.startNewSubPath (r.getX(), y); else curve.lineTo (r.getX() + (float) px, y);
            }
            juce::Path fill (curve); fill.lineTo (r.getRight(), y0); fill.lineTo (r.getX(), y0); fill.closeSubPath();
            g.setColour (c.withAlpha (0.16f)); g.fillPath (fill);
            strokeGlow (g, curve, c, 2.2f);
        }
    };

    //--------------------------------------------------------------------------
    // EQ de 7 puntos: se arrastran directamente en el gráfico; el punto elegido se afina con las perillas
    class EqGraph : public GraphBase
    {
    public:
        struct NodeDef { const char* freq; const char* gain; const char* q; const char* name; juce::Colour colour; const char* type; const char* on; };
        static constexpr int numNodes = 10;   // 0 = LOW CUT, 1..8 = puntos libres, 9 = HIGH CUT

        static const NodeDef& node (int i)
        {
            static const juce::Colour pc[8] = { juce::Colour (0xffff6b6b), juce::Colour (0xffffa94d), juce::Colour (0xffffe066), juce::Colour (0xff8ce99a),
                                                juce::Colour (0xff66d9e8), juce::Colour (0xff74c0fc), juce::Colour (0xffb197fc), juce::Colour (0xfff783ac) };
            static const NodeDef defs[numNodes] = {
                { "hpfFreq",     nullptr,       nullptr,      "LOW CUT",  col::text, nullptr,        "hpfOn" },
                { "eqLowFreq",   "eqLowGain",   "eqLowQ",     "1",        pc[0], "eqLowType",   "eqLowOn" },
                { "eqMidFreq",   "eqMidGain",   "eqMidQ",     "2",        pc[1], "eqMidType",   "eqMidOn" },
                { "eqHiMidFreq", "eqHiMidGain", "eqHiMidQ",   "3",        pc[2], "eqHiMidType", "eqHiMidOn" },
                { "eqHighFreq",  "eqHighGain",  "eqHighQ",    "4",        pc[3], "eqHighType",  "eqHighOn" },
                { "eqLoMidFreq", "eqLoMidGain", "eqLoMidQ",   "5",        pc[4], "eqLoMidType", "eqLoMidOn" },
                { "eqPresFreq",  "eqPresGain",  "eqPresQ",    "6",        pc[5], "eqPresType",  "eqPresOn" },
                { "eqX1Freq",    "eqX1Gain",    "eqX1Q",      "7",        pc[6], "eqX1Type",    "eqX1On" },
                { "eqX2Freq",    "eqX2Gain",    "eqX2Q",      "8",        pc[7], "eqX2Type",   "eqX2On" },
                { "lpfFreq",     nullptr,       nullptr,      "HIGH CUT", col::text, nullptr,    "lpfOn" } };
            return defs[i];
        }

        static bool isBand (int i) { return i >= 1 && i <= 8; }

        explicit EqGraph (OhRightVoxAudioProcessor& p) : GraphBase (p, col::teal) {}

        std::function<void (int)> onSelect;
        std::function<void ()> onToggleBig;   // doble clic en un lugar vacío: agrandar / achicar
        void setSelected (int i) { selected = i; repaint(); }

        void paint (juce::Graphics& g) override
        {
            drawFrame (g);
            const auto r = plot();

            g.setFont (font (10.0f));
            for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
            {
                line (g, xF (f), r.getY(), xF (f), r.getBottom(), 0.07f);
                g.setColour (col::dim);
                g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f),
                            (int) xF (f) - 16, (int) r.getBottom() + 4, 32, 12, juce::Justification::centred);
            }
            for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
            {
                line (g, r.getX(), yDb (db), r.getRight(), yDb (db), db > -1.0f && db < 1.0f ? 0.22f : 0.07f);
                g.setColour (col::dim);
                g.drawText (juce::String ((int) db), (int) r.getX() - 24, (int) yDb (db) - 6, 20, 12, juce::Justification::right);
            }

            // espectro en vivo de la voz (después del EQ), con compensación de pendiente para que se vea parejo
            updateSpectrum();
            {
                constexpr int N = 2048;
                const double sr0 = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
                // analizador tipo Pro-Q: curva suave rellena, suavizada en tercios de octava
                juce::Path sp; bool started = false;
                for (int px = 0; px <= (int) r.getWidth(); px += 3)
                {
                    const float f = fOfX (r.getX() + (float) px);
                    const float b0 = f * 0.89f * (float) N / (float) sr0, b1 = f * 1.12f * (float) N / (float) sr0;
                    float acc = 0.0f; int n = 0;
                    for (int k = juce::jmax (1, (int) b0); k <= juce::jmin (N / 2 - 1, juce::jmax ((int) b0 + 1, (int) b1)); ++k) { acc += juce::Decibels::decibelsToGain (spec[k]); ++n; }
                    const float v = n > 0 ? juce::Decibels::gainToDecibels (acc / (float) n, -100.0f) : -100.0f;
                    smooth[(size_t) juce::jmin (px / 3, 399)] += 0.35f * (v - smooth[(size_t) juce::jmin (px / 3, 399)]);
                    const float y = juce::jmap (juce::jlimit (-90.0f, -18.0f, smooth[(size_t) juce::jmin (px / 3, 399)]), -90.0f, -18.0f, r.getBottom(), r.getY() + r.getHeight() * 0.15f);
                    if (! started) { sp.startNewSubPath (r.getX(), y); started = true; } else sp.lineTo (r.getX() + (float) px, y);
                }
                juce::Path spf (sp); spf.lineTo (r.getRight(), r.getBottom()); spf.lineTo (r.getX(), r.getBottom()); spf.closeSubPath();
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6f7cff).withAlpha (0.28f), 0.0f, r.getY(), juce::Colour (0xff6f7cff).withAlpha (0.04f), 0.0f, r.getBottom(), false));
                g.fillPath (spf);
                g.setColour (juce::Colours::white.withAlpha (0.25f));
                g.strokePath (sp, juce::PathStrokeType (1.0f));
            }

            // curva total del EQ (calculada con los mismos filtros del procesador)
            using C = juce::dsp::IIR::Coefficients<float>;
            const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
            auto gain = [] (float db) { return juce::Decibels::decibelsToGain (db); };
            const bool hpfOn = param ("hpfOn") > 0.5f;
            const int hpfSlopeI = juce::jlimit (0, 2, juce::roundToInt (param ("hpfSlope")));
            static const float hq24[2] = { 0.5412f, 1.3066f }, hq48[4] = { 0.5098f, 0.6013f, 0.8999f, 2.5629f };
            auto cHpf  = C::makeHighPass (sr, param ("hpfFreq"), hpfSlopeI == 0 ? 0.7071f : (hpfSlopeI == 1 ? hq24[0] : hq48[0]));
            std::vector<C::Ptr> cHpfX;
            for (int k = 0; k < (hpfSlopeI == 0 ? 0 : (hpfSlopeI == 1 ? 1 : 3)); ++k)
                cHpfX.push_back (C::makeHighPass (sr, param ("hpfFreq"), hpfSlopeI == 1 ? hq24[1] : hq48[k + 1]));
            auto cLpf  = C::makeLowPass (sr, juce::jmin (param ("lpfFreq"), (float) (0.45 * sr)), param ("lpfSlope") < 0.5f ? 0.7071f : hq24[0]);
            const bool lpfOn = param ("lpfOn") > 0.5f;
            const int lpfSlopeI = juce::jlimit (0, 2, juce::roundToInt (param ("lpfSlope")));
            std::vector<C::Ptr> cLpfX;
            for (int k = 0; k < (lpfSlopeI == 0 ? 0 : (lpfSlopeI == 1 ? 1 : 3)); ++k)
                cLpfX.push_back (C::makeLowPass (sr, juce::jmin (param ("lpfFreq"), (float) (0.45 * sr)), lpfSlopeI == 1 ? hq24[1] : hq48[k + 1]));
            if (lpfSlopeI == 2) cLpf = C::makeLowPass (sr, juce::jmin (param ("lpfFreq"), (float) (0.45 * sr)), hq48[0]);
            std::vector<C::Ptr> cb;
            for (int i = 1; i <= 8; ++i)
            {
                const auto n = node (i);
                const bool on = param (n.on) > 0.5f && std::abs (param (n.gain)) > 1.0e-4f;
                const float gf = on ? gain (param (n.gain)) : 1.0f;
                const float f = juce::jmin (param (n.freq), (float) (0.45 * sr));
                const int ty = juce::jlimit (0, 2, juce::roundToInt (param (n.type)));
                if (ty == 1)      cb.push_back (C::makeLowShelf (sr, f, juce::jlimit (0.3f, 4.0f, param (n.q)), gf));
                else if (ty == 2) cb.push_back (C::makeHighShelf (sr, f, juce::jlimit (0.3f, 4.0f, param (n.q)), gf));
                else              cb.push_back (orvdsp::peakMatched (sr, f, param (n.q), gf));
            }

            juce::Path curve;
            const float y0 = yDb (0.0f);
            for (int px = 0; px <= (int) r.getWidth(); px += 2)
            {
                const float f = fOfX (r.getX() + (float) px);
                float mag = 1.0f;
                for (auto& c0 : cb) mag *= c0->getMagnitudeForFrequency (f, sr);
                if (lpfOn) { mag *= cLpf->getMagnitudeForFrequency (f, sr); for (auto& lx : cLpfX) mag *= lx->getMagnitudeForFrequency (f, sr); }
                if (hpfOn) { mag *= cHpf->getMagnitudeForFrequency (f, sr); for (auto& hx : cHpfX) mag *= hx->getMagnitudeForFrequency (f, sr); }
                const float y = yDb (juce::Decibels::gainToDecibels (mag, -60.0f));
                if (px == 0) curve.startNewSubPath (r.getX(), y); else curve.lineTo (r.getX() + (float) px, y);
            }
            juce::Path fill (curve);
            fill.lineTo (r.getRight(), y0);
            fill.lineTo (r.getX(), y0);
            fill.closeSubPath();
            // cada banda con su color, suave, como en Pro-Q
            for (int i = 1; i <= 8; ++i)
            {
                if (! nodeIsOn (i)) continue;
                juce::Path bc; const auto& c0 = cb[(size_t) (i - 1)];
                for (int px = 0; px <= (int) r.getWidth(); px += 3)
                {
                    const float y = yDb (juce::Decibels::gainToDecibels ((float) c0->getMagnitudeForFrequency (fOfX (r.getX() + (float) px), sr), -60.0f));
                    if (px == 0) bc.startNewSubPath (r.getX(), y); else bc.lineTo (r.getX() + (float) px, y);
                }
                juce::Path bf (bc); bf.lineTo (r.getRight(), y0); bf.lineTo (r.getX(), y0); bf.closeSubPath();
                const auto nc = node (i).colour;
                g.setColour (nc.withAlpha (i == selected || i == hover ? 0.22f : 0.10f)); g.fillPath (bf);
                g.setColour (nc.withAlpha (0.55f)); g.strokePath (bc, juce::PathStrokeType (1.0f));
            }
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillPath (fill);
            strokeGlow (g, curve, juce::Colours::white, 2.2f);

            // puntos
            std::vector<juce::Rectangle<float>> placedLabels;
            for (int i = 0; i < numNodes; ++i)
            {
                const auto n = node (i);
                const bool band = isBand (i);
                const bool nodeOn = nodeIsOn (i);
                if (band && ! nodeOn) continue;                     // punto borrado: no se dibuja
                const auto p = nodePos (i);
                const bool active = (i == hover || i == dragging);
                const bool isSel = i == selected;
                const bool soloed = proc.eqSolo.load() == i;
                const float rad = active ? 12.0f : 10.0f;
                if (active || isSel)
                {
                    g.setColour (n.colour.withAlpha (isSel ? 0.30f : 0.20f));
                    g.fillEllipse (p.x - 19.0f, p.y - 19.0f, 38.0f, 38.0f);
                }
                if (soloed)
                {
                    g.setColour (juce::Colours::white);
                    g.drawEllipse (p.x - 17.0f, p.y - 17.0f, 34.0f, 34.0f, 2.4f);
                }
                if (! band)   // LOW CUT / HIGH CUT: rombo
                {
                    juce::Path dm;
                    dm.addQuadrilateral (p.x, p.y - rad - 1.0f, p.x + rad + 1.0f, p.y, p.x, p.y + rad + 1.0f, p.x - rad - 1.0f, p.y);
                    g.setColour (nodeOn ? juce::Colour (0xfff1f1f4) : juce::Colour (0xff0b0b0e));
                    g.fillPath (dm);
                    g.setColour (nodeOn ? (isSel ? col::teal : juce::Colour (0xff0a1218)) : col::off);
                    g.strokePath (dm, juce::PathStrokeType (isSel ? 2.4f : 2.0f));
                    g.setColour (nodeOn ? col::text : col::off);
                    g.setFont (font (10.0f, true));
                    auto lr = juce::Rectangle<float> (90.0f, 12.0f).withCentre ({ p.x + (i == 0 ? 56.0f : -56.0f), p.y });
                    g.drawText (nodeOn ? juce::String (n.name) : juce::String (n.name) + " OFF", lr, juce::Justification::centred);
                }
                else
                {
                    g.setColour (n.colour);
                    g.fillEllipse (p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f);
                    g.setColour (isSel ? juce::Colours::white : juce::Colour (0xff0a1218));
                    g.drawEllipse (p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f, isSel ? 2.4f : 2.0f);
                    g.setColour (juce::Colour (0xff0a1218));
                    g.setFont (font (11.0f, true));
                    g.drawText (n.name, juce::Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (p), juce::Justification::centred);
                }
            }

            // lectura del punto activo
            const int sel = dragging >= 0 ? dragging : (hover >= 0 ? hover : selected);
            g.setFont (font (12.0f, true));
            if (sel >= 0)
            {
                const auto n = node (sel);
                static const char* typeNames[3] = { "BELL", "LOW SHELF", "HIGH SHELF" };
                juce::String t = isBand (sel) ? "POINT " + juce::String (n.name) + "  " + typeNames[juce::jlimit (0, 2, juce::roundToInt (param (n.type)))]
                                              : juce::String (n.name);
                t << "   " << formatFreq (param (n.freq));
                if (n.gain != nullptr)
                    t << "   " << (param (n.gain) > 0.0f ? "+" : "") << juce::String (param (n.gain), 1) << " dB"
                      << "   Q " << juce::String (param (n.q), 2);
                else
                    t << (nodeIsOn (sel) ? "   (doble clic: apagar)" : "   APAGADO (doble clic: encender)");
                g.setColour (col::text);
                g.drawText (t, getLocalBounds().toFloat().withTrimmedLeft (14.0f).withHeight (20.0f), juce::Justification::centredLeft);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = hitTest (e.position);
            if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor
                                                                  : juce::MouseCursor::NormalCursor); repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())   // clic derecho mantenido: SOLO de ese punto; al soltar se apaga
            {
                const int i = hitTest (e.position);
                dragging = i;
                if (i >= 0)
                {
                    selected = i;
                    if (onSelect) onSelect (i);
                    proc.eqSolo = i;
                    soloHeld = true;
                    const auto n = node (i);
                    beginGesture (n.freq);
                    if (n.gain) beginGesture (n.gain);
                    repaint();
                }
                return;
            }
            dragging = hitTest (e.position);
            if (dragging < 0)   // lugar vacío: se crea un punto nuevo ahí mismo (usa el primero libre)
            {
                if (! plot().expanded (6.0f).contains (e.position)) return;
                for (int i = 1; i <= 8; ++i)
                {
                    if (nodeIsOn (i)) continue;
                    const auto n = node (i);
                    beginGesture (n.on); beginGesture (n.type); beginGesture (n.freq); beginGesture (n.gain); beginGesture (n.q);
                    setParam (n.type, 0.0f);
                    setParam (n.q, 1.0f);
                    setParam (n.freq, fOfX (e.position.x));
                    setParam (n.gain, juce::jlimit (-12.0f, 12.0f, dbOfY (e.position.y)));
                    setParam01 (n.on, 1.0f);
                    endGesture (n.on); endGesture (n.type); endGesture (n.q);
                    dragging = i;                                 // se puede seguir arrastrando sin soltar
                    break;
                }
                if (dragging < 0) return;                         // ya están los 8 puntos usados
                selected = dragging;
                if (onSelect) onSelect (dragging);
                repaint();
                return;                                           // freq y gain ya tienen su gesto abierto
            }
            selected = dragging;
            if (onSelect) onSelect (dragging);
            const auto n = node (dragging);
            beginGesture (n.freq);
            if (n.gain) beginGesture (n.gain);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging < 0) return;
            const auto n = node (dragging);
            setParam (n.freq, fOfX (e.position.x));
            if (n.gain) setParam (n.gain, juce::jlimit (-12.0f, 12.0f, dbOfY (e.position.y)));
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (soloHeld) { soloHeld = false; proc.eqSolo = -1; }
            if (dragging >= 0)
            {
                const auto n = node (dragging);
                endGesture (n.freq);
                if (n.gain) endGesture (n.gain);
            }
            dragging = -1;
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            int i = hitTest (e.position);
            if (i < 0) i = hover;
            if (! isBand (i)) return;                // los cortes no tienen Q
            const auto n = node (i);
            beginGesture (n.q);
            setParam (n.q, param (n.q) * std::exp (w.deltaY * 3.0f));
            endGesture (n.q);
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            int i = hitTest (e.position);
            if (i >= 0 && nodePos (i).getDistanceFrom (e.position) > 14.0f) i = -1;   // solo el centro del punto
            if (i < 0) return;
            const auto n = node (i);
            if (isBand (i))   // borrar el punto: queda libre para crear otro
            {
                beginGesture (n.on); beginGesture (n.gain);
                setParam (n.gain, 0.0f);
                setParam01 (n.on, 0.0f);
                endGesture (n.on); endGesture (n.gain);
                if (selected == i) { selected = 2; if (onSelect) onSelect (2); }
            }
            else { beginGesture (n.on); setParam01 (n.on, nodeIsOn (i) ? 0.0f : 1.0f); endGesture (n.on); }
            repaint();
        }

    private:
        void updateSpectrum()
        {
            constexpr int N = 2048;
            if (! winInit)
            {
                for (int i = 0; i < N; ++i)
                    winTab[i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (N - 1));
                for (auto& v : spec) v = -100.0f;
                winInit = true;
            }
            const uint32_t wp = proc.spectrumWrite.load (std::memory_order_acquire);
            if (wp < (uint32_t) N) return;
            for (int i = 0; i < N; ++i)
                fftBuf[i] = proc.spectrumFifo[(wp - (uint32_t) N + (uint32_t) i) & 4095u] * winTab[i];
            for (int i = N; i < 2 * N; ++i) fftBuf[i] = 0.0f;
            fft.performFrequencyOnlyForwardTransform (fftBuf);
            const double sr0 = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
            for (int k = 1; k < N / 2; ++k)
            {
                float db = juce::Decibels::gainToDecibels (fftBuf[k] / 512.0f, -100.0f);
                const float f = (float) ((double) k * sr0 / (double) N);
                db += 3.0f * std::log2 (juce::jmax (f, 20.0f) / 1000.0f);
                spec[k] += (db - spec[k]) * (db > spec[k] ? 0.55f : 0.10f);
            }
        }

        juce::dsp::FFT fft { 11 };
        float fftBuf[4096] = {};
        float winTab[2048] = {};
        float spec[1024] = {};
        bool winInit = false;

        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (32.0f, 26.0f).withTrimmedTop (4.0f); }
        float xF (float f) const { const auto r = plot(); return r.getX() + r.getWidth() * std::log10 (f / 20.0f) / 3.0f; }
        float fOfX (float x) const { const auto r = plot(); return 20.0f * std::pow (10.0f, 3.0f * juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
        float yDb (float db) const { const auto r = plot(); return juce::jmap (juce::jlimit (-15.0f, 15.0f, db), 15.0f, -15.0f, r.getY(), r.getBottom()); }
        float dbOfY (float y) const { const auto r = plot(); return juce::jmap (y, r.getY(), r.getBottom(), 15.0f, -15.0f); }

        juce::Point<float> nodePos (int i) const
        {
            const auto n = node (i);
            return { xF (param (n.freq)), yDb (n.gain ? param (n.gain) : -3.0f) };
        }

        int hitTest (juce::Point<float> p) const
        {
            int best = -1; float bestD = 18.0f;
            for (int i = 0; i < numNodes; ++i)
            {
                if (isBand (i) && ! nodeIsOn (i)) continue;
                const float d = nodePos (i).getDistanceFrom (p);
                if (d <= bestD) { bestD = d; best = i; }
            }
            return best;
        }

        void beginGesture (const char* id) { if (auto* p = proc.parameters.getParameter (id)) p->beginChangeGesture(); }
        void endGesture (const char* id)   { if (auto* p = proc.parameters.getParameter (id)) p->endChangeGesture(); }
        void resetParam (const char* id)
        {
            if (auto* p = proc.parameters.getParameter (id))
            { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
        }
        void setParam01 (const char* id, float v01) { if (auto* p = proc.parameters.getParameter (id)) p->setValueNotifyingHost (v01); }
        void setParam (const char* id, float v)
        {
            const auto range = proc.parameters.getParameterRange (id);
            if (auto* p = proc.parameters.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, v)));
        }

        bool soloHeld = false;
        int hover = -1, dragging = -1, selected = 2;
        std::array<float, 400> smooth { [] { std::array<float, 400> a {}; a.fill (-100.0f); return a; }() };
        bool nodeIsOn (int i) const { return param (node (i).on) > 0.5f; }
    };
}
