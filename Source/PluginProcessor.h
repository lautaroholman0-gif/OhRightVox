#pragma once
#include <array>
#include <atomic>
#include <JuceHeader.h>
#include "License.h"

// Filtros compartidos entre el procesador y los gráficos (así lo que se dibuja es lo que suena)
namespace orvdsp
{
    using C = juce::dsp::IIR::Coefficients<float>;

    // tanh con anti-aliasing (ADAA de 1er orden): suena suave, sin latencia y casi sin costo de CPU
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
        s.v[1] = lowBoost * 1.4f;                     // 0..10 -> 0..+14 dB
        s.v[2] = -lowAtten * 1.6f;                    // 0..10 -> 0..-16 dB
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
        out[0] = C::makeLowShelf(sr, juce::jmin(s.v[0], nyq), 0.6f, g(s.v[1]));
        out[1] = C::makeLowShelf(sr, juce::jmin(s.v[0] * 0.55f, nyq), 0.6f, g(s.v[2]));
        out[2] = C::makePeakFilter(sr, juce::jmin(s.v[3], nyq), s.v[5], g(s.v[4]));
        out[3] = C::makeHighShelf(sr, juce::jmin(s.v[6], nyq), 0.6f, g(s.v[7]));
    }
}

class OhRightVoxAudioProcessor : public juce::AudioProcessor
{
public:
    OhRightVoxAudioProcessor();
    ~OhRightVoxAudioProcessor() override = default;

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
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Niveles para los medidores (el editor los lee y los pone a cero)
    std::atomic<float> inPeak[2] { { 0.0f }, { 0.0f } }, outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> gr1176 { 0.0f }, grLA2A { 0.0f }, grDeess { 0.0f };

private:
    using Filter = juce::dsp::IIR::Filter<float>;
    void updateEq(const float (&v)[19]);
    void updatePultec(const orvdsp::PultecSettings&);
    void updateVt(const float (&v)[11]);

    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> reverbBuf;
    std::vector<float> preBuf[2];          // pre-delay de la reverb
    int preWrite = 0;
    Filter wetHp[2], wetLp[2];             // color de la cola de reverb según el tipo
    int revTypeCache = -1;
    bool revLoOn = false, revHiOn = false;
    bool reverbWasOn = true;
    double currentSampleRate = 44100.0;

    Filter hpf[2], low[2], mid[2], hiMid[2], high[2], loMid[2], pres[2];
    float eqCache[19] = {};
    float state1176 = 0.0f, stF1176 = 0.0f, stS1176 = 0.0f, stateLA = 0.0f;   // reducción de ganancia actual (dB)
    orvdsp::AdaaTanh adaaFet[2], adaaRadio, adaaTape[2], adaaColor[2], adaaVt[2];

    // TUBE-5 EQ (estilo VT-5: low cut, low boost, mid cut, high boost con Q, high cut)
    Filter vtLoCut[2], vtLoBoost[2], vtMid[2], vtHiBoost[2], vtHiCut[2];
    float vtCache[11] = {};

    // DENSITY (multibanda, compresión hacia arriba y hacia abajo)
    juce::dsp::LinkwitzRileyFilter<float> dLp1, dHp1, dLp2, dHp2, dAp2;
    float dEnv[3] = { 0.0f, 0.0f, 0.0f }, dGainDb[3] = { 0.0f, 0.0f, 0.0f };
public:
    std::atomic<float> densAct[3] { { 0.0f }, { 0.0f }, { 0.0f } };   // lo que hace cada banda (dB), para los indicadores
private:

    // ducking del delay
    float duckEnv = 0.0f, duckGain = 1.0f;

    // SFX (doubler / chorus / widener / tape sat)
    std::vector<float> sfxBuf[3];          // izquierda, derecha y centro (suma)
    int sfxSize = 0, sfxWrite = 0;
    float sfxPh[4] = { 0.0f, 1.7f, 3.1f, 4.4f };
    float sfxLp[2] = { 0.0f, 0.0f };
    float tapeLp[2] = { 0.0f, 0.0f };
    float sfxLp2[2] = { 0.0f, 0.0f }, sfxHp[2] = { 0.0f, 0.0f };   // filtros del tono de las voces agregadas
    float radioHp[2] = { 0.0f, 0.0f }, radioLp[3] = { 0.0f, 0.0f, 0.0f };   // filtros del efecto radio
    float lofiHold = 0.0f;  int lofiCount = 0;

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
    float dTimeSm = -1.0f, dWetSm = 0.0f, dNormSm = 1.0f, dFbSm = 0.0f;   // valores suavizados del delay (evitan clics)
    float dEq[2][4] = {};                  // filtros de tono del delay (low cut / high cut, 12 dB/oct)
    Filter revLo[2], revHi[2];             // tono extra de la reverb
    float lfoPhase = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OhRightVoxAudioProcessor)
};
