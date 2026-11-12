#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UIComponents.h"
#include "AutoMix.h"

namespace orv {

// selector de opciones (una sola activa), estilo plano oscuro
struct SegControl : juce::Component
{
    SegControl() = default;
    juce::StringArray names;
    int selected = 0;
    std::function<void(int)> onChange;
    void paint(juce::Graphics& g) override
    {
        const int n = names.size();
        if (n == 0) return;
        const float w = (float) getWidth() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const auto r = juce::Rectangle<float>(w * (float) i, 0.0f, w, (float) getHeight()).reduced(0.5f);
            const bool on = i == selected;
            g.setColour(on ? juce::Colour(0xff1b1626) : juce::Colour(0xff111114));
            g.fillRect(r);
            g.setColour(on ? juce::Colour(0xff9061ff) : juce::Colour(0xff2a2a31));
            g.drawRect(r, 1.0f);
            g.setColour(on ? juce::Colours::white : col::dim);
            g.setFont(font(11.0f, false).withExtraKerningFactor(0.12f));
            g.drawText(names[i], r.toNearestInt(), juce::Justification::centred);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        const int n = names.size();
        if (n == 0) return;
        const int i = juce::jlimit(0, n - 1, (int) ((float) e.x / ((float) getWidth() / (float) n)));
        if (i != selected) { selected = i; repaint(); if (onChange) onChange(i); }
    }
    void setSelected(int i) { selected = i; repaint(); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SegControl)
};

// botón grande y sobrio
struct BigButton : juce::Component
{
    BigButton() = default;
    juce::String text;
    std::function<void()> onClick;
    bool busy = false;
    float fontSize = 16.0f, kern = 0.42f;
    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(1.0f);
        const bool hot = isMouseOver() && ! busy;
        g.setColour(hot ? juce::Colour(0xff241a3a) : juce::Colour(0xff141119));
        g.fillRect(r);
        g.setColour(busy ? juce::Colour(0xff4a3d6e) : juce::Colour(0xff9061ff).withAlpha(hot ? 1.0f : 0.8f));
        g.drawRect(r, 1.2f);
        if (hot) { g.setColour(juce::Colour(0xff9061ff).withAlpha(0.10f)); g.drawRect(r.expanded(2.0f), 2.0f); }
        g.setColour(busy ? col::dim : juce::Colours::white);
        g.setFont(font(fontSize, true).withExtraKerningFactor(kern));
        g.drawText(text, getLocalBounds(), juce::Justification::centred);
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseUp(const juce::MouseEvent& e) override { if (! busy && getLocalBounds().contains(e.getPosition()) && onClick) onClick(); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BigButton)
};

// pestaña AUTO MIX: visual circular, botón DO IT, estilo / intensidad, resultados y comparación A/B
class AutoMixPage : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onApplied;   // el editor refresca nombres/gráficos

    explicit AutoMixPage(OhRightVoxAudioProcessor& p) : proc(p)
    {
        styleSeg.names = { "ENZOCEROBULTO", "LITHE" };
        intenSeg.names = { "NATURAL", "BALANCE", "PEGADA" };
        intenSeg.selected = 1;
        abSeg.names = { juce::String::fromUTF8("A  ORIGINAL"), "B  AUTO MIX" };
        abSeg.onChange = [this](int i) { if (haveResult) applyAB(i); else { abSeg.selected = 0; abSeg.repaint(); } };
        doBtn.text = "DO IT";
        doBtn.onClick = [this] { startListening(); };
        undoBtn.text = "DESHACER"; undoBtn.fontSize = 11.0f; undoBtn.kern = 0.15f;
        undoBtn.onClick = [this] { if (haveResult) { applyAB(0); abSeg.setSelected(0); } };
        for (auto* c : std::initializer_list<juce::Component*>{ &styleSeg, &intenSeg, &abSeg, &doBtn, &undoBtn }) addAndMakeVisible(*c);
        startTimerHz(30);
    }
    ~AutoMixPage() override
    {
        stopTimer();
        if (worker != nullptr) { worker->stopThread(20000); worker.reset(); }
    }

    void resized() override
    {
        const int W = getWidth(), H = getHeight();
        leftW = W - 500;
        doBtn.setBounds(leftW / 2 - 120, H - 78, 240, 52);
        styleSeg.setBounds(24, H - 70, 270, 36);
        intenSeg.setBounds(leftW - 24 - 300, H - 70, 300, 36);
        abSeg.setBounds(leftW + 32 + 84, H - 130, 250, 30);
        undoBtn.setBounds(W - 24 - 110, H - 130, 110, 30);
    }

    void paint(juce::Graphics& g) override
    {
        const int W = getWidth(), H = getHeight();
        auto box = [&](juce::Rectangle<int> r) {
            g.setColour(juce::Colour(0xff0e0e11)); g.fillRoundedRectangle(r.toFloat(), 3.0f);
            g.setColour(juce::Colour(0xff25252b)); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 3.0f, 1.0f);
        };
        box({ 0, 0, leftW, H });
        box({ leftW + 12, 0, W - leftW - 12, H });
        g.setColour(col::dim); g.setFont(font(10.5f, false).withExtraKerningFactor(0.22f));
        g.drawText("VOICE ANALYZER", 20, 14, 300, 16, juce::Justification::centredLeft);
        g.drawText(juce::String::fromUTF8("RESULTADO DEL AN\xc3\x81LISIS"), leftW + 32, 14, 400, 16, juce::Justification::centredLeft);

        // ---- anillo ----
        const float cx = (float) leftW * 0.5f, cy = (float) (H - 130) * 0.5f + 20.0f;
        const float rIn = juce::jmin((float) leftW * 0.5f - 130.0f, (float) (H - 170) * 0.5f - 62.0f);
        const float t = (float) juce::Time::getMillisecondCounter() * 0.001f;
        const juce::Colour vio(0xff9061ff);
        g.setColour(juce::Colour(0xff1d1d23)); g.drawEllipse(cx - rIn, cy - rIn, rIn * 2.0f, rIn * 2.0f, 1.0f);
        g.setColour(juce::Colour(0xff17171c)); g.drawEllipse(cx - rIn * 0.82f, cy - rIn * 0.82f, rIn * 1.64f, rIn * 1.64f, 1.0f);
        const float* shown = (haveResult && abSeg.selected == 1) ? resAfter : (haveResult ? resBefore : liveRing);
        const bool live = state == State::Listening;
        if (liveLevel > 0.02f)   // aro que respira con el volumen de entrada
        {
            g.setColour(vio.withAlpha(0.10f + 0.35f * liveLevel));
            const float pr = rIn * (0.80f + 0.07f * liveLevel);
            g.drawEllipse(cx - pr, cy - pr, pr * 2.0f, pr * 2.0f, 1.5f + 2.5f * liveLevel);
        }
        for (int i = 0; i < 72; ++i)
        {
            float v;
            if (state == State::Idle && ! haveResult) v = 0.06f + 0.9f * liveShown[i];
            else if (state == State::Analyzing) v = 0.32f + 0.30f * std::max(0.0f, std::sin(t * 5.0f - (float) i * 0.18f));
            else if (state == State::Listening) v = 0.06f + 0.9f * liveShown[i];
            else v = liveLevel > 0.03f ? 0.5f * shown[i] + 0.5f * (0.06f + 0.9f * liveShown[i]) : shown[i];
            const float a = juce::MathConstants<float>::twoPi * ((float) i / 72.0f) - juce::MathConstants<float>::halfPi;
            const float len = 6.0f + v * (rIn * 0.42f);
            const float x0 = cx + std::cos(a) * (rIn + 6.0f), y0 = cy + std::sin(a) * (rIn + 6.0f);
            const float x1 = cx + std::cos(a) * (rIn + 6.0f + len), y1 = cy + std::sin(a) * (rIn + 6.0f + len);
            const bool hi = v > 0.62f;
            g.setColour(hi ? vio.withAlpha(0.95f) : juce::Colour(0xff8a8a94).withAlpha(0.35f + 0.5f * v));
            g.drawLine(x0, y0, x1, y1, 2.6f);
        }
        // centro
        juce::String big = "--", small = "VOICE SCORE", status;
        juce::Colour statusCol = col::dim;
        switch (state)
        {
            case State::Idle:
                if (haveResult) { big = juce::String(juce::roundToInt(result.score)); status = juce::String::fromUTF8("LISTO  \xc2\xb7  ") + juce::String(listenSecs, 1) + " s"; statusCol = vio; }
                else status = juce::String::fromUTF8("TOC\xc3\x81 LA VOZ EN LOOP Y APRET\xc3\x81 DO IT");
                if (! errorText.isEmpty()) { status = errorText; statusCol = juce::Colour(0xffff7a6b); }
                break;
            case State::Listening:
                big = juce::String(juce::jmax(0, (int) std::ceil(listenSecs - captured))); small = "ESCUCHANDO";
                status = captured < 0.05f ? juce::String::fromUTF8("ESPERANDO AUDIO...") : juce::String::fromUTF8("ANALIZANDO LA VOZ");
                statusCol = vio; break;
            case State::Analyzing:
                big = juce::String(juce::roundToInt(progress * 100.0f)) + "%"; small = "AUTO MIX"; status = "AJUSTANDO LA CADENA"; statusCol = vio; break;
        }
        g.setColour(juce::Colours::white);
        g.setFont(font(juce::jmin(78.0f, rIn * 0.62f), false));
        g.drawText(big, (int) (cx - rIn), (int) (cy - rIn * 0.42f), (int) (rIn * 2), (int) (rIn * 0.62f), juce::Justification::centred);
        g.setColour(col::dim); g.setFont(font(11.5f, false).withExtraKerningFactor(0.34f));
        g.drawText(small, (int) (cx - rIn), (int) (cy + rIn * 0.22f), (int) (rIn * 2), 16, juce::Justification::centred);
        g.setColour(statusCol); g.setFont(font(10.5f, true).withExtraKerningFactor(0.24f));
        g.drawText(status, (int) (cx - rIn), (int) (cy + rIn * 0.22f) + 24, (int) (rIn * 2), 16, juce::Justification::centred);
        if (live)
        {
            g.setColour(vio.withAlpha(0.8f));
            g.drawEllipse(cx - rIn * 0.92f, cy - rIn * 0.92f, rIn * 1.84f, rIn * 1.84f, 1.4f);
            juce::Path arc; arc.addCentredArc(cx, cy, rIn * 0.92f, rIn * 0.92f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi * juce::jlimit(0.0f, 1.0f, captured / listenSecs), true);
            g.setColour(juce::Colours::white); g.strokePath(arc, juce::PathStrokeType(2.4f));
        }

        g.setColour(col::dim); g.setFont(font(10.0f, false).withExtraKerningFactor(0.2f));
        g.drawText(juce::String::fromUTF8("ESTILO OBJETIVO"), 28, H - 92, 200, 14, juce::Justification::centredLeft);
        g.drawText(juce::String::fromUTF8("INTENSIDAD"), leftW - 24 - 300, H - 92, 200, 14, juce::Justification::centredLeft);

        // ---- resultados ----
        const int x0 = leftW + 32, x1 = W - 32;
        int y = 52;
        const int shownRows = juce::jmin((int) result.rows.size(), revealed);
        for (int i = 0; i < (int) result.rows.size(); ++i)
        {
            const bool vis = haveResult && i < shownRows;
            g.setColour(juce::Colour(0xff1c1c21)); g.drawHorizontalLine(y + 34, (float) x0, (float) x1);
            if (vis)
            {
                g.setColour(juce::Colour(0xffe9e9ef)); g.setFont(font(12.5f, false));
                g.drawText(result.rows[(size_t) i].name, x0, y, 200, 34, juce::Justification::centredLeft);
                const bool good = result.rows[(size_t) i].name == "ENTRADA";
                g.setColour(good ? vio : juce::Colour(0xffbfbfc9)); g.setFont(font(12.5f, false));
                g.drawText(result.rows[(size_t) i].value, x0 + 190, y, x1 - x0 - 190, 34, juce::Justification::centredRight);
            }
            y += 40;
        }
        if (! haveResult)
        {
            g.setColour(col::dim); g.setFont(font(12.0f, false));
            g.drawFittedText(juce::String::fromUTF8("Cuando termine el an\xc3\xa1lisis vas a ver ac\xc3\xa1 qu\xc3\xa9 ajust\xc3\xb3 en cada m\xc3\xb3" "dulo.\n\n1. Poné a sonar la parte de la voz en loop.\n2. Apretá DO IT: escucha unos 10 segundos.\n3. Compará con A / B y retocá lo que quieras en cada pestaña."),
                             x0, 56, x1 - x0, 200, juce::Justification::topLeft, 8);
        }
        g.setColour(col::dim); g.setFont(font(10.0f, false).withExtraKerningFactor(0.2f));
        g.drawText("COMPARAR", leftW + 32, H - 130, 70, 30, juce::Justification::centredLeft);
        g.setColour(col::dim); g.setFont(font(11.0f, false));
        const juce::String note = haveResult ? result.clipHint
            : juce::String::fromUTF8("Todo se retoca a mano despu\xc3\xa9s en cada pesta\xc3\xb1" "a. DESHACER vuelve a tus valores anteriores.");
        g.drawFittedText(note, x0, H - 90, x1 - x0, 70, juce::Justification::topLeft, 4);
    }

private:
    enum class State { Idle, Listening, Analyzing };

    struct Worker : juce::Thread
    {
        Worker(AutoMixPage& o, std::vector<float> c, double s, float ig, int st, int in)
            : juce::Thread("automix"), owner(o), cap(std::move(c)), sr(s), inGain(ig), style(st), inten(in) {}
        void run() override
        {
            auto r = am::run(cap, sr, inGain, style, inten, [this](float f) { owner.progress = f; });
            result = std::move(r); finished = true;
        }
        AutoMixPage& owner; std::vector<float> cap; double sr; float inGain; int style, inten;
        am::Result result; std::atomic<bool> finished { false };
    };

    std::map<juce::String, float> snapshot() const
    {
        std::map<juce::String, float> m;
        for (auto* prm : proc.getParameters())
            if (auto* ap = dynamic_cast<juce::AudioProcessorParameterWithID*>(prm))
                if (ap->paramID != "bypass" && ap->paramID != "hq") m[ap->paramID] = proc.parameters.getRawParameterValue(ap->paramID)->load();
        return m;
    }
    void applyMap(const std::map<juce::String, float>& m)
    {
        for (auto& kv : m)
            if (auto* q = proc.parameters.getParameter(kv.first))
                q->setValueNotifyingHost(q->convertTo0to1(kv.second));
        if (onApplied) onApplied();
    }
    void applyAB(int i)
    {
        if (! haveResult) return;
        applyMap(i == 1 ? result.values : snapBefore);
        repaint();
    }

    void startListening()
    {
        if (state != State::Idle) return;
        errorText = {};
        snapBefore = snapshot();
        captured = 0.0f; stall = 0.0f;
        listenSecs = 10.0f;
        proc.startCapture(listenSecs);
        state = State::Listening;
        doBtn.busy = true; doBtn.text = "ESCUCHANDO"; doBtn.repaint();
        for (auto& v : liveRing) v = 0.0f;
    }

    // anillo vivo: espectro del audio que entra ahora mismo (72 barras, 80 Hz - 12 kHz)
    void updateLiveSpectrum()
    {
        constexpr int N = 2048;
        static juce::dsp::FFT fft(11);
        float buf[N * 2] {};
        const int end = proc.livePos.load(std::memory_order_acquire);
        const int L = OhRightVoxAudioProcessor::liveN;
        float rms = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float) i / (float) (N - 1));
            const float x = proc.liveBuf[(end - N + i + L * 2) % L];
            rms += x * x;
            buf[i] = x * w;
        }
        rms = std::sqrt(rms / (float) N);
        fft.performFrequencyOnlyForwardTransform(buf);
        const float sr = (float) juce::jmax(8000.0, proc.getSampleRate());
        const float binHz = sr / (float) N;
        const float lvlDb = juce::Decibels::gainToDecibels(rms, -100.0f);
        const bool sound = lvlDb > -60.0f;
        float raw[72];
        for (int i = 0; i < 72; ++i)
        {
            const float f0 = 80.0f * std::pow(150.0f, (float) i / 72.0f), f1 = 80.0f * std::pow(150.0f, (float) (i + 1) / 72.0f);
            const int b0 = juce::jlimit(1, N / 2 - 1, (int) (f0 / binHz)), b1 = juce::jlimit(b0 + 1, N / 2, (int) std::ceil(f1 / binHz));
            float m = 0.0f;
            for (int b = b0; b < b1; ++b) m = juce::jmax(m, buf[b]);
            const float db = juce::Decibels::gainToDecibels(m / (float) N * 4.0f, -120.0f);
            // pendiente +3 dB/oct para compensar la caída natural de la voz
            const float tilt = 3.0f * std::log2(f0 / 800.0f);
            raw[i] = sound ? juce::jlimit(0.0f, 1.0f, (db + tilt + 78.0f) / 50.0f) : 0.0f;
        }
        for (int i = 0; i < 72; ++i)
        {
            const float sm = 0.5f * (raw[i] + 0.5f * (raw[(i + 71) % 72] + raw[(i + 1) % 72]));   // suaviza vecinos
            const float k = sm > liveShown[i] ? 0.55f : 0.14f;   // sube rápido, cae lento
            liveShown[i] += (sm - liveShown[i]) * k;
        }
        const float lv = sound ? juce::jlimit(0.0f, 1.0f, (lvlDb + 60.0f) / 48.0f) : 0.0f;
        liveLevel += (lv - liveLevel) * (lv > liveLevel ? 0.5f : 0.12f);
    }

    void timerCallback() override
    {
        if (! isVisible()) return;
        updateLiveSpectrum();
        if (state == State::Listening)
        {
            const int pos = proc.capPos.load();
            const float c = (float) pos / (float) juce::jmax(1, proc.capLen) * listenSecs;
            stall = (c <= captured + 1e-4f) ? stall + 1.0f / 30.0f : 0.0f;
            captured = c;
            if (++liveTick % 20 == 0 && pos > 44100)
            {
                const auto a = am::analyse(proc.capBuf.data(), pos, proc.getSampleRate());
                if (a.valid) for (int i = 0; i < 72; ++i) liveRing[i] = a.ring[i];
            }
            if (proc.capState.load(std::memory_order_acquire) == 2)
            {
                std::vector<float> cap(proc.capBuf.begin(), proc.capBuf.begin() + proc.capLen);
                proc.capState.store(0);
                state = State::Analyzing; progress = 0.0f;
                doBtn.text = "ANALIZANDO"; doBtn.repaint();
                worker = std::make_unique<Worker>(*this, std::move(cap), proc.getSampleRate(), proc.parameters.getRawParameterValue("inGain")->load(), styleSeg.selected, intenSeg.selected);
                worker->startThread();
            }
            else if (stall > 6.0f && captured < 0.05f)
            {
                proc.capState.store(0);
                state = State::Idle; doBtn.busy = false; doBtn.text = "DO IT";
                errorText = juce::String::fromUTF8("NO ENTRA AUDIO: PON\xc3\x89 A SONAR LA SESI\xc3\x93N");
            }
        }
        else if (state == State::Analyzing && worker != nullptr && worker->finished.load())
        {
            worker->waitForThreadToExit(5000);
            result = worker->result; worker.reset();
            state = State::Idle; doBtn.busy = false; doBtn.text = "DO IT";
            if (result.ok)
            {
                haveResult = true; revealed = 0;
                for (int i = 0; i < 72; ++i) { resBefore[i] = result.before.ring[i]; resAfter[i] = result.after.ring[i]; }
                abSeg.setSelected(1);
                applyMap(result.values);
            }
            else errorText = juce::String::fromUTF8("NO ENCONTR\xc3\x89 VOZ: SUB\xc3\x8d EL VOLUMEN O ELEG\xc3\x8d OTRO TRAMO");
        }
        if (haveResult && revealed < (int) result.rows.size() && ++revealTick % 4 == 0) ++revealed;
        repaint();
    }

    OhRightVoxAudioProcessor& proc;
    SegControl styleSeg, intenSeg, abSeg;
    BigButton doBtn;
    BigButton undoBtn;
    State state = State::Idle;
    std::unique_ptr<Worker> worker;
    std::atomic<float> progress { 0.0f };
    float captured = 0.0f, listenSecs = 10.0f, stall = 0.0f;
    int leftW = 1000, liveTick = 0, revealed = 0, revealTick = 0;
    bool haveResult = false;
    am::Result result;
    std::map<juce::String, float> snapBefore;
    float liveRing[72] {}, resBefore[72] {}, resAfter[72] {}, liveShown[72] {}, liveLevel = 0.0f;
    juce::String errorText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoMixPage)
};

// tira de pestañas
struct TabStrip : juce::Component
{
    TabStrip() = default;
    juce::StringArray names;
    std::function<bool(int)> isOn;
    std::function<void(int)> onSelect;
    int selected = 0;
    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(0xff08080a)); g.fillAll();
        g.setColour(juce::Colour(0xff1f1f25)); g.drawHorizontalLine(getHeight() - 1, 0.0f, (float) getWidth());
        for (int i = 0; i < names.size(); ++i)
        {
            const auto r = tabRect(i);
            const bool sel = i == selected;
            const bool on = isOn ? isOn(i) : false;
            const float dx = (float) r.getX() + 6.0f;
            g.setColour(on ? juce::Colour(0xff9061ff) : juce::Colour(0xff3a3a42));
            g.fillEllipse(dx, (float) getHeight() * 0.5f - 2.5f, 5.0f, 5.0f);
            g.setColour(sel ? juce::Colours::white : (isMouseOver() && hover == i ? juce::Colour(0xffc8c8d2) : col::dim));
            g.setFont(font(11.5f, false).withExtraKerningFactor(0.2f));
            g.drawText(names[i], r.withTrimmedLeft(18), juce::Justification::centredLeft);
            if (sel) { g.setColour(juce::Colour(0xff9061ff)); g.fillRect(r.getX(), getHeight() - 3, r.getWidth(), 2); }
        }
    }
    juce::Rectangle<int> tabRect(int i) const
    {
        int x = 12;
        for (int k = 0; k < i; ++k) x += tabW(k);
        return { x, 0, tabW(i) - 6, getHeight() };
    }
    int tabW(int i) const { return 18 + (int) (names[i].length() * 9.2f) + 22; }
    int hit(juce::Point<int> p) const { for (int i = 0; i < names.size(); ++i) if (tabRect(i).contains(p)) return i; return -1; }
    void mouseMove(const juce::MouseEvent& e) override { const int h = hit(e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown(const juce::MouseEvent& e) override { const int h = hit(e.getPosition()); if (h >= 0) { selected = h; repaint(); if (onSelect) onSelect(h); } }
    int hover = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TabStrip)
};

} // namespace orv
