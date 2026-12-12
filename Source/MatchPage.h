#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ParticleUI.h"
#include "AutoMix.h"

// MI VOZ: escucha 20 s de tu voz (con tu micrófono y tu sala), la compara con las voces con las que se
// calibraron los presets y corrige la diferencia con un EQ de entrada + nivel. Vale para todos los presets
// y se mantiene al cambiar de preset.
class MatchPage : public juce::Component, private juce::Timer
{
public:
    explicit MatchPage (OhRightVoxAudioProcessor& p) : proc (p)
    {
        setSize (900, 540);
        listenBtn.setClickingTogglesState (false);
        listenBtn.onClick = [this] { startListening(); };
        addAndMakeVisible (listenBtn);
        for (int i = 0; i < 3; ++i)
        {
            auto& b = strengthBtn[i];
            b.setClickingTogglesState (false);
            b.setToggleState (i == strength, juce::dontSendNotification);
            b.onClick = [this, i] { strength = i; for (int k = 0; k < 3; ++k) strengthBtn[k].setToggleState (k == i, juce::dontSendNotification); };
            addAndMakeVisible (b);
        }
        onBtn.setClickingTogglesState (false);
        onBtn.onClick = [this] { setOn (! isOn()); };
        addAndMakeVisible (onBtn);
        resetBtn.setClickingTogglesState (false);
        resetBtn.onClick = [this] { for (int b = 0; b < 10; ++b) set ("mG" + juce::String (b), 0.0f); set ("matchTrim", 0.0f); set ("matchOn", 0.0f); status = "AJUSTE BORRADO"; rows.clear(); };
        addAndMakeVisible (resetBtn);
        listenBtn.setBounds (40, 430, 220, 40);
        for (int i = 0; i < 3; ++i) strengthBtn[i].setBounds (300 + i * 96, 436, 90, 28);
        onBtn.setBounds (620, 436, 110, 28);
        resetBtn.setBounds (742, 436, 110, 28);
        status = isOn() ? juce::String ("AJUSTE ACTIVO") : juce::String ("SIN AJUSTE");
        startTimerHz (30);
    }
    ~MatchPage() override
    {
        stopTimer();
        if (worker != nullptr) worker->stopThread (20000);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace pui;
        text (g, "MI VOZ", 40, 40, 22.0f, 0.95f, juce::Justification::centredLeft, true, 400);
        text (g, juce::String::fromUTF8 ("ajusta cualquier preset a tu micrófono, tu sala y tu voz"), 40, 62, 11.0f, 0.5f, juce::Justification::centredLeft, false, 700);
        text (g, juce::String::fromUTF8 ("1. Poné play en una parte donde la voz cante seguido (20 s).  2. ESCUCHAR.  3. Listo: queda para todos los presets."),
              40, 92, 10.0f, 0.4f, juce::Justification::centredLeft, false, 860);

        // curva de corrección: 10 bandas
        const juce::Rectangle<float> box (40.0f, 120.0f, 560.0f, 260.0f);
        g.setColour (white (0.18f)); g.drawRect (box, 1.0f);
        const float zeroY = box.getCentreY();
        for (int db : { -12, -6, 6, 12 })
        {
            const float y = zeroY - (float) db / 12.0f * (box.getHeight() * 0.42f);
            g.setColour (white (0.07f)); g.drawHorizontalLine ((int) y, box.getX(), box.getRight());
            text (g, (db > 0 ? "+" : "") + juce::String (db), box.getX() - 6, y + 4, 8.0f, 0.3f, juce::Justification::centredRight, false, 30);
        }
        g.setColour (white (0.25f)); g.drawHorizontalLine ((int) zeroY, box.getX(), box.getRight());
        static const char* lab[10] = { "60", "110", "220", "450", "900", "1.7k", "3k", "5k", "8k", "12k" };
        const bool on = isOn();
        juce::Path curve;
        for (int b = 0; b < 10; ++b)
        {
            const float v = get ("mG" + juce::String (b));
            const float x = box.getX() + (b + 0.5f) * box.getWidth() / 10.0f;
            const float y = zeroY - v / 12.0f * (box.getHeight() * 0.42f);
            // barra de partículas
            Rng rng ((uint32_t) (b * 131 + 7));
            const float top = juce::jmin (y, zeroY), bot = juce::jmax (y, zeroY);
            const int n = (int) ((bot - top) * 9.0f);
            for (int i = 0; i < n; ++i) dot (g, x - 9.0f + rng.next() * 18.0f, top + rng.next() * (bot - top), (on ? 0.25f : 0.1f) + 0.6f * rng.next() * (on ? 1.0f : 0.4f));
            if (b == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
            text (g, lab[b], x, box.getBottom() + 16, 9.0f, 0.45f, juce::Justification::centred, false, 50);
            if (std::abs (v) >= 0.5f) text (g, (v > 0 ? "+" : "") + juce::String (v, 1), x, (v > 0 ? y - 8 : y + 18), 9.0f, on ? 0.8f : 0.35f, juce::Justification::centred, false, 50);
        }
        g.setColour (white (on ? 0.7f : 0.25f)); g.strokePath (curve, juce::PathStrokeType (1.2f));
        const float trim = get ("matchTrim");
        text (g, "NIVEL " + juce::String (trim >= 0 ? "+" : "") + juce::String (trim, 1) + " dB", box.getRight(), box.getY() - 8, 10.0f, on ? 0.8f : 0.35f, juce::Justification::centredRight, true, 200);

        // panel derecho: estado y detalle
        const float rx = 630.0f;
        text (g, "ESTADO", rx, 132, 9.0f, 0.4f, juce::Justification::centredLeft, false, 200);
        text (g, status, rx, 152, 12.0f, 0.9f, juce::Justification::centredLeft, true, 250);
        if (state == State::Listening || state == State::Analyzing)
        {
            const float f = state == State::Listening ? captured / listenSecs : progress.load();
            g.setColour (white (0.2f)); g.drawRect (rx, 166.0f, 230.0f, 6.0f, 1.0f);
            g.setColour (white (0.85f)); g.fillRect (rx + 1.0f, 167.0f, 228.0f * juce::jlimit (0.0f, 1.0f, f), 4.0f);
            if (state == State::Listening)
            {
                const float lv = juce::jlimit (0.0f, 1.0f, (liveDb + 60.0f) / 50.0f);
                text (g, juce::String::fromUTF8 ("señal ") + (liveDb < -90.0f ? juce::String ("-") : juce::String (liveDb, 0) + " dB"), rx, 192, 9.0f, 0.5f, juce::Justification::centredLeft, false, 200);
                g.setColour (white (0.5f)); g.fillRect (rx + 80.0f, 186.0f, 150.0f * lv, 3.0f);
            }
        }
        float y = 220.0f;
        for (auto& r : rows)
        {
            text (g, r.name, rx, y, 9.5f, 0.55f, juce::Justification::centredLeft, false, 120);
            text (g, r.value, rx + 120.0f, y, 9.5f, 0.85f, juce::Justification::centredLeft, false, 180);
            y += 17.0f;
            if (y > 400.0f) break;
        }
        text (g, juce::String::fromUTF8 ("FUERZA"), 300, 426, 9.0f, 0.4f, juce::Justification::centredLeft, false, 100);
        text (g, juce::String::fromUTF8 ("Referencia: voz cruda grabada con Sony C-800G. El ajuste no cambia el preset: corrige lo que tu mic y tu sala agregan o sacan."),
              40, 500, 9.5f, 0.35f, juce::Justification::centredLeft, false, 860);
    }

private:
    enum class State { Idle, Listening, Analyzing };
    struct Worker : juce::Thread
    {
        Worker (MatchPage& o, std::vector<float> c, double s, float st) : juce::Thread ("mivoz"), owner (o), cap (std::move (c)), sr (s), strength (st) {}
        void run() override { result = orv::am::runMatch (cap, sr, strength, [this] (float f) { owner.progress = f; }); finished = true; }
        MatchPage& owner; std::vector<float> cap; double sr; float strength;
        orv::am::Result result; std::atomic<bool> finished { false };
    };

    float get (const juce::String& id) const { if (auto* v = proc.parameters.getRawParameterValue (id)) return v->load(); return 0.0f; }
    void set (const juce::String& id, float v) { if (auto* q = proc.parameters.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }
    bool isOn() const { return get ("matchOn") > 0.5f; }
    void setOn (bool b) { set ("matchOn", b ? 1.0f : 0.0f); }

    void startListening()
    {
        if (state != State::Idle) return;
        rows.clear();
        captured = 0.0f; stall = 0.0f;
        proc.startCapture (listenSecs);
        state = State::Listening; status = "ESCUCHANDO...";
        listenBtn.setButtonText ("ESCUCHANDO");
    }

    void timerCallback() override
    {
        {   // nivel de lo que entra (para que sepas si llega voz)
            const int end = proc.livePos.load (std::memory_order_acquire);
            const int L = OhRightVoxAudioProcessor::liveN;
            float e = 0.0f;
            for (int i = 0; i < 2048; ++i) { const float x = proc.liveBuf[(end - 2048 + i + L * 2) % L]; e += x * x; }
            liveDb = juce::Decibels::gainToDecibels (std::sqrt (e / 2048.0f), -100.0f);
        }
        if (state == State::Listening)
        {
            const int pos = proc.capPos.load();
            const float c = (float) pos / (float) juce::jmax (1, proc.capLen) * listenSecs;
            stall = (c <= captured + 1e-4f) ? stall + 1.0f / 30.0f : 0.0f;
            captured = c;
            if (proc.capState.load (std::memory_order_acquire) == 2)
            {
                std::vector<float> cap (proc.capBuf.begin(), proc.capBuf.begin() + proc.capLen);
                proc.capState.store (0);
                static const float st[3] = { 0.5f, 0.75f, 1.0f };
                state = State::Analyzing; status = "ANALIZANDO..."; progress = 0.0f;
                worker = std::make_unique<Worker> (*this, std::move (cap), proc.getSampleRate(), st[strength]);
                worker->startThread();
            }
            else if (stall > 6.0f && captured < 0.05f)
            {
                proc.capState.store (0);
                state = State::Idle; status = juce::String::fromUTF8 ("NO ENTRA AUDIO: DALE PLAY");
                listenBtn.setButtonText ("ESCUCHAR 20 s");
            }
        }
        else if (state == State::Analyzing && worker != nullptr && worker->finished.load())
        {
            worker->waitForThreadToExit (5000);
            auto r = worker->result; worker.reset();
            state = State::Idle; listenBtn.setButtonText ("ESCUCHAR 20 s");
            if (r.ok)
            {
                for (auto& kv : r.values) set (kv.first, kv.second);
                rows = r.rows;
                status = juce::String::fromUTF8 ("TERMINADO · ") + juce::String (juce::roundToInt (r.score)) + juce::String::fromUTF8 ("% IGUAL A LA REFERENCIA");
            }
            else status = juce::String::fromUTF8 ("NO ENCONTRÉ VOZ: SUBÍ EL VOLUMEN");
        }
        onBtn.setToggleState (isOn(), juce::dontSendNotification);
        onBtn.setButtonText (isOn() ? "AJUSTE ON" : "AJUSTE OFF");
        repaint();
    }

    OhRightVoxAudioProcessor& proc;
    pui::PButton listenBtn { "ESCUCHAR 20 s" };
    pui::PButton strengthBtn[3] { pui::PButton ("SUAVE"), pui::PButton ("MEDIO"), pui::PButton ("COMPLETO") };
    pui::PButton onBtn { "AJUSTE OFF" }, resetBtn { "BORRAR" };
    int strength = 1;
    State state = State::Idle;
    std::unique_ptr<Worker> worker;
    std::atomic<float> progress { 0.0f };
    float captured = 0.0f, stall = 0.0f, liveDb = -100.0f;
    const float listenSecs = 20.0f;
    juce::String status { "SIN AJUSTE" };
    std::vector<orv::am::Row> rows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatchPage)
};
